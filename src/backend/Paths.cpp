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


#include "Paths.h"

#include "AppSettings.h"

#ifdef Q_OS_ANDROID
#include "platform/AndroidHelpers.h"
#endif

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QString>

#include <functional>


namespace {
using QSP = QStandardPaths;

void remove_orgname(QString& str)
{
    const QRegularExpression replace_regex(QStringLiteral("(/chiron){2}$"));
    str.replace(replace_regex, QStringLiteral("/chiron"));
}

void create_dir_if_not_exists(const QString& dir_path)
{
    Q_ASSERT(!dir_path.isEmpty());
    QDir(dir_path).mkpath(QLatin1String(".")); // does nothing if already exists
}

QString get_appconfig_dir()
{
#ifdef Q_OS_ANDROID
    const QString dir_path = QSP::writableLocation(QSP::GenericDataLocation)
                           + QStringLiteral("/chiron");
#else
    QString dir_path = AppSettings::general.portable
        ? paths::app_dir_path() + QStringLiteral("/config")
        : QSP::writableLocation(QSP::AppConfigLocation);
    remove_orgname(dir_path);
#endif
    create_dir_if_not_exists(dir_path);
    return dir_path;
}

QString get_cache_dir()
{
#ifdef Q_OS_ANDROID
    QString dir_path = QSP::writableLocation(QSP::CacheLocation);
#else
    QString dir_path = AppSettings::general.portable
        ? paths::app_dir_path() + QStringLiteral("/cache")
        : QSP::writableLocation(QSP::CacheLocation);
#endif
    remove_orgname(dir_path);
    create_dir_if_not_exists(dir_path);
    return dir_path;
}

} // namespace


namespace paths {

QString homePath()
{
    static const QString home_path = [](){
        const auto env = QProcessEnvironment::systemEnvironment();

#ifdef Q_OS_WIN32
        // allow overriding the home directory on Windows:
        // QDir::homePath() checks the env vars last on this platform,
        // but we want it to be the first
        return env.value("CHIRON_HOME",
            env.value("PEGASUS_HOME", env.value("HOME", QDir::homePath())));
#else
        // on other platforms, QDir::homePath() returns $HOME first
        return env.value(QStringLiteral("CHIRON_HOME"),
            env.value(QStringLiteral("PEGASUS_HOME"), QDir::homePath()));
#endif
    }();
    return home_path;
}

QString app_dir_path()
{
#if defined(Q_OS_ANDROID)
    // On Android it is on a system partition
    return QString();

#elif defined(Q_OS_MACOS)
    // On Mac the executable is in an app bundle, under `Pegasus.app/Contents/MacOS/`
    return QCoreApplication::applicationDirPath() + QStringLiteral("/../../../");

#elif defined(Q_OS_LINUX)
    // When running from an AppImage, resolve portable paths beside the AppImage
    // file rather than inside the read-only SquashFS mount.
    const QString appimage = qEnvironmentVariable("APPIMAGE");
    if (!appimage.isEmpty())
        return QFileInfo(appimage).absolutePath();
    return QCoreApplication::applicationDirPath();

#else
    return QCoreApplication::applicationDirPath();
#endif
}

const QStringList& configDirs()
{
    static const QStringList config_dir_paths = [](){
        QStringList paths(QLatin1String(":"));
        paths << app_dir_path();

        const QString local_config_dir = app_dir_path() + QStringLiteral("/config");
        if (QFileInfo::exists(local_config_dir))
            paths << local_config_dir;

        // Packaged / build-tree theme data: walk up from the real binary dir
        // looking for share/chiron/themes. Covers AppImage (`usr/bin` → `usr/share/chiron`)
        // and uninstalled builds (`build/src/app` → `build/share/chiron`). Bounded
        // and requires a themes/ child so unrelated `share/chiron` dirs are ignored.
        {
            QDir dir(QCoreApplication::applicationDirPath());
            for (int i = 0; i < 6; ++i) {
                const QString candidate = dir.absoluteFilePath(QStringLiteral("share/chiron"));
                if (QFileInfo::exists(candidate)
                    && QFileInfo::exists(candidate + QStringLiteral("/themes"))) {
                    paths << candidate;
                    break;
                }
                if (!dir.cdUp())
                    break;
            }
        }

        const QString appdir = qEnvironmentVariable("APPDIR");
        if (!appdir.isEmpty()) {
            const QString appdir_share = appdir + QStringLiteral("/usr/share/chiron");
            if (QFileInfo::exists(appdir_share)
                && QFileInfo::exists(appdir_share + QStringLiteral("/themes"))) {
                paths << appdir_share;
            }
        }

        if (!AppSettings::general.portable) {
            paths << writableConfigDir();
            paths << QSP::standardLocations(QSP::AppConfigLocation);
            paths << QSP::standardLocations(QSP::AppDataLocation);

            // do not add the organization name to the search path
            const QRegularExpression regex(QStringLiteral("(/chiron){2}$"));
            paths.replaceInStrings(regex, QStringLiteral("/chiron"));
        }

#ifdef Q_OS_ANDROID
        const QStringList all_roots = android::storage_paths();
        for (const QString& storage_root : all_roots) {
            QString path = storage_root + QStringLiteral("/chiron");
            if (QFileInfo::exists(path))
                paths << std::move(path);
        }
#endif

        paths.removeDuplicates();
        return paths;
    }();

    return config_dir_paths;
}

QString writableConfigDir()
{
    static const QString config_dir = get_appconfig_dir();
    return config_dir;
}

QString writableCacheDir()
{
    static const QString cache_dir = get_cache_dir();
    return cache_dir;
}

} // namespace paths
