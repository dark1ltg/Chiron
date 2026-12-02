// Pegasus Frontend
// Copyright (C) 2017-2018  Mátyás Mustoha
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


#include "ScriptRunner.h"

#include "Log.h"
#include "Paths.h"
#include "utils/HashMap.h"

#include <QDirIterator>
#include <QFileInfo>
#include <QProcess>
#include <QSet>
#include <QString>
#include <QStringBuilder>
#include <vector>

#ifdef Q_OS_ANDROID
#include "platform/AndroidHelpers.h"
#endif


namespace {
std::vector<QString> find_scripts_in(const QString& dirname)
{
    #ifdef Q_OS_ANDROID
    constexpr auto filters = QDir::Files | QDir::Readable | QDir::NoDotAndDotDot;
    #else
    constexpr auto filters = QDir::Files | QDir::Readable | QDir::Executable | QDir::NoDotAndDotDot;
    #endif

    constexpr auto flags = QDirIterator::Subdirectories;

    Q_ASSERT(!dirname.isEmpty());

    std::vector<QString> all_scripts;
    QSet<QString> seen_scripts;

    for (const QString& configdir : paths::configDirs()) {
        const QString scriptdir = configdir % QStringLiteral("/scripts/") % dirname;
        if (!QFileInfo::exists(scriptdir))
            continue;

        std::vector<QString> local_scripts;
        QDirIterator scripdir_it(scriptdir, filters, flags);
        while (scripdir_it.hasNext()) {
            const QString path = scripdir_it.next();
            const QString canonical = QFileInfo(path).canonicalFilePath();
            const QString key = canonical.isEmpty() ? path : canonical;
            if (seen_scripts.contains(key))
                continue;
            seen_scripts.insert(key);
            local_scripts.emplace_back(path);
        }

        std::sort(local_scripts.begin(), local_scripts.end());
        all_scripts.insert(all_scripts.end(),
                           std::make_move_iterator(local_scripts.begin()),
                           std::make_move_iterator(local_scripts.end()));
    }

    return all_scripts;
}

void execute_all(const std::vector<QString>& paths, const QStringList& args)
{
    Q_ASSERT(!paths.empty());

    const int num_field_width = QString::number(paths.size()).length();

    for (size_t i = 0; i < paths.size(); i++) {
        Log::info(LOGMSG("[%1/%2] Running `%3`")
            .arg(i + 1, num_field_width)
            .arg(paths.size())
            .arg(paths[i]));
        #ifdef Q_OS_ANDROID
        QStringList cmd { QStringLiteral("/system/bin/sh"), paths[i] };
        cmd.append(args);
        android::run_script(cmd);
        #else
        QProcess proc;
        proc.setProcessChannelMode(QProcess::ForwardedChannels);
        #ifdef Q_OS_LINUX
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        const bool inside_appimage = env.contains(QStringLiteral("APPIMAGE"))
            || env.contains(QStringLiteral("APPDIR"));
        const QStringList drop {
            QStringLiteral("QT_PLUGIN_PATH"),
            QStringLiteral("QT_QPA_PLATFORM_PLUGIN_PATH"),
            QStringLiteral("QML2_IMPORT_PATH"),
            QStringLiteral("QT_QPA_PLATFORMTHEME"),
            QStringLiteral("APPDIR"),
            QStringLiteral("APPIMAGE"),
            QStringLiteral("ARGV0"),
            QStringLiteral("PYTHONHOME"),
            QStringLiteral("PYTHONPATH"),
            QStringLiteral("PERLLIB"),
        };
        for (const QString& key : drop)
            env.remove(key);
        if (inside_appimage) {
            env.remove(QStringLiteral("LD_LIBRARY_PATH"));
            env.remove(QStringLiteral("LD_PRELOAD"));
        }
        proc.setProcessEnvironment(env);
        #endif
        proc.start(paths[i], args);
        if (!proc.waitForStarted(5000)) {
            Log::warning(LOGMSG("Failed to start script `%1`: %2").arg(paths[i], proc.errorString()));
            continue;
        }
        if (!proc.waitForFinished(30000)) {
            Log::warning(LOGMSG("Script `%1` timed out after 30s; terminating").arg(paths[i]));
            proc.terminate();
            if (!proc.waitForFinished(2000)) {
                proc.kill();
                proc.waitForFinished(1000);
            }
        }
        else if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
            Log::warning(LOGMSG("Script `%1` exited with code %2").arg(paths[i]).arg(proc.exitCode()));
        }
        #endif
    }
}
} // namespace


void ScriptRunner::run(ScriptEvent event)
{
    run(event, {});
}

void ScriptRunner::run(ScriptEvent event, const QStringList& args)
{
    static const HashMap<ScriptEvent, QString, EnumHash> SCRIPT_DIRS {
        { ScriptEvent::QUIT, QStringLiteral("quit") },
        { ScriptEvent::REBOOT, QStringLiteral("reboot") },
        { ScriptEvent::SHUTDOWN, QStringLiteral("shutdown") },
        { ScriptEvent::CONFIG_CHANGED, QStringLiteral("config-changed") },
        { ScriptEvent::SETTINGS_CHANGED, QStringLiteral("settings-changed") },
        { ScriptEvent::CONTROLS_CHANGED, QStringLiteral("controls-changed") },
        { ScriptEvent::PROCESS_STARTED, QStringLiteral("game-start") },
        { ScriptEvent::PROCESS_FINISHED, QStringLiteral("game-end") },
    };
    Q_ASSERT(SCRIPT_DIRS.count(event));


    const QString& dirname = SCRIPT_DIRS.at(event);
    const std::vector<QString> scripts = find_scripts_in(dirname);

    if (scripts.empty())
        return;

    Log::info(LOGMSG("Running `%1` scripts...").arg(dirname));
    execute_all(scripts, args);
}
