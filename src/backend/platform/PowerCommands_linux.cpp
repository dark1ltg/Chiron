// Pegasus Frontend
// Copyright (C) 2018  Mátyás Mustoha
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


#include "PowerCommands.h"

#include "Log.h"

#include <QProcess>
#include <QProcessEnvironment>


namespace {

QProcessEnvironment sanitized_system_environment()
{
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
    return env;
}

bool start_detached_system_command(const QString& program, const QStringList& args)
{
    QProcess process;
    process.setProcessEnvironment(sanitized_system_environment());
#if defined(PEGASUS_INSIDE_FLATPAK)
    QStringList full_args { QStringLiteral("--host"), program };
    full_args.append(args);
    process.setProgram(QStringLiteral("flatpak-spawn"));
    process.setArguments(full_args);
#else
    process.setProgram(program);
    process.setArguments(args);
#endif
    return process.startDetached();
}

bool dbus_call(const char* const service, const char* const path, const char* const message,
               const char* const message_arg = nullptr)
{
    const QLatin1String service_str(service);
#if defined(PEGASUS_INSIDE_FLATPAK)
    const QLatin1String program("flatpak-spawn");
    QStringList args {
        QLatin1String("--host"),
        QLatin1String("dbus-send"),
#else
    const QLatin1String program("dbus-send");
    QStringList args {
#endif
        QLatin1String("--system"),
        QLatin1String("--print-reply"),
        QLatin1String("--dest=") + service_str,
        QLatin1String(path),
        QLatin1String(message),
    };
    if (message_arg)
        args << QLatin1String(message_arg);

    QProcess process;
    process.setProcessEnvironment(sanitized_system_environment());
    process.start(program, args, QProcess::ReadOnly);

    const bool finished = process.waitForFinished(5000);
    if (!finished) {
        process.kill();
        process.waitForFinished(1000);
    }
    const bool success = finished
        && process.exitStatus() == QProcess::NormalExit
        && process.exitCode() == 0;
    if (!success) {
        Log::warning(LOGMSG("Requesting `%1` from D-Bus service failed.").arg(message));
    }

    return success;
}

// Reboot/shutdown via logind
constexpr auto LOGIND_SERVICE = "org.freedesktop.login1";
constexpr auto LOGIND_PATH = "/org/freedesktop/login1";
constexpr auto LOGIND_FALSE = "boolean:false";
bool shutdown_by_logind()
{
    constexpr auto MESSAGE = "org.freedesktop.login1.Manager.PowerOff";
    return dbus_call(LOGIND_SERVICE, LOGIND_PATH, MESSAGE, LOGIND_FALSE);
}
bool suspend_by_logind()
{
    constexpr auto MESSAGE = "org.freedesktop.login1.Manager.Suspend";
    return dbus_call(LOGIND_SERVICE, LOGIND_PATH, MESSAGE, LOGIND_FALSE);
}
bool reboot_by_logind()
{
    constexpr auto MESSAGE = "org.freedesktop.login1.Manager.Reboot";
    return dbus_call(LOGIND_SERVICE, LOGIND_PATH, MESSAGE, LOGIND_FALSE);
}

// Reboot/shutdown via ConsoleKit
constexpr auto CONSOLEKIT_SERVICE = "org.freedesktop.ConsoleKit";
constexpr auto CONSOLEKIT_PATH = "/org/freedesktop/ConsoleKit/Manager";
bool shutdown_by_consolekit()
{
    constexpr auto MESSAGE = "org.freedesktop.ConsoleKit.Manager.Stop";
    return dbus_call(CONSOLEKIT_SERVICE, CONSOLEKIT_PATH, MESSAGE);
}
bool suspend_by_consolekit()
{
    constexpr auto MESSAGE = "org.freedesktop.ConsoleKit.Manager.Suspend";
    return dbus_call(CONSOLEKIT_SERVICE, CONSOLEKIT_PATH, MESSAGE);
}
bool reboot_by_consolekit()
{
    constexpr auto MESSAGE = "org.freedesktop.ConsoleKit.Manager.Restart";
    return dbus_call(CONSOLEKIT_SERVICE, CONSOLEKIT_PATH, MESSAGE);
}

} // namespace


namespace platform {
namespace power {

void reboot()
{
    if (reboot_by_logind())
        return;
    if (reboot_by_consolekit())
        return;
    if (!start_detached_system_command(QStringLiteral("systemctl"), { QStringLiteral("reboot") }))
        start_detached_system_command(QStringLiteral("reboot"), {});
}

void shutdown()
{
    if (shutdown_by_logind())
        return;
    if (shutdown_by_consolekit())
        return;
    if (!start_detached_system_command(QStringLiteral("systemctl"), { QStringLiteral("poweroff") }))
        start_detached_system_command(QStringLiteral("poweroff"), {});
}

void suspend()
{
    if (suspend_by_logind())
        return;
    if (suspend_by_consolekit())
        return;
    if (!start_detached_system_command(QStringLiteral("systemctl"), { QStringLiteral("suspend") }))
        Log::warning(LOGMSG("Failed to suspend the system via D-Bus or `systemctl suspend`."));
}
} // namespace power
} // namespace platform
