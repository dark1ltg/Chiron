// Pegasus Frontend
// Copyright (C) 2017-2026  Mátyás Mustoha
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


#include "LinuxChildEnv.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <algorithm>


namespace {

bool is_inside_appdir(const QString& entry, const QString& clean_appdir)
{
    const QString clean_entry = QDir::cleanPath(entry);
    return clean_entry == clean_appdir
        || clean_entry.startsWith(clean_appdir + QChar('/'));
}

void strip_appdir_entries(
    QProcessEnvironment& env,
    const QString& key,
    const QString& clean_appdir,
    bool allow_whitespace_sep)
{
    if (!env.contains(key))
        return;

    if (clean_appdir.isEmpty()) {
        env.remove(key);
        return;
    }

    const QString raw = env.value(key);
    const QStringList entries = allow_whitespace_sep
        ? raw.split(QRegularExpression(QStringLiteral("[:\\s]+")), Qt::SkipEmptyParts)
        : raw.split(QChar(':'), Qt::SkipEmptyParts);

    QStringList kept;
    kept.reserve(entries.size());
    for (const QString& entry : entries) {
        if (!is_inside_appdir(entry, clean_appdir))
            kept.append(entry);
    }

    if (kept.isEmpty())
        env.remove(key);
    else
        env.insert(key, kept.join(QChar(':')));
}

bool looks_like_appimage(const QString& path_token)
{
    if (path_token.endsWith(QLatin1String(".AppImage"), Qt::CaseInsensitive))
        return true;
    if (path_token.contains(QLatin1Char('/'))) {
        const QString canonical = QFileInfo(path_token).canonicalFilePath();
        if (!canonical.isEmpty() && canonical.endsWith(QLatin1String(".AppImage"), Qt::CaseInsensitive))
            return true;
    }
    return false;
}

} // namespace


namespace platform {

QProcessEnvironment sanitized_linux_child_environment(
    const QProcessEnvironment& source,
    const QString& command,
    const QStringList& args)
{
    QProcessEnvironment env = source;
    const QString appdir = env.value(QStringLiteral("APPDIR"));
    const QString clean_appdir = appdir.isEmpty() ? QString() : QDir::cleanPath(appdir);
    const bool inside_appimage = env.contains(QStringLiteral("APPIMAGE")) || !clean_appdir.isEmpty();

    if (inside_appimage) {
        const QStringList drop_markers {
            QStringLiteral("APPDIR"),
            QStringLiteral("APPIMAGE"),
            QStringLiteral("ARGV0"),
            QStringLiteral("QT_QPA_PLATFORMTHEME"),
        };
        for (const QString& key : drop_markers)
            env.remove(key);

        // Only strip path entries when we know Chiron's mount point. If APPIMAGE is
        // set without APPDIR (broken/unusual wrapper), leave LD_*/PYTHON* alone so
        // user preloads such as MangoHud are not wiped for every child process.
        if (!clean_appdir.isEmpty()) {
            const QStringList colon_path_vars {
                QStringLiteral("PATH"),
                QStringLiteral("LD_LIBRARY_PATH"),
                QStringLiteral("QT_PLUGIN_PATH"),
                QStringLiteral("QT_QPA_PLATFORM_PLUGIN_PATH"),
                QStringLiteral("QML2_IMPORT_PATH"),
                QStringLiteral("XDG_DATA_DIRS"),
                QStringLiteral("PYTHONPATH"),
                QStringLiteral("PERLLIB"),
            };
            for (const QString& key : colon_path_vars)
                strip_appdir_entries(env, key, clean_appdir, false);

            strip_appdir_entries(env, QStringLiteral("LD_PRELOAD"), clean_appdir, true);

            // PYTHONHOME is a single prefix, not a colon-separated list.
            if (env.contains(QStringLiteral("PYTHONHOME"))
                && is_inside_appdir(env.value(QStringLiteral("PYTHONHOME")), clean_appdir)) {
                env.remove(QStringLiteral("PYTHONHOME"));
            }
        }
    }

    const bool child_is_appimage = (!command.isEmpty() && looks_like_appimage(command))
        || std::any_of(args.cbegin(), args.cend(), looks_like_appimage);
    // Setting APPIMAGE_EXTRACT_AND_RUN=1 when launching from inside an AppImage
    // is harmless for non-AppImage binaries and prevents FUSE failures even for
    // symlinked or renamed nested AppImages.
    if (inside_appimage || child_is_appimage)
        env.insert(QStringLiteral("APPIMAGE_EXTRACT_AND_RUN"), QStringLiteral("1"));

    return env;
}

QProcessEnvironment sanitized_linux_child_environment(
    const QString& command,
    const QStringList& args)
{
    return sanitized_linux_child_environment(QProcessEnvironment::systemEnvironment(), command, args);
}

} // namespace platform
