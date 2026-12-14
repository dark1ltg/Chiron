// Pegasus Frontend
// Copyright (C) 2017-2019  Mátyás Mustoha
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program. If not, see <http://www.gnu.org/licenses/>.


#include "ProcessLauncher.h"

#include "Log.h"
#include "ScriptRunner.h"
#include "model/gaming/Game.h"
#include "model/gaming/GameFile.h"
#include "platform/TerminalKbd.h"
#include "utils/CommandTokenizer.h"
#include "utils/PathTools.h"

#ifdef Q_OS_ANDROID
#include "platform/AndroidHelpers.h"
#elif defined(Q_OS_LINUX)
#include "platform/LinuxChildEnv.h"
#include "providers/ProviderUtils.h"
#endif

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QSysInfo>
#include <QThread>
#include <QTimer>
#include <QUrl>

#ifdef Q_OS_LINUX
#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <deque>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unordered_map>
#include <unordered_set>
#include <unistd.h>
#include <vector>
#endif


namespace {
static constexpr auto SEPARATOR = "----------------------------------------";

void replace_env_vars(QString& param)
{
    const auto env = QProcessEnvironment::systemEnvironment();
    const QRegularExpression rx_env(QStringLiteral("\\{env\\.([^}]+)\\}"));

    auto match = rx_env.match(param);
    while (match.hasMatch()) {
        const int from = match.capturedStart();
        const int len = match.capturedLength();
        const QString replacement = env.value(match.captured(1));
        param.replace(from, len, replacement);

        match = rx_env.match(param, from + replacement.length());
    }
}

void replace_variables(QString& param, const QFileInfo& finfo)
{
    const QString abs_path = finfo.absoluteFilePath();

#ifdef Q_OS_ANDROID
    const QString uri_str = android::to_content_uri(abs_path);
#else
    const QString uri_str = QUrl::fromLocalFile(abs_path).toString(QUrl::FullyEncoded);
#endif

    param
        .replace(QLatin1String("{file.path}"), ::pretty_path(finfo))
        .replace(QLatin1String("{file.uri}"), uri_str)
        .replace(QLatin1String("{file.name}"), finfo.fileName())
        .replace(QLatin1String("{file.basename}"), finfo.completeBaseName())
        .replace(QLatin1String("{file.dir}"), ::pretty_dir(finfo));

#ifdef Q_OS_ANDROID
    const QString document_uri_str = android::to_document_uri(abs_path);
    param.replace(QLatin1String("{file.documenturi}"), document_uri_str);
#endif

    replace_env_vars(param);
}

bool contains_slash(const QString& str)
{
    return str.contains(QChar('/')) || str.contains(QChar('\\'));
}

QString serialize_command(const QString& cmd, const QStringList& args)
{
    return (QStringList(QDir::toNativeSeparators(cmd)) + args).join(QLatin1String("`,`"));
}

QString processerror_to_string(QProcess::ProcessError error)
{
    switch (error) {
        case QProcess::FailedToStart:
            return LOGMSG("Could not launch `%1`. Either the program is missing, "
                          "or you don't have the permission to run it.");
        case QProcess::Crashed:
            return LOGMSG("The external program `%1` has crashed");
        case QProcess::Timedout:
            return LOGMSG("The command `%1` did not start in a reasonable amount of time");
        case QProcess::ReadError:
            return LOGMSG("Could not read output from the external program `%1`");
        case QProcess::WriteError:
            return LOGMSG("Could not send input to the external program `%1`");
        default:
            return LOGMSG("Running the command `%1` failed due to an unknown error");
    }
}

#ifdef Q_OS_ANDROID
QString pretty_android_exception(const QString& error)
{
    if (error.startsWith(QLatin1String("android.content.ActivityNotFoundException"))) {
        return LOGMSG(
            "The Android activity you are trying to launch does not exist. "
            "Here is the full error message: %1"
        );
    }
    if (error.startsWith(QLatin1String("java.lang.SecurityException:"))) {
        return LOGMSG(
            "The Android system refused to run the launch command. "
            "This usually happens when you try to use native paths on Android 10 or later. "
            "Here is the full error message: %1"
        );
    }
    return LOGMSG("Failed to run the launch command: %1");
}
#endif // Q_OS_ANDROID
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
QProcessEnvironment sanitized_child_environment(const QString& command, const QStringList& args)
{
    return platform::sanitized_linux_child_environment(command, args);
}

QStringList heroic_lock_dirs(const helpers::HeroicLaunchInfo& info)
{
    QStringList dirs;
    auto add_unique = [&dirs](const QString& raw_path) {
        if (raw_path.isEmpty())
            return;
        const QString clean = QDir::cleanPath(raw_path);
        if (!dirs.contains(clean))
            dirs.append(clean);
        const QFileInfo fi(clean);
        if (fi.exists()) {
            const QString canonical = fi.canonicalFilePath();
            if (!canonical.isEmpty() && !dirs.contains(canonical))
                dirs.append(canonical);
        }
    };

    // When a specific --user-data-dir is targeted, only close the instance holding
    // that directory's SingletonLock so unrelated Heroic/Dark1HGL profiles are left untouched.
    if (!info.user_data_dir.isEmpty()) {
        add_unique(info.user_data_dir);
        return dirs;
    }

    const QStringList cfg_roots = QStandardPaths::standardLocations(QStandardPaths::GenericConfigLocation);
    const QStringList subdirs {
        QStringLiteral("dark1hgl"),
        QStringLiteral("Dark1HGL"),
        QStringLiteral("dark1-hgl"),
        QStringLiteral("Dark1-HGL"),
        QStringLiteral("heroic"),
        QStringLiteral("Heroic"),
    };
    for (const QString& root : cfg_roots) {
        for (const QString& sub : subdirs)
            add_unique(QDir(root).filePath(sub));
    }
    return dirs;
}

QString read_symlink_raw(const QString& path)
{
    char buf[4096];
    const ssize_t len = ::readlink(QFile::encodeName(path).constData(), buf, sizeof(buf) - 1);
    if (len <= 0)
        return {};
    buf[len] = '\0';
    return QString::fromLocal8Bit(buf, static_cast<int>(len));
}

qint64 read_singleton_lock_pid(const QString& dir_path)
{
    const QString lock_path = QDir(dir_path).filePath(QStringLiteral("SingletonLock"));
    const QString target = read_symlink_raw(lock_path);
    if (target.isEmpty())
        return 0;
    return helpers::parse_singleton_lock_target(target, QSysInfo::machineHostName());
}

QStringList read_proc_argv(const QString& proc_dir)
{
    QStringList argv;
    QFile cmd_file(proc_dir + QLatin1String("/cmdline"));
    if (!cmd_file.open(QIODevice::ReadOnly))
        return argv;
    const QByteArray raw = cmd_file.readAll();
    int start = 0;
    while (start < raw.size()) {
        int nul = raw.indexOf('\0', start);
        if (nul < 0)
            nul = raw.size();
        if (nul > start)
            argv.append(QString::fromLocal8Bit(raw.mid(start, nul - start)));
        start = nul + 1;
    }
    return argv;
}

bool proc_pid_is_exited(const QString& proc_dir)
{
    QFile status_file(proc_dir + QLatin1String("/status"));
    if (!status_file.open(QIODevice::ReadOnly))
        return true;
    const QByteArray status_bytes = status_file.readAll();
    return status_bytes.contains("State:\tZ") || status_bytes.contains("State:\tX");
}

bool proc_pid_is_heroic(qint64 pid, const QString& expected_user_data_dir)
{
    if (pid <= 1 || pid == static_cast<qint64>(::getpid()))
        return false;

    const QString proc_dir = QStringLiteral("/proc/%1").arg(pid);
    if (proc_pid_is_exited(proc_dir))
        return false;

    const QString exe_path = read_symlink_raw(proc_dir + QLatin1String("/exe"));

    QString comm;
    QFile comm_file(proc_dir + QLatin1String("/comm"));
    if (comm_file.open(QIODevice::ReadOnly))
        comm = QString::fromLocal8Bit(comm_file.readAll()).trimmed();

    const QStringList argv = read_proc_argv(proc_dir);
    return helpers::matches_heroic_process(exe_path, comm, argv, expected_user_data_dir);
}

std::vector<qint64> find_descendant_pids(qint64 root_pid)
{
    std::unordered_map<qint64, std::vector<qint64>> children_by_ppid;
    QDir proc_root(QStringLiteral("/proc"));
    const QStringList entries = proc_root.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString& entry : entries) {
        bool ok = false;
        const qint64 pid = entry.toLongLong(&ok);
        if (!ok || pid <= 1)
            continue;
        QFile sf(QStringLiteral("/proc/%1/status").arg(pid));
        if (!sf.open(QIODevice::ReadOnly))
            continue;
        const QByteArray status = sf.readAll();
        if (status.contains("State:\tZ") || status.contains("State:\tX"))
            continue;
        const int ppid_idx = status.indexOf("\nPPid:\t");
        if (ppid_idx < 0)
            continue;
        const int val_start = ppid_idx + 7;
        int val_end = status.indexOf('\n', val_start);
        if (val_end < 0)
            val_end = status.size();
        bool ppid_ok = false;
        const qint64 ppid = status.mid(val_start, val_end - val_start).trimmed().toLongLong(&ppid_ok);
        if (ppid_ok && ppid > 0 && ppid != pid)
            children_by_ppid[ppid].push_back(pid);
    }

