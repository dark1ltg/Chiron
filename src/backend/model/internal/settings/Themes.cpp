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


#include "Themes.h"

#include "AppSettings.h"
#include "Log.h"
#include "Paths.h"
#include "parsers/MetaFile.h"
#include "utils/HashMap.h"
#include "utils/PathTools.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QStandardPaths>
#include <QStringBuilder>
#include <QUrl>


namespace {
QStringList theme_directories()
{
    QStringList theme_dirs = paths::configDirs();
    for (QString& path : theme_dirs)
        path += QLatin1String("/themes/");

    return theme_dirs;
}

QString theme_folder_name(QString root_dir)
{
    while (root_dir.endsWith(QLatin1Char('/')))
        root_dir.chop(1);
    if (root_dir.isEmpty())
        return {};

    const int slash = root_dir.lastIndexOf(QLatin1Char('/'));
    return slash >= 0 ? root_dir.mid(slash + 1) : root_dir;
}

bool is_qrc_theme_path(const QString& path)
{
    return path.startsWith(QLatin1String(":/"));
}

bool is_xdg_appdata_theme_path(const QString& path)
{
    // XDG user AppData (`~/.local/share/chiron/...`) must never be treated as the
    // install/AppImage share root — both contain the substring `/share/chiron/`.
    return path.contains(QLatin1String("/.local/share/chiron/"));
}

bool is_install_share_theme_path(const QString& path)
{
    if (path.startsWith(QLatin1String("share/chiron/themes/")))
        return true;
    // Distro / AppImage / APPDIR installs.
    if (path.contains(QLatin1String("/usr/share/chiron/themes/")))
        return true;
    // Build-tree mirror (`build/share/chiron/themes/...`) and similar prefixes,
    // but not XDG `~/.local/share/chiron/themes/...`.
    return path.contains(QLatin1String("/share/chiron/themes/"))
        && !is_xdg_appdata_theme_path(path);
}

bool is_bundled_theme_settings_key(const QString& path)
{
    return is_install_share_theme_path(path);
}

bool is_appimage_remount_theme_path(const QString& path)
{
    return path.contains(QLatin1String("/.mount_"))
        && path.contains(QLatin1String("/share/chiron/themes/"));
}

bool path_under_dir(const QString& path, const QString& dir)
{
    if (dir.isEmpty())
        return false;
    const QString clean_dir = QDir::cleanPath(dir);
    const QString clean_path = QDir::cleanPath(path);
    if (clean_path == clean_dir)
        return true;
    const QString prefix = clean_dir.endsWith(QLatin1Char('/'))
        ? clean_dir
        : clean_dir + QLatin1Char('/');
    return clean_path.startsWith(prefix);
}

int theme_location_priority(const QString& basedir)
{
    if (is_qrc_theme_path(basedir))
        return 10;

    const QString writable = QDir::cleanPath(paths::writableConfigDir());
    const QString clean = QDir::cleanPath(basedir);
    if (path_under_dir(clean, writable))
        return 100;

    // User AppData / AppConfig theme overrides beat install/AppImage bundles.
    if (is_xdg_appdata_theme_path(clean))
        return 60;
    using QSP = QStandardPaths;
    for (const QString& loc : QSP::standardLocations(QSP::AppDataLocation)
         + QSP::standardLocations(QSP::AppConfigLocation)) {
        if (path_under_dir(clean, loc))
            return 60;
    }

    if (is_install_share_theme_path(basedir) || is_install_share_theme_path(clean))
        return 40;

    return 70;
}

QString stable_theme_settings_key(const QString& root_dir)
{
    if (is_qrc_theme_path(root_dir))
        return root_dir;

    const QString folder = theme_folder_name(root_dir);
    if (folder.isEmpty())
        return root_dir;

    const QString clean_root = QDir::cleanPath(root_dir) + QLatin1Char('/');

    if (is_bundled_theme_settings_key(root_dir) || is_appimage_remount_theme_path(root_dir))
        return QStringLiteral("share/chiron/themes/%1/").arg(folder);

    const QString configdir_path = QDir::cleanPath(paths::writableConfigDir()) + QLatin1Char('/');
    if (clean_root.startsWith(configdir_path))
        return clean_root;

    // Portable / custom absolute locations keep their real path. Only volatile
    // AppImage mount paths are rewritten to the stable share key above.
    return clean_root;
}

// TODO: This could be optimized further, like the Pegasus provider code
HashMap<QString, QString> read_metafile(const QString& config_file_path)
{
    HashMap<QString, QString> result;

    metafile::read_file(
        config_file_path,
        [&](const metafile::Entry& entry){
            result.emplace(entry.key, metafile::merge_lines(entry.values));
        },
        [&](const metafile::Error& error){
            Log::warning(LOGMSG("`%1`, line %2: %3")
                .arg(config_file_path, QString::number(error.line), error.message));
        });
    return result;
}

std::vector<model::ThemeEntry> find_available_themes()
{
    constexpr auto filters = QDir::Dirs | QDir::Readable | QDir::NoDotAndDotDot;
    constexpr auto flags = QDirIterator::FollowSymlinks;

    const auto META_FILENAME(QStringLiteral("theme.cfg"));
    const auto QML_FILENAME(QStringLiteral("theme.qml"));

    const auto META_KEY_NAME(QStringLiteral("name"));
    const auto META_KEY_AUTHOR(QStringLiteral("author"));
    const auto META_KEY_VERSION(QStringLiteral("version"));
    const auto META_KEY_SUMMARY(QStringLiteral("summary"));
    const auto META_KEY_DESC(QStringLiteral("description"));

    const auto E_FILE_MISSING = LOGMSG("No `%1` file found in `%2`, theme skipped");
    const auto E_KEY_MISSING = LOGMSG("There is no `%1` entry in `%2`, theme skipped");


    const QStringList search_paths = theme_directories();

    std::vector<model::ThemeEntry> themes;
    themes.reserve(static_cast<size_t>(search_paths.count()));
    QSet<QString> seen_dirs;
    QHash<QString, int> basename_priority;
    QHash<QString, size_t> basename_index;

    for (auto& path : search_paths) {
        QDirIterator themedir(path, filters, flags);
        while (themedir.hasNext()) {
            const QString basedir = themedir.next() % '/';
            const QFileInfo basedir_finfo(basedir);
            const QString canonical = basedir_finfo.canonicalFilePath();
            const QString dedupe_key = canonical.isEmpty() ? QDir::cleanPath(basedir) : canonical;
            if (seen_dirs.contains(dedupe_key))
                continue;
            seen_dirs.insert(dedupe_key);

            const QString meta_path = basedir % META_FILENAME;
            QString qml_path = basedir % QML_FILENAME;

            if (!QFileInfo::exists(meta_path)) {
                Log::warning(E_FILE_MISSING.arg(META_FILENAME, basedir));
                continue;
            }
            if (!QFileInfo::exists(qml_path)) {
                Log::warning(E_FILE_MISSING.arg(QML_FILENAME, basedir));
                continue;
            }

            HashMap<QString, QString> metadata = read_metafile(meta_path);
            if (!metadata.count(META_KEY_NAME)) {
                Log::warning(E_KEY_MISSING.arg(META_KEY_NAME, meta_path));
                continue;
            }

            const QString folder = theme_folder_name(basedir);
            const int priority = theme_location_priority(basedir);
            if (basename_priority.contains(folder)) {
                if (priority <= basename_priority.value(folder)) {
                    Log::info(LOGMSG("Skipping duplicate theme folder `%1` at `%2`")
                        .arg(folder, basedir));
                    continue;
                }
                const size_t replace_idx = basename_index.value(folder);
                Log::info(LOGMSG("Replacing theme folder `%1` with higher-priority path `%2`")
                    .arg(folder, basedir));
                // add the qrc/file protocol prefix
                const bool is_builtin = basedir.startsWith(QLatin1Char(':'));
                qml_path = is_builtin
                    ? QLatin1String("qrc://") % qml_path.midRef(1)
                    : QUrl::fromLocalFile(qml_path).toString();
                themes[replace_idx] = model::ThemeEntry(
                    basedir,
                    qml_path,
                    metadata[META_KEY_NAME],
                    metadata[META_KEY_AUTHOR],
                    metadata[META_KEY_VERSION],
                    metadata[META_KEY_SUMMARY],
                    metadata[META_KEY_DESC]);
                basename_priority.insert(folder, priority);
                continue;
            }

            // add the qrc/file protocol prefix
            const bool is_builtin = basedir.startsWith(QLatin1Char(':'));
            qml_path = is_builtin
                ? QLatin1String("qrc://") % qml_path.midRef(1)
                : QUrl::fromLocalFile(qml_path).toString();

            themes.emplace_back(
                basedir,
                qml_path,
                metadata[META_KEY_NAME],
                metadata[META_KEY_AUTHOR],
                metadata[META_KEY_VERSION],
                metadata[META_KEY_SUMMARY],
                metadata[META_KEY_DESC]);

            basename_priority.insert(folder, priority);
            basename_index.insert(folder, themes.size() - 1);

            Log::info(LOGMSG("Found theme `%1` at `%2`")
                .arg(themes.back().name, themes.back().root_dir));
        }
    }

    std::sort(themes.begin(), themes.end(),
        [](const model::ThemeEntry& a, const model::ThemeEntry& b) {
            return QString::localeAwareCompare(a.name, b.name) < 0;
        }
    );

    return themes;
}
} // namespace


