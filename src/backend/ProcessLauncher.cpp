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
#endif

#include <QDir>
#include <QFile>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QThread>
#include <QUrl>

#ifdef Q_OS_LINUX
#include <cerrno>
#include <csignal>
#include <unistd.h>
#include <vector>
#endif


namespace {
static constexpr auto SEPARATOR = "----------------------------------------";

void replace_env_vars(QString& param)
{
    const auto env = QProcessEnvironment::systemEnvironment();
    const QRegularExpression rx_env(QStringLiteral("{env.([^}]+)}"));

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
        case QProcess::WriteError:
            // We don't communicate with the launched process at the moment
            Q_UNREACHABLE();
            break;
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
#ifdef Q_OS_LINUX
QStringList heroic_lock_dirs(const helpers::HeroicLaunchInfo& info)
{
    QStringList dirs;
    auto add_unique = [&dirs](const QString& raw_path) {
        if (raw_path.isEmpty())
            return;
        const QString clean = QDir::cleanPath(raw_path);
        if (!dirs.contains(clean))
            dirs.append(clean);
    };

    add_unique(info.user_data_dir);

    const QStringList cfg_roots = QStandardPaths::standardLocations(QStandardPaths::GenericConfigLocation);
    const QStringList subdirs {
        QStringLiteral("dark1hgl"),
        QStringLiteral("Dark1HGL"),
        QStringLiteral("heroic"),
        QStringLiteral("Heroic"),
    };
    for (const QString& root : cfg_roots) {
        for (const QString& sub : subdirs)
            add_unique(QDir(root).filePath(sub));
    }
    return dirs;
}

qint64 read_singleton_lock_pid(const QString& dir_path)
{
    const QString lock_path = QDir(dir_path).filePath(QStringLiteral("SingletonLock"));
    char buf[4096];
    const ssize_t len = ::readlink(QFile::encodeName(lock_path).constData(), buf, sizeof(buf) - 1);
    if (len <= 0)
        return 0;
    buf[len] = '\0';
    return helpers::parse_singleton_lock_target(QString::fromLocal8Bit(buf, static_cast<int>(len)));
}

bool proc_pid_is_heroic(qint64 pid, const QString& expected_user_data_dir)
{
    if (pid <= 1 || pid == static_cast<qint64>(::getpid()))
        return false;

    const QString proc_dir = QStringLiteral("/proc/%1").arg(pid);
    QFile status_file(proc_dir + QLatin1String("/status"));
    if (!status_file.open(QIODevice::ReadOnly))
        return false;
    const QByteArray status_bytes = status_file.readAll();
    if (status_bytes.contains("State:\tZ"))
        return false;

    QString comm;
    QFile comm_file(proc_dir + QLatin1String("/comm"));
    if (comm_file.open(QIODevice::ReadOnly))
        comm = QString::fromLocal8Bit(comm_file.readAll()).trimmed().toLower();

    QString cmdline;
    QFile cmd_file(proc_dir + QLatin1String("/cmdline"));
    if (cmd_file.open(QIODevice::ReadOnly)) {
        QByteArray raw = cmd_file.readAll();
        raw.replace('\0', ' ');
        cmdline = QString::fromLocal8Bit(raw).trimmed().toLower();
    }

    if (comm.contains(QLatin1String("pegasus")) || comm.contains(QLatin1String("chiron")))
        return false;

    const auto matches_name = [](const QString& text) {
        return text.contains(QLatin1String("heroic"))
            || text.contains(QLatin1String("dark1hgl"))
            || text.contains(QLatin1String("dark1-hgl"));
    };
    if (matches_name(comm) || matches_name(cmdline))
        return true;

    if (!expected_user_data_dir.isEmpty()
        && cmdline.contains(expected_user_data_dir.toLower())) {
        return true;
    }

    return false;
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
        QThread::msleep(step_ms);
    }
    return false;
}

void close_heroic_instances(const helpers::HeroicLaunchInfo& info, const QString& phase)
{
    std::vector<qint64> pids;
    for (const QString& dir : heroic_lock_dirs(info)) {
        const qint64 pid = read_singleton_lock_pid(dir);
        if (pid <= 1)
            continue;
        if (std::find(pids.begin(), pids.end(), pid) != pids.end())
            continue;
        if (proc_pid_is_heroic(pid, info.user_data_dir))
            pids.push_back(pid);
    }

    if (!pids.empty()) {
        for (qint64 pid : pids) {
            Log::info(LOGMSG("Closing Heroic/Dark1HGL instance (%1, pid %2)").arg(phase).arg(pid));
            ::kill(static_cast<pid_t>(pid), SIGTERM);
        }

        if (!wait_for_pids_exit(pids, info.user_data_dir, 3000)) {
            for (qint64 pid : pids) {
                if (::kill(static_cast<pid_t>(pid), 0) == 0 && proc_pid_is_heroic(pid, info.user_data_dir)) {
                    Log::warning(LOGMSG("Heroic/Dark1HGL pid %1 did not exit on SIGTERM; sending SIGKILL").arg(pid));
                    ::kill(static_cast<pid_t>(pid), SIGKILL);
                }
            }
            wait_for_pids_exit(pids, info.user_data_dir, 1000);
        }
    }

    if (info.is_flatpak) {
        QProcess ps;
        ps.start(QStringLiteral("flatpak"), { QStringLiteral("ps"), QStringLiteral("--columns=application") });
        if (ps.waitForFinished(2000)) {
            const QString out = QString::fromLocal8Bit(ps.readAllStandardOutput());
            if (out.contains(QLatin1String("com.heroicgameslauncher.hgl"), Qt::CaseInsensitive)) {
                Log::info(LOGMSG("Closing Flatpak Heroic instance (%1)").arg(phase));
                QProcess::execute(QStringLiteral("flatpak"), {
                    QStringLiteral("kill"),
                    QStringLiteral("com.heroicgameslauncher.hgl"),
                });
            }
        }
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
HeroicLaunchInfo extract_heroic_launch_info(const QString& command, const QStringList& args)
{
    HeroicLaunchInfo info;

    bool has_heroic_uri = false;
    for (int i = 0; i < args.size(); ++i) {
        const QString& arg = args.at(i);
        if (arg.contains(QLatin1String("heroic://launch/"), Qt::CaseInsensitive))
            has_heroic_uri = true;
        else if (arg.startsWith(QLatin1String("--user-data-dir=")))
            info.user_data_dir = arg.mid(QStringLiteral("--user-data-dir=").size());
        else if (arg == QLatin1String("--user-data-dir") && i + 1 < args.size())
            info.user_data_dir = args.at(i + 1);
        if (arg.compare(QLatin1String("com.heroicgameslauncher.hgl"), Qt::CaseInsensitive) == 0)
            info.is_flatpak = true;
    }

    if (!has_heroic_uri)
        return {};

    info.is_heroic_launch = true;
    if (QFileInfo(command).fileName().compare(QLatin1String("flatpak"), Qt::CaseInsensitive) == 0)
        info.is_flatpak = true;
    return info;
}

qint64 parse_singleton_lock_target(const QString& target)
{
    const int dash = target.lastIndexOf(QChar('-'));
    if (dash < 0 || dash + 1 >= target.size())
        return 0;

    bool ok = false;
    const qint64 pid = target.mid(dash + 1).toLongLong(&ok);
    return (ok && pid > 1) ? pid : 0;
}
#endif
} // namespace helpers


ProcessLauncher::ProcessLauncher(QObject* parent)
    : QObject(parent)
    , m_process(nullptr)
    , m_waiting_after_teardown(false)
{}

void ProcessLauncher::onLaunchRequested(const model::GameFile* q_gamefile)
{
    Q_ASSERT(q_gamefile);
#ifndef Q_OS_ANDROID
    if (m_process) {
        Log::warning(LOGMSG("A game process is already running; ignoring duplicate launch request"));
        return;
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


    beforeRun(gamefile.fileinfo().absoluteFilePath());
    runProcess(command, args, workdir);
}

void ProcessLauncher::runProcess(const QString& command, const QStringList& args, const QString& workdir)
{
    Log::info(LOGMSG("Executing command: [`%1`]").arg(serialize_command(command, args)));
    Log::info(LOGMSG("Working directory: `%3`").arg(::pretty_path(workdir)));

#ifndef Q_OS_ANDROID
    Q_ASSERT(!m_process);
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
    m_heroic_launch = helpers::extract_heroic_launch_info(command, args);
    if (m_heroic_launch.is_heroic_launch) {
        // Ensure no pre-existing GUI/tray Heroic or Dark1HGL instance holds the
        // Electron SingletonLock; otherwise the new --no-gui process exits
        // immediately while the existing GUI instance stays open after the game.
        close_heroic_instances(m_heroic_launch, QStringLiteral("before launch"));
    }

    // Chiron ships as an AppImage. Child launchers (Dark1HGL AppImage, Proton,
    // native GOG start.sh) inherit LD_LIBRARY_PATH/APPDIR/etc. and then fail
    // silently or misbehave. Strip the AppImage/Qt overrides for every child.
    {
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        const QStringList drop {
            QStringLiteral("LD_LIBRARY_PATH"),
            QStringLiteral("LD_PRELOAD"),
            QStringLiteral("QT_PLUGIN_PATH"),
            QStringLiteral("QT_QPA_PLATFORM_PLUGIN_PATH"),
            QStringLiteral("APPDIR"),
            QStringLiteral("APPIMAGE"),
            QStringLiteral("ARGV0"),
            QStringLiteral("PYTHONHOME"),
            QStringLiteral("PYTHONPATH"),
            QStringLiteral("PERLLIB"),
        };
        for (const QString& key : drop)
            env.remove(key);
        // Help nested AppImages when FUSE is flaky inside another AppImage.
        if (command.endsWith(QLatin1String(".AppImage"), Qt::CaseInsensitive)
            || args.join(QChar(' ')).contains(QLatin1String(".AppImage"), Qt::CaseInsensitive)) {
            env.insert(QStringLiteral("APPIMAGE_EXTRACT_AND_RUN"), QStringLiteral("1"));
        }
        m_process->setProcessEnvironment(env);
    }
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

void ProcessLauncher::onTeardownComplete()
{
#ifndef Q_OS_ANDROID
    // the program may have finished while the delayed teardown was running,
    // in which case processFinished was already emitted
    if (!m_process)
        return;

    m_waiting_after_teardown = true;
    m_process->waitForFinished(-1);
    m_waiting_after_teardown = false;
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
    if (m_heroic_launch.is_heroic_launch)
        close_heroic_instances(m_heroic_launch, QStringLiteral("after game exit"));
#endif

    afterRun();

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
#endif
#ifndef Q_OS_ANDROID
    if (!m_process)
        return;
    m_process->deleteLater();
    m_process = nullptr;
#endif

    ScriptRunner::run(ScriptEvent::PROCESS_FINISHED);
    TerminalKbd::disable();
}