    std::vector<qint64> descendants;
    std::deque<qint64> queue;
    std::unordered_set<qint64> visited;
    visited.insert(root_pid);
    queue.push_back(root_pid);

    while (!queue.empty()) {
        const qint64 current = queue.front();
        queue.pop_front();
        const auto it = children_by_ppid.find(current);
        if (it == children_by_ppid.end())
            continue;
        for (qint64 child : it->second) {
            if (visited.insert(child).second) {
                descendants.push_back(child);
                queue.push_back(child);
            }
        }
    }
    return descendants;
}

helpers::HeroicTransferKind active_heroic_transfer_kind(qint64 parent_pid)
{
    helpers::HeroicTransferKind detected = helpers::HeroicTransferKind::None;
    std::vector<qint64> pids = find_descendant_pids(parent_pid);
    pids.push_back(parent_pid);
    for (qint64 pid : pids) {
        const QString proc_dir = QStringLiteral("/proc/%1").arg(pid);
        const QStringList argv = read_proc_argv(proc_dir);
        const helpers::HeroicTransferKind kind = helpers::classify_heroic_transfer_argv(argv);
        if (kind == helpers::HeroicTransferKind::Download)
            return kind;
        if (kind == helpers::HeroicTransferKind::SaveSync)
            detected = kind;
    }
    return detected;
}

bool heroic_has_game_like_descendant(qint64 parent_pid)
{
    for (qint64 child : find_descendant_pids(parent_pid)) {
        const QString proc_dir = QStringLiteral("/proc/%1").arg(child);
        const QString exe_path = read_symlink_raw(proc_dir + QLatin1String("/exe"));
        const QString exe_name = QFileInfo(exe_path).fileName().toLower();
        QString comm;
        QFile cf(proc_dir + QLatin1String("/comm"));
        if (cf.open(QIODevice::ReadOnly))
            comm = QString::fromLocal8Bit(cf.readAll()).trimmed().toLower();
        const QStringList argv = read_proc_argv(proc_dir);

        if (helpers::heroic_descendant_is_game_like(exe_name, comm, argv, exe_path))
            return true;
    }
    return false;
}

QString read_proc_env_value(qint64 pid, const QByteArray& key)
{
    QFile env_file(QStringLiteral("/proc/%1/environ").arg(pid));
    if (!env_file.open(QIODevice::ReadOnly))
        return {};
    const QByteArray raw = env_file.readAll();
    int start = 0;
    while (start < raw.size()) {
        int nul = raw.indexOf('\0', start);
        if (nul < 0)
            nul = raw.size();
        const QByteArray entry = raw.mid(start, nul - start);
        if (entry.startsWith(key) && entry.size() > key.size() && entry.at(key.size()) == '=')
            return QString::fromLocal8Bit(entry.mid(key.size() + 1));
        start = nul + 1;
    }
    return {};
}

QStringList heroic_log_roots_for_pid(qint64 pid)
{
    QString state_home = read_proc_env_value(pid, QByteArrayLiteral("XDG_STATE_HOME"));
    QString home = read_proc_env_value(pid, QByteArrayLiteral("HOME"));
    if (home.isEmpty()) {
        const QByteArray home_env = qgetenv("HOME");
        home = !home_env.isEmpty() ? QString::fromLocal8Bit(home_env) : QDir::homePath();
    }
    if (state_home.isEmpty())
        state_home = home + QStringLiteral("/.local/state");

    QStringList roots;
    const auto add_root = [&roots](const QString& path) {
        const QString clean = QDir::cleanPath(path);
        if (!clean.isEmpty() && !roots.contains(clean))
            roots.append(clean);
    };
    add_root(state_home + QStringLiteral("/Heroic/logs"));
    add_root(state_home + QStringLiteral("/dark1hgl/logs"));
    add_root(state_home + QStringLiteral("/Dark1HGL/logs"));
    add_root(home + QStringLiteral("/.var/app/com.heroicgameslauncher.hgl/.local/state/Heroic/logs"));
    return roots;
}

QStringList sideload_config_roots(const QString& user_data_dir)
{
    QStringList roots;
    const auto add_root = [&roots](const QString& path) {
        if (path.isEmpty())
            return;
        const QString clean = QDir::cleanPath(path);
        if (!roots.contains(clean))
            roots.append(clean);
    };
    if (!user_data_dir.isEmpty()) {
        add_root(user_data_dir);
        return roots;
    }

    const QStringList cfg_roots = QStandardPaths::standardLocations(QStandardPaths::GenericConfigLocation);
    for (const QString& cfg : cfg_roots) {
        add_root(cfg + QStringLiteral("/heroic"));
        add_root(cfg + QStringLiteral("/Heroic"));
        add_root(cfg + QStringLiteral("/dark1hgl"));
        add_root(cfg + QStringLiteral("/Dark1HGL"));
    }
    const QByteArray home_env = qgetenv("HOME");
    const QString home = !home_env.isEmpty() ? QString::fromLocal8Bit(home_env) : QDir::homePath();
    add_root(home + QStringLiteral("/.var/app/com.heroicgameslauncher.hgl/config/heroic"));
    return roots;
}

bool launch_log_still_open(const QString& log_path, const QDateTime& process_started)
{
    const QFileInfo info(log_path);
    if (!info.exists() || !info.isFile() || info.size() <= 0)
        return false;
    if (process_started.isValid() && info.lastModified() < process_started)
        return false;

    QFile file(log_path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const qint64 tail = qMin<qint64>(file.size(), 512);
    if (!file.seek(file.size() - tail))
        return false;
    const QByteArray ending = file.read(tail);
    return !ending.contains("End of log");
}

bool heroic_has_browser_sideload(qint64 pid, const QString& user_data_dir)
{
    if (pid <= 1)
        return false;

    const QString proc_dir = QStringLiteral("/proc/%1").arg(pid);
    const QDateTime process_started = QFileInfo(proc_dir).lastModified();
    const QStringList argv = read_proc_argv(proc_dir);
    QString launched_app;
    for (const QString& arg : argv) {
        if (!arg.startsWith(QLatin1String("heroic://"), Qt::CaseInsensitive))
            continue;
        const QUrl url(arg);
        if (url.scheme().compare(QLatin1String("heroic"), Qt::CaseInsensitive) != 0
            || url.host().compare(QLatin1String("launch"), Qt::CaseInsensitive) != 0) {
            continue;
        }
        const QStringList parts = url.path().split(QLatin1Char('/'), Qt::SkipEmptyParts);
        if (parts.size() >= 2 && parts.at(0).compare(QLatin1String("sideload"), Qt::CaseInsensitive) == 0)
            launched_app = parts.last();
    }

    const QStringList log_roots = heroic_log_roots_for_pid(pid);
    for (const QString& root : sideload_config_roots(user_data_dir)) {
        QFile library(root + QStringLiteral("/sideload_apps/library.json"));
        if (!library.open(QIODevice::ReadOnly | QIODevice::Text))
            continue;
        const QJsonDocument doc = QJsonDocument::fromJson(library.readAll());
        QJsonArray games;
        if (doc.isObject())
            games = doc.object().value(QLatin1String("games")).toArray();
        else if (doc.isArray())
            games = doc.array();

        for (const QJsonValue& value : games) {
            const QJsonObject game = value.toObject();
            const QString app_name = game.value(QLatin1String("app_name")).toString().trimmed();
            const QString browser_url = game.value(QLatin1String("browserUrl")).toString().trimmed();
            if (app_name.isEmpty() || browser_url.isEmpty())
                continue;

            // A protocol launch of this browser game is still running in this helper.
            if (!launched_app.isEmpty() && launched_app == app_name)
                return true;

            for (const QString& log_root : log_roots) {
                const QString log_path = log_root
                    + QStringLiteral("/games/")
                    + app_name
                    + QStringLiteral("_sideload/launch.log");
                if (launch_log_still_open(log_path, process_started))
                    return true;
            }
        }
    }
    return false;
}

void kill_verified_heroic_children(qint64 parent_pid)
{
    for (qint64 child : find_descendant_pids(parent_pid)) {
        const QString proc_dir = QStringLiteral("/proc/%1").arg(child);
        const QString exe_path = read_symlink_raw(proc_dir + QLatin1String("/exe"));
        const QString exe_name = QFileInfo(exe_path).fileName().toLower();
        QString comm;
        QFile cf(proc_dir + QLatin1String("/comm"));
        if (cf.open(QIODevice::ReadOnly))
            comm = QString::fromLocal8Bit(cf.readAll()).trimmed().toLower();
        const QStringList argv = read_proc_argv(proc_dir);

        // Only Heroic/Dark1HGL helpers and known store runners — not games whose
        // names merely contain those tokens (e.g. Legendary.exe).
        if (helpers::is_heroic_store_helper_process(exe_path, exe_name, comm, argv))
            ::kill(static_cast<pid_t>(child), SIGKILL);
    }
}

void pump_ui_sleep(int step_ms)
{
    if (QCoreApplication::instance())
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents, step_ms);
    QThread::msleep(step_ms);
}