namespace model {
ThemeEntry::ThemeEntry(QString root_dir, QString root_qml, QString name,
                       QString author, QString version, QString summary, QString description)
    : root_dir(std::move(root_dir))
    , root_qml(std::move(root_qml))
    , name(std::move(name))
    , author(std::move(author))
    , version(std::move(version))
    , summary(std::move(summary))
    , description(std::move(description))
{}


Themes::Themes(QObject* parent)
    : QAbstractListModel(parent)
    , m_role_names({
        { Roles::Name, QByteArrayLiteral("name") },
        { Roles::Author, QByteArrayLiteral("author") },
        { Roles::Version, QByteArrayLiteral("version") },
        { Roles::Summary, QByteArrayLiteral("summary") },
        { Roles::Description, QByteArrayLiteral("description") },
    })
    , m_themes(find_available_themes())
    , m_current_idx(0)
{}

void Themes::postInit()
{
    select_preferred_theme();
    print_change();
    emit themeChanged(currentQmlDir());
}

void Themes::select_preferred_theme()
{
    // A. Try to use the saved config value
    if (select_theme(AppSettings::general.theme))
        return;

    // B. Fall back to the built-in theme
    if (select_theme(AppSettings::general.DEFAULT_THEME))
        return;

    Q_UNREACHABLE();
}

bool Themes::select_theme(const QString& root_dir)
{
    if (root_dir.isEmpty())
        return false;

    const QString requested_folder = theme_folder_name(root_dir);

    // Exact filesystem/qrc match (relative keys resolve under the writable config dir).
    if (!is_bundled_theme_settings_key(root_dir)) {
        const QFileInfo root_finfo = is_qrc_theme_path(root_dir)
            ? QFileInfo(root_dir)
            : QFileInfo(paths::writableConfigDir(), root_dir);

        for (size_t idx = 0; idx < m_themes.size(); idx++) {
            if (QFileInfo(m_themes.at(idx).root_dir) == root_finfo) {
                m_current_idx = idx;
                return true;
            }
        }
    }

    // Stable bundled key or old AppImage absolute mount path: match by folder name.
    if (!requested_folder.isEmpty()) {
        for (size_t idx = 0; idx < m_themes.size(); idx++) {
            if (theme_folder_name(m_themes.at(idx).root_dir) == requested_folder) {
                m_current_idx = idx;
                return true;
            }
        }
    }

    Log::warning(LOGMSG("Requested theme `%1` not found, falling back to default").arg(root_dir));
    return false;
}

void Themes::print_change() const
{
    const auto& current = m_themes.at(m_current_idx);

    Log::info(LOGMSG("Theme set to `%1` (`%2`)")
        .arg(current.name, current.root_dir));
}

int Themes::rowCount(const QModelIndex& parent) const
{
    if (parent.isValid())
        return 0;

    return static_cast<int>(m_themes.size());
}

QVariant Themes::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || rowCount() <= index.row())
        return {};

    const auto& theme = m_themes.at(static_cast<size_t>(index.row()));
    switch (role) {
        case Roles::Name:
            return theme.name;
        case Roles::Author:
            return theme.author;
        case Roles::Version:
            return theme.version;
        case Roles::Summary:
            return theme.summary;
        case Roles::Description:
            return theme.description;
        default:
            return {};
    }
}

void Themes::setCurrentIndex(int idx_int)
{
    if (idx_int < 0 || m_themes.size() <= static_cast<size_t>(idx_int)) {
        Log::warning(LOGMSG("Invalid theme index #%1").arg(idx_int));
        return;
    }

    const auto idx = static_cast<size_t>(idx_int);

    // verify
    if (idx == m_current_idx)
        return;

    // set
    m_current_idx = idx;
    print_change();
    emit themeChanged(currentQmlDir());

    // remember a remount-stable settings key (not a transient AppImage mount path)
    AppSettings::general.theme = stable_theme_settings_key(currentQmlDir());
    AppSettings::save_config();
}
} // namespace model