bool wait_for_pids_exit(const std::vector<qint64>& pids, const QString& expected_user_data_dir, int max_wait_ms)
{
    constexpr int step_ms = 50;
    for (int waited = 0; waited < max_wait_ms; waited += step_ms) {
        bool any_alive = false;
        for (qint64 pid : pids) {
            if (::kill(static_cast<pid_t>(pid), 0) == 0 && proc_pid_is_heroic(pid, expected_user_data_dir)) {
                any_alive = true;
                break;
            }
        }
        if (!any_alive)
            return true;
        pump_ui_sleep(step_ms);
    }
    return false;
}

helpers::FlatpakPsState flatpak_heroic_state()
{
    const QString cmd = providers::flatpak_cli_path();
    if (cmd.isEmpty())
        return {};

    QProcess ps;
    const QStringList args { QStringLiteral("ps"), QStringLiteral("--columns=application,pid") };
    ps.setProcessEnvironment(sanitized_child_environment(cmd, args));
    ps.start(cmd, args);
    if (!ps.waitForFinished(2000)) {
        ps.kill();
        ps.waitForFinished(500);
        return {};
    }
    const QString out = QString::fromLocal8Bit(ps.readAllStandardOutput());
    return helpers::parse_flatpak_ps_output(out, QStringLiteral("com.heroicgameslauncher.hgl"));
}

bool heroic_profile_still_locked(const helpers::HeroicLaunchInfo& info)
{
    if (info.is_flatpak)
        return flatpak_heroic_state().running;

    for (const QString& dir : heroic_lock_dirs(info)) {
        const qint64 pid = read_singleton_lock_pid(dir);
        if (pid > 1 && proc_pid_is_heroic(pid, info.user_data_dir))
            return true;
    }
    return false;
}

// Returns true when it is safe to start a new Heroic/Dark1HGL process for `info`.
bool close_heroic_instances(const helpers::HeroicLaunchInfo& info, const QString& phase)
{
    struct LockTarget {
        qint64 pid;
        QString dir;
    };
    std::vector<LockTarget> targets;
    // Flatpak Heroic uses a sandbox SingletonLock under ~/.var/app/... — not the
    // native ~/.config/{heroic,Dark1HGL} locks. Closing those native instances when
    // launching (or cleaning up) a Flatpak game would kill the user's separate
    // Dark1HGL/Heroic AppImage session for no reason.
    if (!info.is_flatpak) {
        for (const QString& dir : heroic_lock_dirs(info)) {
            const qint64 pid = read_singleton_lock_pid(dir);
            if (pid <= 1)
                continue;
            const bool already_seen = std::any_of(targets.begin(), targets.end(),
                [pid](const LockTarget& t) { return t.pid == pid; });
            if (already_seen)
                continue;
            if (proc_pid_is_heroic(pid, info.user_data_dir))
                targets.push_back({ pid, dir });
        }
    }

    if (!targets.empty()) {
        std::vector<LockTarget> closeable_targets;
        std::vector<qint64> signaled_pids;
        for (const LockTarget& target : targets) {
            helpers::HeroicTransferKind transfer = active_heroic_transfer_kind(target.pid);
            if (transfer == helpers::HeroicTransferKind::SaveSync) {
                Log::info(LOGMSG("Heroic/Dark1HGL pid %1 is running cloud save sync (%2); waiting for it to finish before closing")
                    .arg(target.pid).arg(phase));
                constexpr int max_sync_wait_ms = 30000;
                constexpr int poll_step_ms = 100;
                for (int waited = 0; waited < max_sync_wait_ms; waited += poll_step_ms) {
                    if (::kill(static_cast<pid_t>(target.pid), 0) != 0
                        || !proc_pid_is_heroic(target.pid, info.user_data_dir)) {
                        transfer = helpers::HeroicTransferKind::None;
                        break;
                    }
                    transfer = active_heroic_transfer_kind(target.pid);
                    if (transfer != helpers::HeroicTransferKind::SaveSync)
                        break;
                    pump_ui_sleep(poll_step_ms);
                }
            }

            if (transfer != helpers::HeroicTransferKind::None) {
                Log::warning(LOGMSG("Heroic/Dark1HGL pid %1 has an active %2 (%3); leaving it running to avoid data loss")
                    .arg(target.pid)
                    .arg(transfer == helpers::HeroicTransferKind::SaveSync
                        ? QStringLiteral("cloud save sync")
                        : QStringLiteral("download"))
                    .arg(phase));
                continue;
            }

            if (::kill(static_cast<pid_t>(target.pid), 0) != 0
                || !proc_pid_is_heroic(target.pid, info.user_data_dir)) {
                continue;
            }

            // Never tear down a profile that is mid-game (GUI Heroic/Dark1HGL).
            // A browser sideload is a window inside the helper, not a child process.
            if (heroic_has_game_like_descendant(target.pid)
                || heroic_has_browser_sideload(target.pid, info.user_data_dir)) {
                Log::warning(LOGMSG(
                    "Heroic/Dark1HGL pid %1 still has a running game (%2); leaving it running")
                    .arg(target.pid).arg(phase));
                continue;
            }

            if (::kill(static_cast<pid_t>(target.pid), SIGTERM) == 0) {
                Log::info(LOGMSG("Closing Heroic/Dark1HGL instance (%1, pid %2)").arg(phase).arg(target.pid));
                signaled_pids.push_back(target.pid);
                closeable_targets.push_back(target);
            } else if (errno != ESRCH) {
                Log::warning(LOGMSG("Could not signal Heroic/Dark1HGL pid %1 (errno %2)").arg(target.pid).arg(errno));
            }
        }

        constexpr int term_wait_ms = 3000;
        if (!signaled_pids.empty() && !wait_for_pids_exit(signaled_pids, info.user_data_dir, term_wait_ms)) {
            std::vector<LockTarget> killed_targets;
            for (const LockTarget& target : closeable_targets) {
                if (::kill(static_cast<pid_t>(target.pid), 0) == 0 && proc_pid_is_heroic(target.pid, info.user_data_dir)) {
                    if (active_heroic_transfer_kind(target.pid) != helpers::HeroicTransferKind::None) {
                        Log::warning(LOGMSG("Heroic/Dark1HGL pid %1 started a transfer during shutdown; skipping SIGKILL").arg(target.pid));
                        continue;
                    }
                    if (heroic_has_game_like_descendant(target.pid)
                        || heroic_has_browser_sideload(target.pid, info.user_data_dir)) {
                        Log::warning(LOGMSG("Heroic/Dark1HGL pid %1 started a game during shutdown; skipping SIGKILL").arg(target.pid));
                        continue;
                    }
                    Log::warning(LOGMSG("Heroic/Dark1HGL pid %1 did not exit on SIGTERM; sending SIGKILL").arg(target.pid));
                    kill_verified_heroic_children(target.pid);
                    if (::kill(static_cast<pid_t>(target.pid), SIGKILL) == 0 || errno == ESRCH)
                        killed_targets.push_back(target);
                }
            }
            if (!killed_targets.empty()) {
                std::vector<qint64> killed_pids;
                killed_pids.reserve(killed_targets.size());
                for (const LockTarget& t : killed_targets)
                    killed_pids.push_back(t.pid);
                wait_for_pids_exit(killed_pids, info.user_data_dir, 1000);

                // Clean up stale SingletonLock/SingletonSocket left by a SIGKILL'd Electron process
                for (const LockTarget& t : killed_targets) {
                    if (read_singleton_lock_pid(t.dir) == t.pid && ::kill(static_cast<pid_t>(t.pid), 0) == -1 && errno == ESRCH) {
                        QFile::remove(QDir(t.dir).filePath(QStringLiteral("SingletonLock")));
                        QFile::remove(QDir(t.dir).filePath(QStringLiteral("SingletonSocket")));
                    }
                }
            }
        }
    }

    if (info.is_flatpak) {
        const helpers::FlatpakPsState fp_state = flatpak_heroic_state();
        if (fp_state.running) {
            bool transfer_active = false;
            bool game_active = false;
            for (qint64 fp_pid : fp_state.pids) {
                helpers::HeroicTransferKind transfer = active_heroic_transfer_kind(fp_pid);
                if (transfer == helpers::HeroicTransferKind::SaveSync) {
                    Log::info(LOGMSG("Flatpak Heroic pid %1 is running cloud save sync (%2); waiting for it to finish before closing")
                        .arg(fp_pid).arg(phase));
                    constexpr int max_sync_wait_ms = 30000;
                    constexpr int poll_step_ms = 100;
                    for (int waited = 0; waited < max_sync_wait_ms; waited += poll_step_ms) {
                        if (::kill(static_cast<pid_t>(fp_pid), 0) != 0) {
                            transfer = helpers::HeroicTransferKind::None;
                            break;
                        }
                        transfer = active_heroic_transfer_kind(fp_pid);
                        if (transfer != helpers::HeroicTransferKind::SaveSync)
                            break;
                        pump_ui_sleep(poll_step_ms);
                    }
                }

                if (transfer != helpers::HeroicTransferKind::None) {
                    Log::warning(LOGMSG("Flatpak Heroic pid %1 has an active %2 (%3); leaving it running to avoid data loss")
                        .arg(fp_pid)
                        .arg(transfer == helpers::HeroicTransferKind::SaveSync
                            ? QStringLiteral("cloud save sync")
                            : QStringLiteral("download"))
                        .arg(phase));
                    transfer_active = true;
                    break;
                }

                if (heroic_has_game_like_descendant(fp_pid)
                    || heroic_has_browser_sideload(fp_pid, info.user_data_dir)) {
                    Log::warning(LOGMSG(
                        "Flatpak Heroic pid %1 still has a running game (%2); leaving it running")
                        .arg(fp_pid).arg(phase));
                    game_active = true;
                    break;
                }
            }

            // running=true with empty PIDs means we cannot verify transfers/games —
            // refuse to kill the sandbox rather than risk an in-progress session.
            if (!transfer_active && !game_active && flatpak_heroic_state().running) {
                if (fp_state.pids.empty()) {
                    Log::warning(LOGMSG(
                        "Flatpak Heroic appears running but PIDs are unavailable (%1); "
                        "leaving it alone").arg(phase));
                } else {
                Log::info(LOGMSG("Closing Flatpak Heroic instance (%1)").arg(phase));
                QProcess kill_proc;
                const QString cmd = providers::flatpak_cli_path().isEmpty()
                    ? QStringLiteral("flatpak")
                    : providers::flatpak_cli_path();
                const QStringList args {
                    QStringLiteral("kill"),
                    QStringLiteral("com.heroicgameslauncher.hgl"),
                };
                kill_proc.setProcessEnvironment(sanitized_child_environment(cmd, args));
                kill_proc.start(cmd, args);
                if (!kill_proc.waitForFinished(5000)) {
                    kill_proc.kill();
                    kill_proc.waitForFinished(500);
                }
                // Wait for the Flatpak sandbox to actually disappear before launching a new one
                for (int waited = 0; waited < 3000; waited += 100) {
                    if (!flatpak_heroic_state().running)
                        break;
                    pump_ui_sleep(100);
                }
                } // else: pids available
            }
        }
    }

    return !heroic_profile_still_locked(info);
}

std::vector<qint64> list_live_pids()
{
    std::vector<qint64> pids;
    const QStringList entries = QDir(QStringLiteral("/proc")).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    pids.reserve(static_cast<size_t>(entries.size()));
    for (const QString& entry : entries) {
        bool ok = false;
        const qint64 pid = entry.toLongLong(&ok);
        if (ok && pid > 1)
            pids.push_back(pid);
    }
    return pids;
}

QString process_stem(QString name)
{
    name = name.toLower();
    if (name.endsWith(QLatin1String(".exe")))
        name.chop(4);
    return name;
}

bool pid_is_wine_session_helper(qint64 pid)
{
    const QString proc_dir = QStringLiteral("/proc/%1").arg(pid);
    const QString exe_name = QFileInfo(read_symlink_raw(proc_dir + QLatin1String("/exe"))).fileName().toLower();
    QString comm;
    QFile comm_file(proc_dir + QLatin1String("/comm"));
    if (comm_file.open(QIODevice::ReadOnly))
        comm = QString::fromLocal8Bit(comm_file.readAll()).trimmed().toLower();

    const auto is_helper = [](const QString& stem) {
        return stem == QLatin1String("wineserver")
            || stem == QLatin1String("wineserver64")
            || stem == QLatin1String("services")
            || stem == QLatin1String("explorer")
            || stem == QLatin1String("rpcss")
            || stem == QLatin1String("winedevice")
            || stem == QLatin1String("plugplay")
            || stem == QLatin1String("svchost")
            || stem == QLatin1String("conhost")
            || stem == QLatin1String("rundll32");
    };
    return is_helper(process_stem(exe_name)) || is_helper(process_stem(comm));
}

bool pid_is_live_game_like(qint64 pid)
{
    const QString proc_dir = QStringLiteral("/proc/%1").arg(pid);
    if (!QFileInfo::exists(proc_dir) || proc_pid_is_exited(proc_dir))
        return false;
    if (pid_is_wine_session_helper(pid))
        return false;
    const QString exe_path = read_symlink_raw(proc_dir + QLatin1String("/exe"));
    const QString exe_name = QFileInfo(exe_path).fileName().toLower();
    QString comm;
    QFile comm_file(proc_dir + QLatin1String("/comm"));
    if (comm_file.open(QIODevice::ReadOnly))
        comm = QString::fromLocal8Bit(comm_file.readAll()).trimmed().toLower();
    return helpers::heroic_descendant_is_game_like(exe_name, comm, read_proc_argv(proc_dir), exe_path);
}

std::vector<qint64> new_launch_tree_pids(const std::vector<qint64>& baseline)
{
    std::unordered_set<qint64> known(baseline.begin(), baseline.end());
    std::vector<qint64> found;
    // Launch-URL children are adopted by Chiron after Heroic exits. Unrelated
    // desktop processes are not in this tree, so they cannot hold the session.
    for (qint64 pid : find_descendant_pids(static_cast<qint64>(::getpid()))) {
        if (known.count(pid) != 0)
            continue;
        if (pid_is_live_game_like(pid))
            found.push_back(pid);
    }
    return found;
}

void reap_adopted_launch_children()
{
    // Subreaper adoption leaves exited handoff processes as zombies until waited.
    // Reap only our own children so QProcess and other waiters keep their status.
    const std::vector<qint64> children = find_descendant_pids(static_cast<qint64>(::getpid()));
    for (qint64 pid : children) {
        QFile status_file(QStringLiteral("/proc/%1/status").arg(pid));
        if (!status_file.open(QIODevice::ReadOnly))
            continue;
        const QByteArray status = status_file.readAll();
        const int ppid_idx = status.indexOf("\nPPid:\t");
        if (ppid_idx < 0)
            continue;
        const int val_start = ppid_idx + 7;
        int val_end = status.indexOf('\n', val_start);
        if (val_end < 0)
            val_end = status.size();
        const qint64 ppid = status.mid(val_start, val_end - val_start).trimmed().toLongLong();
        if (ppid != static_cast<qint64>(::getpid()))
            continue;
        if (status.contains("State:\tZ") || status.contains("State:\tX"))
            ::waitpid(static_cast<pid_t>(pid), nullptr, WNOHANG);
    }
}

void wait_for_launch_url_handoff(const std::vector<qint64>& baseline)
{
    // Heroic returns as soon as `wine start <launchUrl>` exits. Give the handed-off
    // app a moment to appear, then keep the Chiron session open until that launch
    // tree exits. Do not follow unrelated processes or Wine's leftover server.
    constexpr int kAppearMs = 8000;
    constexpr int kStepMs = 250;
    std::unordered_set<qint64> watched;
    QElapsedTimer appear;
    appear.start();
    while (appear.elapsed() < kAppearMs) {
        reap_adopted_launch_children();
        for (qint64 pid : new_launch_tree_pids(baseline))
            watched.insert(pid);
        if (!watched.empty())
            break;
        pump_ui_sleep(kStepMs);
    }
    if (watched.empty()) {
        reap_adopted_launch_children();
        return;
    }

    Log::info(LOGMSG("Waiting for the launch-URL sideload to exit"));
    while (true) {
        reap_adopted_launch_children();
        for (qint64 pid : new_launch_tree_pids(baseline))
            watched.insert(pid);

        bool any_live = false;
        for (qint64 pid : watched) {
            const QString proc_dir = QStringLiteral("/proc/%1").arg(pid);
            if (QFileInfo::exists(proc_dir) && !proc_pid_is_exited(proc_dir) && pid_is_live_game_like(pid)) {
                any_live = true;
                break;
            }
        }
        if (!any_live) {
            reap_adopted_launch_children();
            return;
        }
        pump_ui_sleep(kStepMs);
    }
}
#endif

} // namespace


namespace helpers {
QString abs_launchcmd(const QString& cmd, const QString& base_dir)
{
    Q_ASSERT(!cmd.isEmpty());

    if (!contains_slash(cmd))
        return cmd;

    return ::clean_abs_path(QFileInfo(base_dir, cmd));
}

QString abs_workdir(const QString& workdir, const QString& base_dir, const QString& fallback_workdir)
{
    if (workdir.isEmpty())
        return fallback_workdir;

    return ::clean_abs_path(QFileInfo(base_dir, workdir));
}

#ifdef Q_OS_LINUX
QString read_sideload_target_exe(const QString& config_root, const QString& app_name)
{
    QFile file(config_root + QStringLiteral("/GamesConfig/") + app_name + QStringLiteral(".json"));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject())
        return {};
    const QJsonObject root = doc.object();
    const QJsonObject settings = root.value(app_name).isObject()
        ? root.value(app_name).toObject()
        : root;
    return settings.value(QLatin1String("targetExe")).toString().trimmed();
}

void classify_sideload_launch(const QString& config_root, const QString& app_name, HeroicLaunchInfo& info)
{
    if (config_root.isEmpty() || app_name.isEmpty())
        return;

    QFile library(config_root + QStringLiteral("/sideload_apps/library.json"));
    if (!library.open(QIODevice::ReadOnly | QIODevice::Text))
        return;
    const QJsonDocument doc = QJsonDocument::fromJson(library.readAll());
    QJsonArray games;
    if (doc.isObject())
        games = doc.object().value(QLatin1String("games")).toArray();
    else if (doc.isArray())
        games = doc.array();

    for (const QJsonValue& value : games) {
        const QJsonObject game = value.toObject();
        if (game.value(QLatin1String("app_name")).toString().trimmed() != app_name)
            continue;

        const QString browser_url = game.value(QLatin1String("browserUrl")).toString().trimmed();
        const QString launch_url = game.value(QLatin1String("launchUrl")).toString().trimmed();
        QString executable = game.value(QLatin1String("install")).toObject()
            .value(QLatin1String("executable")).toString().trimmed();
        const QString target_exe = read_sideload_target_exe(config_root, app_name);
        if (!target_exe.isEmpty())
            executable = target_exe;

        // Heroic opens browserUrl before it considers an executable or launchUrl.
        info.sideload_browser = !browser_url.isEmpty();
        info.sideload_launch_url = !info.sideload_browser && !launch_url.isEmpty() && executable.isEmpty();
        return;
    }
}

HeroicLaunchInfo extract_heroic_launch_info(const QString& command, const QStringList& args)
{
    HeroicLaunchInfo info;

    bool has_heroic_uri = false;
    for (int i = 0; i < args.size(); ++i) {
        const QString& arg = args.at(i);
        if (arg.startsWith(QLatin1String("heroic://"), Qt::CaseInsensitive)) {
            const QUrl url(arg);
            if (url.scheme().compare(QLatin1String("heroic"), Qt::CaseInsensitive) == 0
                && url.host().compare(QLatin1String("launch"), Qt::CaseInsensitive) == 0) {
                has_heroic_uri = true;
            }
        }
        else if (arg == QLatin1String("--no-gui")) {
            info.is_no_gui = true;
        }
        else if (arg.startsWith(QLatin1String("--user-data-dir="))) {
            info.user_data_dir = arg.mid(QStringLiteral("--user-data-dir=").size());
        }
        else if (arg == QLatin1String("--user-data-dir") && i + 1 < args.size()) {
            info.user_data_dir = args.at(i + 1);
        }
        if (arg.compare(QLatin1String("com.heroicgameslauncher.hgl"), Qt::CaseInsensitive) == 0)
            info.is_flatpak = true;
    }

    if (!has_heroic_uri)
        return {};

    info.is_heroic_launch = true;
    if (QFileInfo(command).fileName().compare(QLatin1String("flatpak"), Qt::CaseInsensitive) == 0)
        info.is_flatpak = true;

    QString sideload_app;
    for (const QString& arg : args) {
        if (!arg.startsWith(QLatin1String("heroic://"), Qt::CaseInsensitive))
            continue;
        const QUrl url(arg);
        if (url.scheme().compare(QLatin1String("heroic"), Qt::CaseInsensitive) != 0
            || url.host().compare(QLatin1String("launch"), Qt::CaseInsensitive) != 0) {
            continue;
        }
        const QStringList path_parts = url.path().split(QLatin1Char('/'), Qt::SkipEmptyParts);
        if (path_parts.size() >= 2
            && path_parts.at(0).compare(QLatin1String("sideload"), Qt::CaseInsensitive) == 0) {
            sideload_app = path_parts.last();
        }
    }
    if (!sideload_app.isEmpty()) {
        QString config_root = info.user_data_dir;
        if (config_root.isEmpty() && info.is_flatpak) {
            const QByteArray home_env = qgetenv("HOME");
            const QString home = !home_env.isEmpty()
                ? QString::fromLocal8Bit(home_env)
                : QDir::homePath();
            config_root = home + QStringLiteral("/.var/app/com.heroicgameslauncher.hgl/config/heroic");
        }
        classify_sideload_launch(config_root, sideload_app, info);
    }
    return info;
}

qint64 parse_singleton_lock_target(const QString& target, const QString& local_hostname)
{
    const int dash = target.lastIndexOf(QChar('-'));
    if (dash <= 0 || dash + 1 >= target.size())
        return 0;

    // Without a local hostname we cannot tell local locks from NFS/foreign ones.
    if (local_hostname.isEmpty())
        return 0;

    const QString lock_host = target.left(dash);
    const QString short_local = local_hostname.section(QChar('.'), 0, 0);
    const QString short_lock = lock_host.section(QChar('.'), 0, 0);
    if (lock_host.compare(local_hostname, Qt::CaseInsensitive) != 0
        && short_lock.compare(short_local, Qt::CaseInsensitive) != 0) {
        return 0;
    }

    bool ok = false;
    const qint64 pid = target.mid(dash + 1).toLongLong(&ok);
    return (ok && pid > 1) ? pid : 0;
}

bool matches_heroic_process(
    const QString& exe_path,
    const QString& comm,
    const QStringList& argv,
    const QString& expected_user_data_dir)
{
    const QString exe_name = QFileInfo(exe_path).fileName().toLower();
    const QString comm_l = comm.trimmed().toLower();
    const QString argv0_name = argv.isEmpty() ? QString() : QFileInfo(argv.first()).fileName().toLower();

    const auto is_self_name = [](const QString& s) {
        return s.contains(QLatin1String("pegasus")) || s.contains(QLatin1String("chiron"));
    };
    if (is_self_name(exe_name) || is_self_name(comm_l) || is_self_name(argv0_name))
        return false;

    const auto is_heroic_name = [](const QString& s) {
        return s.contains(QLatin1String("heroic"))
            || s.contains(QLatin1String("dark1hgl"))
            || s.contains(QLatin1String("dark1-hgl"));
    };
    if (is_heroic_name(exe_name) || is_heroic_name(comm_l) || is_heroic_name(argv0_name))
        return true;

    // Stock Heroic/Dark1HGL started from a .desktop often has no --user-data-dir on
    // argv (default profile). Name match above covers those. The fallback below
    // catches Electron helpers that only expose the profile via argv.
    if (!expected_user_data_dir.isEmpty()) {
        const QString clean_expected = QDir::cleanPath(expected_user_data_dir);
        for (int i = 1; i < argv.size(); ++i) {
            const QString& arg = argv.at(i);
            if (arg.startsWith(QLatin1String("--user-data-dir="))) {
                const QString val = QDir::cleanPath(arg.mid(QStringLiteral("--user-data-dir=").size()));
                if (val == clean_expected)
                    return true;
            }
            else if (arg == QLatin1String("--user-data-dir") && i + 1 < argv.size()) {
                if (QDir::cleanPath(argv.at(i + 1)) == clean_expected)
                    return true;
            }
        }
    }

    return false;
}

bool path_mentions_heroic_launcher(const QString& path)
{
    const QString lower = path.toLower();
    return lower.contains(QLatin1String("heroic"))
        || lower.contains(QLatin1String("dark1hgl"))
        || lower.contains(QLatin1String("dark1-hgl"));
}

bool is_heroic_store_helper_process(
    const QString& exe_path,
    const QString& exe_name,
    const QString& comm,
    const QStringList& argv)
{
    const auto stem_of = [](QString s) {
        s = s.toLower();
        if (s.endsWith(QLatin1String(".exe")))
            s.chop(4);
        return s;
    };
    const QString exe_stem = stem_of(exe_name);
    const QString comm_stem = stem_of(comm);

    const auto is_launcher_stem = [](const QString& stem) {
        return stem.contains(QLatin1String("heroic"))
            || stem.contains(QLatin1String("dark1hgl"))
            || stem.contains(QLatin1String("dark1-hgl"));
    };
    if (is_launcher_stem(exe_stem) || is_launcher_stem(comm_stem))
        return true;
    if (path_mentions_heroic_launcher(exe_path))
        return true;

    const auto is_exact_cli = [](const QString& stem) {
        return stem == QLatin1String("gogdl")
            || stem == QLatin1String("legendary")
            || stem == QLatin1String("nile")
            || stem == QLatin1String("aria2c");
    };

    // Wine game binaries often end in .exe — never treat those as store CLIs
    // unless they live under a Heroic/Dark1HGL tree (checked above via exe_path).
    const bool exe_is_wine_game = exe_name.endsWith(QLatin1String(".exe"), Qt::CaseInsensitive)
        || comm.endsWith(QLatin1String(".exe"), Qt::CaseInsensitive);
    if (exe_is_wine_game)
        return false;

    if (is_exact_cli(exe_stem) || is_exact_cli(comm_stem))
        return true;

    for (const QString& arg : argv) {
        const QString base = stem_of(QFileInfo(arg).fileName());
        if (!is_exact_cli(base))
            continue;
        if (path_mentions_heroic_launcher(arg))
            return true;
        if (!arg.contains(QLatin1Char('/')) && !arg.contains(QLatin1Char('\\')))
            return true;
    }
    return false;
}

HeroicTransferKind classify_heroic_transfer_argv(const QStringList& argv)
{
    if (argv.isEmpty())
        return HeroicTransferKind::None;

    int tool_idx = -1;
    bool is_aria2 = false;
    // Scan the full argv: wrappers (env, flatpak-spawn, nice, …) often push the
    // real tool past the first few slots.
    for (int i = 0; i < argv.size(); ++i) {
        const QString name = QFileInfo(argv.at(i)).fileName().toLower();
        if (name.contains(QLatin1String("aria2c"))) {
            tool_idx = i;
            is_aria2 = true;
            break;
        }
        if (name.contains(QLatin1String("gogdl"))
            || name.contains(QLatin1String("legendary"))
            || name.contains(QLatin1String("nile"))) {
            tool_idx = i;
            break;
        }
    }
    if (tool_idx < 0)
        return HeroicTransferKind::None;
    if (is_aria2)
        return HeroicTransferKind::Download;

    for (int i = tool_idx + 1; i < argv.size(); ++i) {
        const QString arg = argv.at(i).trimmed().toLower();
        // gogdl uses save-sync; legendary uses sync-saves.
        if (arg == QLatin1String("save-sync") || arg == QLatin1String("sync-saves"))
            return HeroicTransferKind::SaveSync;
        if (arg == QLatin1String("download")
            || arg == QLatin1String("install")
            || arg == QLatin1String("update")
            || arg == QLatin1String("repair")
            || arg == QLatin1String("verify")) {
            return HeroicTransferKind::Download;
        }
    }
    return HeroicTransferKind::None;
}

bool heroic_descendant_is_game_like(
    const QString& exe_name,
    const QString& comm,
    const QStringList& argv,
    const QString& exe_path)
{
    // Chromium runtime noise under Heroic or under an Electron/CEF game — never the game itself.
    const auto is_electron_runtime_noise = [](const QString& s) {
        return s.contains(QLatin1String("chrome-sandbox"))
            || s.contains(QLatin1String("crashpad"))
            || s == QLatin1String("zygote")
            || s == QLatin1String("broker")
            || s.endsWith(QLatin1String("-broker"));
    };
    // Short-lived wrappers / unix utilities during Proton/Wine startup must not
    // arm the 10s post-game idle timer, and must not block pre-launch close.
    // Do NOT blanket-ignore python* — Ren'Py/Python games must count as the game.
    const auto is_transient_launch_noise = [](const QString& s) {
        return s == QLatin1String("bash")
            || s == QLatin1String("sh")
            || s == QLatin1String("dash")
            || s == QLatin1String("zsh")
            || s == QLatin1String("sleep")
            || s == QLatin1String("true")
            || s == QLatin1String("false")
            || s == QLatin1String("cat")
            || s == QLatin1String("tee")
            || s == QLatin1String("wineboot")
            || s == QLatin1String("start.exe");
    };

    if (is_heroic_store_helper_process(exe_path, exe_name, comm, argv))
        return false;
    if (is_electron_runtime_noise(exe_name) || is_electron_runtime_noise(comm))
        return false;
    if (is_transient_launch_noise(exe_name) || is_transient_launch_noise(comm))
        return false;

    // python wrappers running store CLIs (not Ren'Py games).
    if (exe_name.startsWith(QLatin1String("python")) || comm.startsWith(QLatin1String("python"))) {
        for (const QString& arg : argv) {
            const QString base = QFileInfo(arg).fileName().toLower();
            if (base == QLatin1String("gogdl")
                || base == QLatin1String("legendary")
                || base == QLatin1String("nile")
                || base.startsWith(QLatin1String("gogdl"))
                || base.startsWith(QLatin1String("legendary"))) {
                return false;
            }
        }
    }

    const auto argv0_is_heroic_launcher = [&argv]() {
        if (argv.isEmpty())
            return false;
        const QString base = QFileInfo(argv.first()).fileName().toLower();
        return base.contains(QLatin1String("heroic"))
            || base.contains(QLatin1String("dark1hgl"))
            || base.contains(QLatin1String("dark1-hgl"));
    };
    const auto argv_has_heroic_user_data = [&argv]() {
        for (const QString& arg : argv) {
            const QString lower = arg.toLower();
            if ((lower.contains(QLatin1String("user-data-dir"))
                 || lower.contains(QLatin1String("/.config/")))
                && (lower.contains(QLatin1String("heroic"))
                    || lower.contains(QLatin1String("dark1hgl"))
                    || lower.contains(QLatin1String("dark1-hgl")))) {
                return true;
            }
        }
        return false;
    };

    const bool looks_electron = exe_name.contains(QLatin1String("electron"))
        || comm.contains(QLatin1String("electron"))
        || exe_name.contains(QLatin1String("cef"))
        || comm.contains(QLatin1String("cef"));
    // Heroic helpers may use argv0=electron; detect via launcher basename or profile dir.
    if (looks_electron
        && (argv0_is_heroic_launcher()
            || argv_has_heroic_user_data()
            || path_mentions_heroic_launcher(exe_path))) {
        return false;
    }

    return true;
}

FlatpakPsState parse_flatpak_ps_output(const QString& output, const QString& app_id)
{
    FlatpakPsState state;
    if (app_id.isEmpty())
        return state;

    static const QRegularExpression ws_re(QStringLiteral("\\s+"));
    const QStringList lines = output.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString& raw_line : lines) {
        const QString line = raw_line.trimmed();
        if (line.isEmpty())
            continue;
        const QStringList cols = line.split(ws_re, Qt::SkipEmptyParts);
        if (cols.isEmpty() || cols.first().compare(app_id, Qt::CaseInsensitive) != 0)
            continue;

        state.running = true;
        if (cols.size() >= 2) {
            bool ok = false;
            const qint64 pid = cols.at(1).toLongLong(&ok);
            if (ok && pid > 1 && std::find(state.pids.cbegin(), state.pids.cend(), pid) == state.pids.cend())
                state.pids.push_back(pid);
        }
    }
    return state;
}

QString detect_heroic_fatal_launch_error(const QString& line)
{
    const QString trimmed = line.trimmed();
    if (trimmed.isEmpty())
        return {};

    if (trimmed.contains(QLatin1String("Could not receive game data for "), Qt::CaseInsensitive)
        || trimmed.contains(QLatin1String("No appName in protocol URL"), Qt::CaseInsensitive)
        || trimmed.contains(QLatin1String("Was not possible to launch using "), Qt::CaseInsensitive)
        || (trimmed.contains(QLatin1String("ProtocolHandler"), Qt::CaseInsensitive)
            && trimmed.contains(QLatin1String("not installed."), Qt::CaseInsensitive))) {
        return trimmed;
    }

    return {};
}
#endif
} // namespace helpers


ProcessLauncher::ProcessLauncher(QObject* parent)
    : QObject(parent)
    , m_process(nullptr)
    , m_waiting_after_teardown(false)
#ifdef Q_OS_LINUX
    , m_launch_preparing(false)
#endif
{}

void ProcessLauncher::onLaunchRequested(const model::GameFile* q_gamefile)
{
    Q_ASSERT(q_gamefile);
#ifndef Q_OS_ANDROID
#ifdef Q_OS_LINUX
    if (m_launch_preparing) {
        const QString message = LOGMSG("A game launch is already being prepared; ignoring duplicate launch request");
        Log::warning(message);
        emit processLaunchError(message);
        return;
    }
#endif
    if (m_process) {
        if (m_process->state() == QProcess::NotRunning) {
            Log::warning(LOGMSG("Cleaning up finished game process before launching"));
            afterRun();
        } else {
            const QString message = LOGMSG("A game process is already running; ignoring duplicate launch request");
            Log::warning(message);
            emit processLaunchError(message);
            return;
        }
    }
#endif

    const model::GameFile& gamefile = *q_gamefile;
    const model::Game& game = *gamefile.parentGame();

    const QString raw_launch_cmd =
#if defined(Q_OS_LINUX) && defined(PEGASUS_INSIDE_FLATPAK)
        QLatin1String("flatpak-spawn --host ") + game.launchCmd();
#else
        game.launchCmd();
#endif


    // TODO: in the future, check the gamefile's own launch command first

    QStringList args = ::utils::tokenize_command(raw_launch_cmd);
    for (QString& arg : args)
        replace_variables(arg, gamefile.fileinfo());

    QString command = args.isEmpty() ? QString() : args.takeFirst();
    if (command.isEmpty()) {
        const QString message = LOGMSG("Cannot launch the game `%1` because there is no launch command defined for it.")
            .arg(game.title());
        Log::warning(message);
        emit processLaunchError(message);
        return;
    }
    command = helpers::abs_launchcmd(command, game.launchCmdBasedir());

#ifdef Q_OS_ANDROID
    const bool android_command_valid = command.toLower() == QLatin1String("am");
    const bool android_args_valid = !args.isEmpty() && args.first().toLower() == QLatin1String("start");
    if (!android_command_valid || !android_args_valid) {
        const QString message = LOGMSG("Only 'am start' commands are supported at the moment");
        Log::warning(message);
        emit processLaunchError(message);
        return;
    }
#endif

#ifdef Q_OS_WINDOWS
    const QFileInfo command_finfo(command);
    if (command_finfo.isShortcut()) {
        args = QStringList {
            QStringLiteral("/q"),
            QStringLiteral("/c"),
            command,
        } + args;
        command = QStringLiteral("cmd");
    }
#endif

    const QString default_workdir = contains_slash(command)
        ? QFileInfo(command).absolutePath()
        : gamefile.fileinfo().absolutePath();

    QString workdir = game.launchWorkdir();
    replace_variables(workdir, gamefile.fileinfo());
    workdir = helpers::abs_workdir(workdir, game.launchCmdBasedir(), default_workdir);


    runProcess(command, args, workdir, gamefile.fileinfo().absoluteFilePath());
}

void ProcessLauncher::runProcess(
    const QString& command,
    const QStringList& args,
    const QString& workdir,
    const QString& game_path)
{
    Log::info(LOGMSG("Executing command: [`%1`]").arg(serialize_command(command, args)));
    Log::info(LOGMSG("Working directory: `%1`").arg(::pretty_path(workdir)));

#ifndef Q_OS_ANDROID
    Q_ASSERT(!m_process);

#ifdef Q_OS_LINUX
    m_heroic_launch = helpers::extract_heroic_launch_info(command, args);
    m_heroic_stdout_buf.clear();
    m_heroic_fatal_error.clear();
    m_heroic_abort_triggered = false;

    if (m_heroic_launch.is_heroic_launch) {
        m_launch_baseline_pids = find_descendant_pids(static_cast<qint64>(::getpid()));
        if (m_heroic_launch.sideload_launch_url) {
            int previous = 0;
            if (::prctl(PR_GET_CHILD_SUBREAPER, &previous) == 0)
                m_launch_url_subreaper_prev = previous;
            if (::prctl(PR_SET_CHILD_SUBREAPER, 1) == 0)
                m_launch_url_subreaper = true;
        }
        // Close any pre-existing GUI/tray instance *before* allocating m_process
        // and before beforeRun(), so a busy session never fires PROCESS_STARTED
        // / TerminalKbd without a matching finish.
        m_launch_preparing = true;
        const bool ready = close_heroic_instances(m_heroic_launch, QStringLiteral("before launch"));
        m_launch_preparing = false;
        if (!ready) {
            const QString message = LOGMSG(
                "Heroic/Dark1HGL is busy (game running, download, or cloud save sync) and still "
                "holds its session lock; try launching again when that finishes.");
            Log::warning(message);
            emit processLaunchError(message);
            return;
        }
    }
#endif

    beforeRun(game_path);
    m_process = new QProcess(this);

    // set up signals and slots
    connect(m_process, &QProcess::started, this, &ProcessLauncher::onProcessStarted);
    connect(m_process, &QProcess::errorOccurred, this, &ProcessLauncher::onProcessError);
    connect(m_process, static_cast<void(QProcess::*)(int, QProcess::ExitStatus)>(&QProcess::finished),
            this, &ProcessLauncher::onProcessFinished);

    // run the command
    m_process->setProcessChannelMode(QProcess::ForwardedChannels);
    m_process->setInputChannelMode(QProcess::ForwardedInputChannel);
    m_process->setWorkingDirectory(workdir);

#ifdef Q_OS_LINUX
    if (m_heroic_launch.is_heroic_launch && m_heroic_launch.is_no_gui) {
        // Observe stdout/stderr (while forwarding to stderr) so Chiron can
        // detect headless Dark1HGL/Heroic early-return errors that otherwise
        // leave Electron alive with no window and deadlock the wait.
        m_process->setProcessChannelMode(QProcess::MergedChannels);
        connect(m_process, &QProcess::readyReadStandardOutput,
                this, &ProcessLauncher::onHeroicOutputReady);
    }

    // Chiron ships as an AppImage. Child launchers (Dark1HGL AppImage, Proton,
    // native GOG start.sh) inherit LD_LIBRARY_PATH/APPDIR/etc. and then fail
    // silently or misbehave. Strip the AppImage/Qt overrides for every child.
    m_process->setProcessEnvironment(sanitized_child_environment(command, args));
#endif

    m_process->start(command, args, QProcess::ReadOnly);
    m_process->waitForStarted(-1);

#else // Q_OS_ANDROID
    const QString result = android::run_am_call(args);
    if (result.isEmpty()) {
        emit processLaunchOk();
        Log::info(LOGMSG("Activity finished"));
    }
    else {
        const QString message = pretty_android_exception(result).arg(result);
        emit processLaunchError(message);
        Log::warning(message);
        afterRun();
    }

#endif // Q_OS_ANDROID
}

#ifdef Q_OS_LINUX
void ProcessLauncher::drainHeroicOutput(const bool flush_remaining)
{
    if (!m_process)
        return;

    const QByteArray chunk = m_process->readAllStandardOutput();
    if (!chunk.isEmpty()) {
        std::fwrite(chunk.constData(), 1, static_cast<size_t>(chunk.size()), stderr);
        std::fflush(stderr);
        m_heroic_stdout_buf += QString::fromLocal8Bit(chunk);
    }

    constexpr int MAX_STDOUT_BUF_LEN = 16 * 1024;
    const auto inspect_line = [this](const QString& line) {
        if (!m_heroic_fatal_error.isEmpty())
            return;
        const QString err = helpers::detect_heroic_fatal_launch_error(line);
        if (!err.isEmpty()) {
            m_heroic_fatal_error = err;
            Log::warning(LOGMSG("Heroic/Dark1HGL reported a fatal pre-launch error: %1").arg(err));
            if (!m_waiting_after_teardown)
                QTimer::singleShot(1500, this, &ProcessLauncher::onHeroicFatalGraceTimeout);
        }
    };
    const auto next_line_break = [](const QString& buf) {
        const int nl = buf.indexOf(QChar('\n'));
        const int cr = buf.indexOf(QChar('\r'));
        if (nl < 0)
            return cr;
        if (cr < 0)
            return nl;
        return qMin(nl, cr);
    };
    int brk = -1;
    while ((brk = next_line_break(m_heroic_stdout_buf)) >= 0) {
        const QString line = m_heroic_stdout_buf.left(brk);
        m_heroic_stdout_buf.remove(0, brk + 1);
        inspect_line(line);
    }
    if (flush_remaining && !m_heroic_stdout_buf.isEmpty()) {
        inspect_line(m_heroic_stdout_buf);
        m_heroic_stdout_buf.clear();
    }
    if (m_heroic_stdout_buf.length() > MAX_STDOUT_BUF_LEN)
        m_heroic_stdout_buf.remove(0, m_heroic_stdout_buf.length() - MAX_STDOUT_BUF_LEN);
}

void ProcessLauncher::onHeroicOutputReady()
{
    drainHeroicOutput();
}

void ProcessLauncher::onHeroicFatalGraceTimeout()
{
    if (!m_process || m_heroic_fatal_error.isEmpty() || m_heroic_abort_triggered)
        return;
    abortStuckHeroicProcess();
}

void ProcessLauncher::abortStuckHeroicProcess()
{
    if (!m_process || m_heroic_abort_triggered)
        return;
    m_heroic_abort_triggered = true;
    const QString fatal_err = m_heroic_fatal_error;
    Log::warning(LOGMSG("Terminating stuck headless Heroic/Dark1HGL after pre-launch error"));
    if (!fatal_err.isEmpty())
        emit processRuntimeError(fatal_err);

    const qint64 heroic_pid = m_process->processId();
    // Tear down store runners first so SIGKILL of the parent does not leave
    // orphaned gogdl/legendary/aria2c helpers behind.
    if (heroic_pid > 1)
        kill_verified_heroic_children(heroic_pid);

    m_process->terminate();
    if (m_process && !m_process->waitForFinished(3000) && m_process && m_process->state() != QProcess::NotRunning) {
        if (heroic_pid > 1)
            kill_verified_heroic_children(heroic_pid);
        m_process->kill();
        if (m_process)
            m_process->waitForFinished(1000);
    }
}
#endif

void ProcessLauncher::onTeardownComplete()
{
#ifndef Q_OS_ANDROID
    // the program may have finished while the delayed teardown was running,
    // in which case processFinished was already emitted
    if (!m_process)
        return;

    m_waiting_after_teardown = true;
#ifdef Q_OS_LINUX
    if (m_heroic_launch.is_heroic_launch && m_heroic_launch.is_no_gui) {
        // Bound the wait: a headless helper that stays alive after the game
        // (tray / ignored --no-gui) must not hang Chiron forever. Long games are
        // fine — we only force-close after game-like descendants have gone away.
        constexpr int kFatalGraceMs = 1500;
        constexpr int kPostGameIdleMs = 10000;
        constexpr int kNoGameSeenMs = 120000;
        QElapsedTimer fatal_timer;
        QElapsedTimer overall_timer;
        QElapsedTimer post_game_idle;
        overall_timer.start();
        bool saw_game_child = false;
        while (m_process && m_process->state() != QProcess::NotRunning) {
            m_process->waitForReadyRead(250);
            drainHeroicOutput();
            if (!m_heroic_fatal_error.isEmpty()) {
                if (!fatal_timer.isValid())
                    fatal_timer.start();
                else if (fatal_timer.elapsed() >= kFatalGraceMs) {
                    abortStuckHeroicProcess();
                    break;
                }
            }

            const qint64 heroic_pid = m_process ? m_process->processId() : 0;
            // Never force-close while cloud save-sync / downloads are still running.
            // Restart the "no game seen" budget so a long pre-launch sync does not
            // burn the 120s window — but cap total transfer wait so a wedged
            // aria2c/save-sync cannot park Chiron forever after UI teardown.
            constexpr int kMaxTransferWaitMs = 600000; // 10 minutes
            const bool transfer_active = heroic_pid > 1
                && active_heroic_transfer_kind(heroic_pid) != helpers::HeroicTransferKind::None;
            if (transfer_active) {
                post_game_idle.invalidate();
                if (overall_timer.elapsed() >= kMaxTransferWaitMs) {
                    Log::warning(LOGMSG(
                        "Headless Heroic/Dark1HGL transfer did not finish within %1s; closing it")
                        .arg(kMaxTransferWaitMs / 1000));
                    if (!m_heroic_abort_triggered) {
                        m_heroic_fatal_error = LOGMSG(
                            "Heroic/Dark1HGL cloud sync or download stalled; closing the helper");
                        abortStuckHeroicProcess();
                    }
                    break;
                }
                continue;
            }
            if (m_heroic_launch.sideload_browser) {
                // The browser game is a window inside Heroic/Dark1HGL, not a child process.
                // --no-gui keeps that helper alive until the window closes.
                saw_game_child = true;
                post_game_idle.invalidate();
            } else if (heroic_pid > 1 && heroic_has_game_like_descendant(heroic_pid)) {
                saw_game_child = true;
                post_game_idle.invalidate();
            } else if (saw_game_child) {
                if (!post_game_idle.isValid())
                    post_game_idle.start();
                else if (post_game_idle.elapsed() >= kPostGameIdleMs) {
                    Log::warning(LOGMSG(
                        "Headless Heroic/Dark1HGL is still running with no game process; closing it"));
                    if (!m_heroic_abort_triggered) {
                        m_heroic_fatal_error = LOGMSG(
                            "Heroic/Dark1HGL did not exit after the game; closing the stuck helper");
                        abortStuckHeroicProcess();
                    }
                    break;
                }
            } else if (overall_timer.elapsed() >= kNoGameSeenMs) {
                Log::warning(LOGMSG(
                    "Headless Heroic/Dark1HGL never started a game process; closing it"));
                if (!m_heroic_abort_triggered) {
                    m_heroic_fatal_error = LOGMSG(
                        "Heroic/Dark1HGL did not start the game; closing the stuck helper");
                    abortStuckHeroicProcess();
                }
                break;
            }
        }
        if (m_process) {
            drainHeroicOutput(/*flush_remaining=*/true);
            if (m_process->state() != QProcess::NotRunning) {
                const qint64 pid = m_process->processId();
                if (m_heroic_abort_triggered) {
                    if (pid > 1)
                        kill_verified_heroic_children(pid);
                    m_process->kill();
                    m_process->waitForFinished(5000);
                } else if (!m_process->waitForFinished(5000)
                           && m_process
                           && m_process->state() != QProcess::NotRunning) {
                    Log::warning(LOGMSG(
                        "Headless Heroic/Dark1HGL did not exit promptly after the game; killing it"));
                    if (pid > 1)
                        kill_verified_heroic_children(pid);
                    m_process->kill();
                    m_process->waitForFinished(5000);
                }
            }
        }
    }
    else {
        // Bound even non-no-gui waits so a stuck GUI Heroic cannot freeze Chiron.
        constexpr int kGuiHeroicMaxWaitMs = 3600000; // 1 hour
        if (!m_process->waitForFinished(kGuiHeroicMaxWaitMs)
            && m_process
            && m_process->state() != QProcess::NotRunning) {
            Log::warning(LOGMSG("External process did not exit within %1s; killing it")
                .arg(kGuiHeroicMaxWaitMs / 1000));
            const qint64 pid = m_process->processId();
            if (m_heroic_launch.is_heroic_launch && pid > 1)
                kill_verified_heroic_children(pid);
            m_process->kill();
            m_process->waitForFinished(5000);
        }
    }
    if (m_heroic_launch.sideload_launch_url && !m_heroic_abort_triggered)
        wait_for_launch_url_handoff(m_launch_baseline_pids);
#else
    m_process->waitForFinished(-1);
#endif
    // Guarantee m_process is always cleaned up before emitting processFinished(),
    // even if Qt did not deliver QProcess::finished synchronously.
    if (m_process) {
        if (m_process->state() != QProcess::NotRunning) {
#ifdef Q_OS_LINUX
            const qint64 pid = m_process->processId();
            if (m_heroic_launch.is_heroic_launch && pid > 1)
                kill_verified_heroic_children(pid);
#endif
            m_process->kill();
            m_process->waitForFinished(1000);
        }
#ifdef Q_OS_LINUX
        if (m_heroic_launch.is_heroic_launch) {
            if (m_heroic_launch.is_no_gui)
                drainHeroicOutput(/*flush_remaining=*/true);
            close_heroic_instances(m_heroic_launch, QStringLiteral("after game exit"));
        }
#endif
        afterRun();
    }
    m_waiting_after_teardown = false;
#else
    afterRun();
#endif
    emit processFinished();
}

void ProcessLauncher::onProcessStarted()
{
    Q_ASSERT(m_process);
    Log::info(LOGMSG("Process %1 started").arg(m_process->processId()));
    Log::info(SEPARATOR);
    emit processLaunchOk();
}

void ProcessLauncher::onProcessError(QProcess::ProcessError error)
{
    if (!m_process)
        return;

    const QString message = processerror_to_string(error).arg(m_process->program());

    // Only FailedToStart means the process never launched and finished() will not run.
    // For QProcess::Crashed, Qt transitions state to NotRunning before emitting
    // errorOccurred(Crashed) and then immediately emits finished(CrashExit);
    // calling afterRun() here would null out m_process before onProcessFinished() runs.
    if (error == QProcess::FailedToStart) {
        emit processLaunchError(message);
        Log::warning(message);
        afterRun();
        return;
    }

    Log::warning(message);
#ifdef Q_OS_LINUX
    if (m_heroic_abort_triggered)
        return;
#endif
    emit processRuntimeError(message);
}

void ProcessLauncher::onProcessFinished(int exitcode, QProcess::ExitStatus exitstatus)
{
    if (!m_process)
        return;
    Log::info(SEPARATOR);

    switch (exitstatus) {
        case QProcess::NormalExit:
            if (exitcode == 0)
                Log::info(LOGMSG("The external program has finished cleanly"));
            else
                Log::warning(LOGMSG("The external program has finished with error code %1").arg(exitcode));
            break;
        case QProcess::CrashExit:
            Log::warning(LOGMSG("The external program has crashed"));
            break;
    }

#ifdef Q_OS_LINUX
    QString unreported_heroic_error;
    if (m_heroic_launch.is_heroic_launch) {
        if (m_heroic_launch.is_no_gui) {
            drainHeroicOutput(/*flush_remaining=*/true);
            if (!m_heroic_fatal_error.isEmpty() && !m_heroic_abort_triggered)
                unreported_heroic_error = m_heroic_fatal_error;
        }
        close_heroic_instances(m_heroic_launch, QStringLiteral("after game exit"));
    }
    if (!m_waiting_after_teardown
        && m_heroic_launch.sideload_launch_url
        && !m_heroic_abort_triggered) {
        wait_for_launch_url_handoff(m_launch_baseline_pids);
    }
#endif

    afterRun();

#ifdef Q_OS_LINUX
    if (!unreported_heroic_error.isEmpty())
        emit processRuntimeError(unreported_heroic_error);
#endif

    // if the frontend was kept alive, nobody else will report the finish
    if (!m_waiting_after_teardown)
        emit processFinished();
}

void ProcessLauncher::beforeRun(const QString& game_path)
{
    TerminalKbd::enable();
    ScriptRunner::run(ScriptEvent::PROCESS_STARTED, { game_path });
}

void ProcessLauncher::afterRun()
{
#ifdef Q_OS_LINUX
    m_heroic_launch = {};
    m_heroic_stdout_buf.clear();
    m_heroic_fatal_error.clear();
    m_heroic_abort_triggered = false;
    m_launch_baseline_pids.clear();
    if (m_launch_url_subreaper) {
        ::prctl(PR_SET_CHILD_SUBREAPER, m_launch_url_subreaper_prev);
        m_launch_url_subreaper = false;
        m_launch_url_subreaper_prev = 0;
    }
#endif
#ifndef Q_OS_ANDROID
    if (m_process) {
        m_process->disconnect(this);
        m_process->deleteLater();
        m_process = nullptr;
    }
#endif

    ScriptRunner::run(ScriptEvent::PROCESS_FINISHED);
    TerminalKbd::disable();
}
