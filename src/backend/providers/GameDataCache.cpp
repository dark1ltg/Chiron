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


#include "GameDataCache.h"

#include "AppSettings.h"
#include "Log.h"
#include "Paths.h"
#include "Provider.h"
#include "ProviderUtils.h"
#include "SearchContext.h"
#include "model/ObjectListModel.h"
#include "model/gaming/Assets.h"
#include "model/gaming/Collection.h"
#include "model/gaming/Game.h"
#include "model/gaming/GameFile.h"
#include "types/AssetType.h"
#include "utils/CommandTokenizer.h"
#include "utils/HashMap.h"
#include "utils/PathTools.h"

#include <QCryptographicHash>
#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>
#include <QStringList>
#include <QTextStream>
#include <unordered_set>

namespace {
constexpr int CACHE_SCHEMA_VERSION = 18;

QJsonArray string_list_to_json(const QStringList& values)
{
    QJsonArray out;
    for (const QString& value : values)
        out.append(value);
    return out;
}

void add_non_empty_array(QJsonObject& obj, const QString& key, const QJsonArray& values)
{
    if (!values.isEmpty())
        obj[key] = values;
}

QStringList json_to_string_list(const QJsonValue& value)
{
    QStringList out;
    const QJsonArray array = value.toArray();
    out.reserve(array.size());
    for (const QJsonValue& item : array)
        out.append(item.toString());
    return out;
}

QJsonObject assets_to_json(const model::Assets& assets)
{
    QJsonObject obj;
    add_non_empty_array(obj, QStringLiteral("box_front"), string_list_to_json(assets.boxFrontList()));
    add_non_empty_array(obj, QStringLiteral("box_back"), string_list_to_json(assets.boxBackList()));
    add_non_empty_array(obj, QStringLiteral("box_spine"), string_list_to_json(assets.boxSpineList()));
    add_non_empty_array(obj, QStringLiteral("box_full"), string_list_to_json(assets.boxFullList()));
    add_non_empty_array(obj, QStringLiteral("cartridge"), string_list_to_json(assets.cartridgeList()));
    add_non_empty_array(obj, QStringLiteral("logo"), string_list_to_json(assets.logoList()));
    add_non_empty_array(obj, QStringLiteral("poster"), string_list_to_json(assets.posterList()));
    add_non_empty_array(obj, QStringLiteral("marquee"), string_list_to_json(assets.marqueeList()));
    add_non_empty_array(obj, QStringLiteral("bezel"), string_list_to_json(assets.bezelList()));
    add_non_empty_array(obj, QStringLiteral("panel"), string_list_to_json(assets.panelList()));
    add_non_empty_array(obj, QStringLiteral("cabinet_left"), string_list_to_json(assets.cabinetLeftList()));
    add_non_empty_array(obj, QStringLiteral("cabinet_right"), string_list_to_json(assets.cabinetRightList()));
    add_non_empty_array(obj, QStringLiteral("tile"), string_list_to_json(assets.tileList()));
    add_non_empty_array(obj, QStringLiteral("banner"), string_list_to_json(assets.bannerList()));
    add_non_empty_array(obj, QStringLiteral("steam"), string_list_to_json(assets.steamList()));
    add_non_empty_array(obj, QStringLiteral("background"), string_list_to_json(assets.backgroundList()));
    add_non_empty_array(obj, QStringLiteral("music"), string_list_to_json(assets.musicList()));
    add_non_empty_array(obj, QStringLiteral("screenshot"), string_list_to_json(assets.screenshotList()));
    add_non_empty_array(obj, QStringLiteral("titlescreen"), string_list_to_json(assets.titlescreenList()));
    add_non_empty_array(obj, QStringLiteral("video"), string_list_to_json(assets.videoList()));
    return obj;
}

void add_asset_uris(model::Assets& assets, const QJsonObject& obj, const QString& key, const AssetType type)
{
    const QStringList values = json_to_string_list(obj.value(key));
    for (const QString& value : values) {
        if (!value.isEmpty())
            assets.add_uri(type, value);
    }
}

void assets_from_json(model::Assets& assets, const QJsonValue& value)
{
    const QJsonObject obj = value.toObject();
    add_asset_uris(assets, obj, QStringLiteral("box_front"), AssetType::BOX_FRONT);
    add_asset_uris(assets, obj, QStringLiteral("box_back"), AssetType::BOX_BACK);
    add_asset_uris(assets, obj, QStringLiteral("box_spine"), AssetType::BOX_SPINE);
    add_asset_uris(assets, obj, QStringLiteral("box_full"), AssetType::BOX_FULL);
    add_asset_uris(assets, obj, QStringLiteral("cartridge"), AssetType::CARTRIDGE);
    add_asset_uris(assets, obj, QStringLiteral("logo"), AssetType::LOGO);
    add_asset_uris(assets, obj, QStringLiteral("poster"), AssetType::POSTER);
    add_asset_uris(assets, obj, QStringLiteral("marquee"), AssetType::ARCADE_MARQUEE);
    add_asset_uris(assets, obj, QStringLiteral("bezel"), AssetType::ARCADE_BEZEL);
    add_asset_uris(assets, obj, QStringLiteral("panel"), AssetType::ARCADE_PANEL);
    add_asset_uris(assets, obj, QStringLiteral("cabinet_left"), AssetType::ARCADE_CABINET_L);
    add_asset_uris(assets, obj, QStringLiteral("cabinet_right"), AssetType::ARCADE_CABINET_R);
    add_asset_uris(assets, obj, QStringLiteral("tile"), AssetType::UI_TILE);
    add_asset_uris(assets, obj, QStringLiteral("banner"), AssetType::UI_BANNER);
    add_asset_uris(assets, obj, QStringLiteral("steam"), AssetType::UI_STEAMGRID);
    add_asset_uris(assets, obj, QStringLiteral("background"), AssetType::BACKGROUND);
    add_asset_uris(assets, obj, QStringLiteral("music"), AssetType::MUSIC);
    add_asset_uris(assets, obj, QStringLiteral("screenshot"), AssetType::SCREENSHOT);
    add_asset_uris(assets, obj, QStringLiteral("titlescreen"), AssetType::TITLESCREEN);
    add_asset_uris(assets, obj, QStringLiteral("video"), AssetType::VIDEO);
}

void add_file_fingerprint(QJsonArray& out, const QString& path)
{
    const QFileInfo fi(path);
    if (!fi.exists() || !fi.isFile())
        return;

    QJsonObject item;
    item[QStringLiteral("path")] = fi.absoluteFilePath();
    item[QStringLiteral("size")] = QString::number(fi.size());
    item[QStringLiteral("mtime")] = QString::number(fi.lastModified().toMSecsSinceEpoch());
    out.append(item);
}

void add_expected_file_fingerprint(QJsonArray& out, const QString& path)
{
    const QFileInfo fi(path);
    if (fi.exists() && fi.isFile()) {
        add_file_fingerprint(out, path);
        return;
    }

    // Record the missing path so creating the file later invalidates the cache.
    QJsonObject item;
    item[QStringLiteral("path")] = fi.absoluteFilePath();
    item[QStringLiteral("exists")] = false;
    out.append(item);
}

void add_dir_fingerprint(QJsonArray& out, const QString& path)
{
    const QFileInfo fi(path);
    QJsonObject item;
    item[QStringLiteral("path")] = fi.absoluteFilePath();
    item[QStringLiteral("dir")] = true;
    item[QStringLiteral("exists")] = fi.exists() && fi.isDir();
    if (fi.exists() && fi.isDir())
        item[QStringLiteral("mtime")] = QString::number(fi.lastModified().toMSecsSinceEpoch());
    out.append(item);
}

QString launcher_local_art_path(QString art_path, const QString& location)
{
    art_path = art_path.trimmed();
    if (art_path.isEmpty()
        || art_path.startsWith(QLatin1String("http://"), Qt::CaseInsensitive)
        || art_path.startsWith(QLatin1String("https://"), Qt::CaseInsensitive)
        || art_path.startsWith(QLatin1String("//"))) {
        return {};
    }
    QString local = art_path.startsWith(QLatin1String("file:"), Qt::CaseInsensitive)
        ? QUrl(art_path).toLocalFile()
        : art_path;
    if (local.isEmpty() && art_path.startsWith(QLatin1String("file:"), Qt::CaseInsensitive)) {
        local = art_path.mid(5);
        while (local.startsWith(QLatin1String("//")))
            local.remove(0, 1);
        local = QUrl::fromPercentEncoding(local.toUtf8());
    }
    local.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (!local.isEmpty() && !QFileInfo(local).isAbsolute()) {
        if (!location.isEmpty())
            local = QDir(location).absoluteFilePath(local);
        else
            return {};
    }
    return QFileInfo(local).isAbsolute() ? QFileInfo(local).absoluteFilePath() : QString();
}

void add_launcher_cached_image_fingerprint(QJsonArray& out, const QString& url, const QStringList& cache_dirs)
{
    const QString trimmed = url.trimmed();
    if (!trimmed.startsWith(QLatin1String("http://"), Qt::CaseInsensitive)
        && !trimmed.startsWith(QLatin1String("https://"), Qt::CaseInsensitive)) {
        return;
    }
    const QString digest = QString::fromLatin1(
        QCryptographicHash::hash(trimmed.toUtf8(), QCryptographicHash::Sha256).toHex());
    for (const QString& dir : cache_dirs)
        add_expected_file_fingerprint(out, dir + QChar('/') + digest);
}

void add_metadata_fingerprints(QJsonArray& out, const QString& dir_path)
{
    const QDir dir(dir_path);
    if (!dir.exists())
        return;

    const QStringList names = {
        QStringLiteral("metadata.pegasus.txt"),
        QStringLiteral("metadata.txt"),
    };
    for (const QString& name : names)
        add_file_fingerprint(out, dir.absoluteFilePath(name));

    const QStringList filters = {
        QStringLiteral("*.metadata.pegasus.txt"),
        QStringLiteral("*.metadata.txt"),
    };
    QStringList matched_files;
    QDirIterator it(dir.absolutePath(), filters, QDir::Files);
    while (it.hasNext())
        matched_files.append(it.next());
    matched_files.sort();
    for (const QString& path : qAsConst(matched_files))
        add_file_fingerprint(out, path);
}

#ifdef Q_OS_LINUX
void collect_heroic_appimage_paths(const QString& dir_path, const int max_depth, QStringList& out)
{
    QDir dir(dir_path);
    if (!dir.exists())
        return;

    const QFileInfoList entries = dir.entryInfoList(
        QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable);
    for (const QFileInfo& fi : entries) {
        if (fi.isFile()) {
            const QString lower = fi.fileName().toLower();
            if (!lower.endsWith(QLatin1String(".appimage")))
                continue;
            if (!lower.contains(QLatin1String("heroic"))
                && !lower.contains(QLatin1String("dark1hgl"))
                && !lower.contains(QLatin1String("dark1-hgl"))) {
                continue;
            }
            if (fi.isExecutable())
                out.append(fi.absoluteFilePath());
        } else if (max_depth > 0 && fi.isDir() && !fi.isSymLink()) {
            if (!fi.fileName().startsWith(QLatin1Char('.')))
                collect_heroic_appimage_paths(fi.absoluteFilePath(), max_depth - 1, out);
        }
    }
}

void collect_goggame_info_files(const QString& root_dir, QStringList& out)
{
    QDir root(root_dir);
    if (!root.exists())
        return;

    const QStringList name_filters { QStringLiteral("goggame-*.info") };
    const QFileInfoList root_infos = root.entryInfoList(name_filters, QDir::Files | QDir::Readable);
    for (const QFileInfo& fi : root_infos)
        out.append(fi.absoluteFilePath());

    const QFileInfoList subdirs = root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable);
    for (const QFileInfo& subdir_fi : subdirs) {
        if (subdir_fi.isSymLink())
            continue;
        const QString dname = subdir_fi.fileName();
        if (dname == QLatin1String("dosdevices")
            || dname == QLatin1String("drive_c")
            || dname == QLatin1String("pfx")
            || dname.startsWith(QLatin1Char('.'))) {
            continue;
        }
        const QDir subdir(subdir_fi.absoluteFilePath());
        const QFileInfoList sub_infos = subdir.entryInfoList(name_filters, QDir::Files | QDir::Readable);
        for (const QFileInfo& fi : sub_infos)
            out.append(fi.absoluteFilePath());
    }
}

bool json_truthy_cache(const QJsonValue& value)
{
    if (value.isBool())
        return value.toBool(false);
    if (value.isDouble())
        return value.toInt(0) != 0;
    if (value.isString()) {
        const QString s = value.toString().trimmed().toLower();
        return s == QLatin1String("true") || s == QLatin1String("1") || s == QLatin1String("yes");
    }
    return false;
}

void collect_heroic_installed_state(
    const QString& installed_json_path,
    QStringList& out_install_dirs,
    QStringList& out_tracked_files)
{
    QFile file(installed_json_path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return;

    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    QJsonArray installed;
    if (doc.isObject())
        installed = doc.object().value(QStringLiteral("installed")).toArray();
    else if (doc.isArray())
        installed = doc.array();
    else
        return;

    for (const QJsonValue& val : installed) {
        const QJsonObject item = val.toObject();
        if (json_truthy_cache(item.value(QStringLiteral("is_dlc"))))
            continue;

        const QString install_path = item.value(QStringLiteral("install_path")).toString().trimmed();
        if (install_path.isEmpty())
            continue;

        const QString cleaned_dir = QDir::cleanPath(install_path);
        out_install_dirs.append(cleaned_dir);

        const QFileInfo dir_fi(cleaned_dir);
        if (!dir_fi.exists() || !dir_fi.isDir())
            continue;

        collect_goggame_info_files(cleaned_dir, out_tracked_files);

        const QString executable = item.value(QStringLiteral("executable")).toString().trimmed();
        if (!executable.isEmpty()) {
            const QFileInfo exe_fi(executable);
            const QString exe_path = exe_fi.isAbsolute()
                ? exe_fi.absoluteFilePath()
                : QDir(cleaned_dir).absoluteFilePath(executable);
            out_tracked_files.append(exe_path);
        }
    }
}

void add_heroic_fingerprints(QJsonArray& out, const providers::Provider* const gog_provider)
{
    QJsonObject flatpak_obj;
    flatpak_obj[QStringLiteral("flatpak_heroic_installed")] =
        providers::is_flatpak_app_installed(QStringLiteral("com.heroicgameslauncher.hgl"));
    flatpak_obj[QStringLiteral("flatpak_cli_available")] =
        providers::is_flatpak_cli_available();
    flatpak_obj[QStringLiteral("flatpak_cli")] = providers::flatpak_cli_path();
    out.append(flatpak_obj);

    QStringList config_candidates;
    const QStringList config_roots = QStandardPaths::standardLocations(QStandardPaths::GenericConfigLocation);
    for (const QString& root : config_roots) {
        config_candidates << (root + QStringLiteral("/Dark1HGL"));
        config_candidates << (root + QStringLiteral("/dark1hgl"));
        config_candidates << (root + QStringLiteral("/Dark1-HGL"));
        config_candidates << (root + QStringLiteral("/dark1-hgl"));
        config_candidates << (root + QStringLiteral("/Heroic"));
        config_candidates << (root + QStringLiteral("/heroic"));
    }
    {
        const QByteArray home_env = qgetenv("HOME");
        const QString real_home = !home_env.isEmpty()
            ? QString::fromLocal8Bit(home_env)
            : QDir::homePath();
        config_candidates << (real_home + QStringLiteral("/.var/app/com.heroicgameslauncher.hgl/config/heroic"));
    }

    QSet<QString> seen_roots;
    QStringList install_dirs;
    QStringList tracked_install_files;
    for (const QString& raw : config_candidates) {
        const QString cleaned = QDir::cleanPath(raw);
        const QFileInfo fi(cleaned);
        const QString key = fi.exists() ? fi.canonicalFilePath() : cleaned;
        if (seen_roots.contains(key))
            continue;
        seen_roots.insert(key);
        const QString installed_path = cleaned + QStringLiteral("/gog_store/installed.json");
        add_file_fingerprint(out, installed_path);
        add_file_fingerprint(out, cleaned + QStringLiteral("/gog_store/config.json"));
        add_file_fingerprint(out, cleaned + QStringLiteral("/store/game-overrides.json"));
        add_file_fingerprint(out, cleaned + QStringLiteral("/store_cache/gog_library.json"));
        collect_heroic_installed_state(installed_path, install_dirs, tracked_install_files);

        QStringList image_cache_dirs {
            cleaned + QStringLiteral("/images-cache"),
            QFileInfo(cleaned).absolutePath() + QStringLiteral("/heroic/images-cache"),
        };
        image_cache_dirs.removeDuplicates();
        for (const QString& cache_dir : image_cache_dirs)
            add_dir_fingerprint(out, cache_dir);

        QFile overrides_file(cleaned + QStringLiteral("/store/game-overrides.json"));
        if (overrides_file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const QJsonDocument overrides_doc = QJsonDocument::fromJson(overrides_file.readAll());
            QJsonObject overrides = overrides_doc.object().value(QStringLiteral("overrides")).toObject();
            if (overrides.isEmpty())
                overrides = overrides_doc.object();
            for (auto it = overrides.begin(); it != overrides.end(); ++it) {
                const QJsonObject item = it.value().toObject();
                const QStringList art_paths {
                    item.value(QStringLiteral("art_cover")).toString().trimmed(),
                    item.value(QStringLiteral("art_square")).toString().trimmed(),
                };
                for (const QString& art_path : art_paths) {
                    const QString local = launcher_local_art_path(art_path, QString());
                    if (!local.isEmpty())
                        add_expected_file_fingerprint(out, local);
                    add_launcher_cached_image_fingerprint(out, art_path, image_cache_dirs);
                }
            }
        }

        QFile gog_library_file(cleaned + QStringLiteral("/store_cache/gog_library.json"));
        if (gog_library_file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const QJsonDocument library_doc = QJsonDocument::fromJson(gog_library_file.readAll());
            QJsonArray library_games;
            if (library_doc.isObject())
                library_games = library_doc.object().value(QStringLiteral("games")).toArray();
            else if (library_doc.isArray())
                library_games = library_doc.array();
            for (const QJsonValue& val : library_games) {
                const QJsonObject item = val.toObject();
                const QStringList art_paths {
                    item.value(QStringLiteral("art_cover")).toString().trimmed(),
                    item.value(QStringLiteral("art_square")).toString().trimmed(),
                    item.value(QStringLiteral("art_logo")).toString().trimmed(),
                    item.value(QStringLiteral("art_icon")).toString().trimmed(),
                    item.value(QStringLiteral("art_background")).toString().trimmed(),
                };
                for (const QString& art_path : art_paths)
                    add_launcher_cached_image_fingerprint(out, art_path, image_cache_dirs);
            }
        }

        const QString sideload_path = cleaned + QStringLiteral("/sideload_apps/library.json");
        add_file_fingerprint(out, sideload_path);
        QFile sideload_file(sideload_path);
        if (sideload_file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const QJsonDocument sideload_doc = QJsonDocument::fromJson(sideload_file.readAll());
            QJsonArray sideload_games;
            if (sideload_doc.isObject())
                sideload_games = sideload_doc.object().value(QStringLiteral("games")).toArray();
            else if (sideload_doc.isArray())
                sideload_games = sideload_doc.array();
            for (const QJsonValue& val : sideload_games) {
                const QJsonObject item = val.toObject();
                const QJsonObject install = item.value(QStringLiteral("install")).toObject();
                QString folder = item.value(QStringLiteral("folder_name")).toString().trimmed();
                if (folder.isEmpty())
                    folder = install.value(QStringLiteral("install_path")).toString().trimmed();
                folder.replace(QLatin1Char('\\'), QLatin1Char('/'));

                QString executable = install.value(QStringLiteral("executable")).toString().trimmed();
                executable.replace(QLatin1Char('\\'), QLatin1Char('/'));

                const QString app_name = item.value(QStringLiteral("app_name")).toString().trimmed();
                if (!app_name.isEmpty())
                    add_expected_file_fingerprint(out, cleaned + QStringLiteral("/GamesConfig/") + app_name + QStringLiteral(".json"));

                if (!executable.isEmpty()
                    && !QFileInfo(executable).isAbsolute()
                    && !folder.isEmpty()
                    && QFileInfo(folder).isAbsolute()) {
                    executable = QDir(folder).absoluteFilePath(executable);
                }

                QString location;
                if (!executable.isEmpty() && QFileInfo(executable).isAbsolute()) {
                    const QFileInfo exe_info(executable);
                    if ((!folder.isEmpty() && QDir::cleanPath(executable) == QDir::cleanPath(folder))
                        || exe_info.isDir()) {
                        location = exe_info.absoluteFilePath();
                    } else {
                        location = exe_info.absolutePath();
                    }
                } else if (!folder.isEmpty() && QFileInfo(folder).isAbsolute()) {
                    location = folder;
                }
                if (!location.isEmpty())
                    install_dirs.append(QDir::cleanPath(location));

                if (!executable.isEmpty() && QFileInfo(executable).isAbsolute())
                    tracked_install_files.append(QFileInfo(executable).absoluteFilePath());

                const QStringList art_paths {
                    item.value(QStringLiteral("art_cover")).toString().trimmed(),
                    item.value(QStringLiteral("art_square")).toString().trimmed(),
                };
                for (const QString& art_path : art_paths) {
                    const QString local = launcher_local_art_path(art_path, location);
                    if (!local.isEmpty())
                        add_expected_file_fingerprint(out, local);
                    add_launcher_cached_image_fingerprint(out, art_path, image_cache_dirs);
                }
            }
        }
    }

    install_dirs.removeDuplicates();
    install_dirs.sort();
    for (const QString& dir_path : qAsConst(install_dirs)) {
        QJsonObject dir_obj;
        dir_obj[QStringLiteral("install_path")] = dir_path;
        dir_obj[QStringLiteral("exists")] = QFileInfo(dir_path).isDir();
        out.append(dir_obj);
    }

    tracked_install_files.removeDuplicates();
    tracked_install_files.sort();
    for (const QString& path : qAsConst(tracked_install_files))
        add_file_fingerprint(out, path);

    // Track Dark1HGL/Heroic AppImages, PATH binaries, configured helpers, and desktop entries
    // so installing, upgrading, or removing a launcher automatically invalidates the cache.
    const QString home = paths::homePath();
    QStringList appimage_roots {
        home + QStringLiteral("/Applications"),
        home + QStringLiteral("/AppImages"),
        home + QStringLiteral("/appimages"),
        home + QStringLiteral("/Games"),
        home + QStringLiteral("/Downloads"),
        home + QStringLiteral("/Desktop"),
        home + QStringLiteral("/.local/bin"),
        home + QStringLiteral("/bin"),
        QStringLiteral("/opt"),
    };
    const QString downloads = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (!downloads.isEmpty())
        appimage_roots << downloads;
    const QString desktop = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    if (!desktop.isEmpty())
        appimage_roots << desktop;
    appimage_roots.removeDuplicates();

    QStringList helper_paths;
    for (const QString& root : appimage_roots)
        collect_heroic_appimage_paths(root, 2, helper_paths);
    collect_heroic_appimage_paths(home, 0, helper_paths);

    for (const QString& bin_name : {
        QStringLiteral("dark1hgl"),
        QStringLiteral("Dark1HGL"),
        QStringLiteral("heroic"),
        QStringLiteral("Heroic"),
    }) {
        const QString found = QStandardPaths::findExecutable(bin_name);
        if (!found.isEmpty())
            helper_paths.append(found);
    }

    if (gog_provider) {
        const auto it = gog_provider->options().find(QLatin1String("launch_helper"));
        if (it != gog_provider->options().cend()) {
            for (const QString& raw_helper : it->second) {
                const QString expanded = providers::expand_home_path(raw_helper);
                if (expanded.isEmpty())
                    continue;
                if (expanded.contains(QLatin1Char('/'))) {
                    helper_paths.append(expanded);
                } else {
                    const QString found = QStandardPaths::findExecutable(expanded);
                    if (!found.isEmpty())
                        helper_paths.append(found);
                }
            }
        }
    }

    const QStringList desktop_dirs = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    for (const QString& dir_path : desktop_dirs) {
        QDirIterator it(dir_path, QStringList { QStringLiteral("*.desktop") }, QDir::Files);
        while (it.hasNext()) {
            const QString path = it.next();
            const QString lower = it.fileName().toLower();
            if (lower.contains(QLatin1String("heroic")) || lower.contains(QLatin1String("dark1")))
                helper_paths.append(path);
        }
    }

    helper_paths.removeDuplicates();
    helper_paths.sort();
    for (const QString& path : helper_paths)
        add_file_fingerprint(out, path);
}

void collect_steam_vdf_dirs(const QString& vdf_path, QStringList& out_steamapps)
{
    QFile vdf(vdf_path);
    if (!vdf.open(QIODevice::ReadOnly | QIODevice::Text))
        return;

    static const QRegularExpression rx_base(QStringLiteral(R""("BaseInstallFolder_\d+"\s+"([^"]+)")""), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression rx_idx(QStringLiteral(R""("\d+"\s+"([^"]+)")""), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression rx_path(QStringLiteral(R""("path"\s+"([^"]+)")""), QRegularExpression::CaseInsensitiveOption);

    QTextStream stream(&vdf);
    stream.setCodec("UTF-8");
    while (!stream.atEnd()) {
        const QString line = stream.readLine();
        for (const QRegularExpression* rx : { &rx_base, &rx_idx, &rx_path }) {
            const auto match = rx->match(line);
            if (!match.hasMatch())
                continue;
            QString base_path = match.captured(1);
            if (!base_path.contains(QChar('/')) && !base_path.contains(QChar('\\')))
                continue;
            base_path.replace(QLatin1String("\\\\"), QLatin1String("/"));
            out_steamapps.append(QDir::cleanPath(base_path) + QLatin1String("/steamapps"));
            break;
        }
    }
}

void add_steam_fingerprints(QJsonArray& out)
{
    const bool flatpak_steam_installed =
        providers::is_flatpak_app_installed(QStringLiteral("com.valvesoftware.Steam"));
    QJsonObject runtime_obj;
    runtime_obj[QStringLiteral("steam_bin")] = QStandardPaths::findExecutable(QStringLiteral("steam"));
    runtime_obj[QStringLiteral("flatpak_steam_installed")] = flatpak_steam_installed;
    runtime_obj[QStringLiteral("flatpak_cli_available")] = providers::is_flatpak_cli_available();
    // Absolute CLI path so AppImage PATH changes invalidate relative `flatpak run` caches.
    runtime_obj[QStringLiteral("flatpak_cli")] = providers::flatpak_cli_path();
    out.append(runtime_obj);

    QStringList steam_roots;
    if (flatpak_steam_installed)
        steam_roots << providers::steam_flatpak_data_dir();

    const QStringList std_paths = QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
    for (const QString& dir : std_paths)
        steam_roots << (dir + QLatin1String("/Steam"));
    steam_roots << (providers::real_home_path() + QLatin1String("/.steam/steam"));

    QSet<QString> seen_roots;
    QStringList steamapps_dirs;
    QStringList tracked_files;

    for (const QString& raw_root : qAsConst(steam_roots)) {
        const QFileInfo root_fi(raw_root);
        if (!root_fi.exists() || !root_fi.isDir())
            continue;
        const QString canonical = root_fi.canonicalFilePath();
        const QString key = canonical.isEmpty() ? QDir::cleanPath(raw_root) : canonical;
        if (seen_roots.contains(key))
            continue;
        seen_roots.insert(key);

        const QDir root_dir(key);
        const QString config_vdf = root_dir.absoluteFilePath(QStringLiteral("config/config.vdf"));
        const QString config_lib_vdf = root_dir.absoluteFilePath(QStringLiteral("config/libraryfolders.vdf"));
        const QString steamapps_dir = root_dir.absoluteFilePath(QStringLiteral("steamapps"));
        const QString steamapps_lib_vdf = QDir(steamapps_dir).absoluteFilePath(QStringLiteral("libraryfolders.vdf"));

        tracked_files << config_vdf << config_lib_vdf << steamapps_lib_vdf;
        steamapps_dirs << steamapps_dir;
        collect_steam_vdf_dirs(config_vdf, steamapps_dirs);
        collect_steam_vdf_dirs(config_lib_vdf, steamapps_dirs);
        collect_steam_vdf_dirs(steamapps_lib_vdf, steamapps_dirs);
    }

    QSet<QString> seen_steamapps;
    for (const QString& dir_path : qAsConst(steamapps_dirs)) {
        const QFileInfo dir_fi(dir_path);
        if (!dir_fi.exists() || !dir_fi.isDir())
            continue;
        const QString canonical = dir_fi.canonicalFilePath();
        const QString key = canonical.isEmpty() ? QDir::cleanPath(dir_path) : canonical;
        if (seen_steamapps.contains(key))
            continue;
        seen_steamapps.insert(key);

        QDirIterator it(key, QStringList { QStringLiteral("appmanifest_*.acf") }, QDir::Files | QDir::Readable);
        while (it.hasNext())
            tracked_files.append(it.next());
    }

    tracked_files.removeDuplicates();
    tracked_files.sort();
    for (const QString& path : qAsConst(tracked_files))
        add_file_fingerprint(out, path);
}

void add_native_gog_fingerprints(QJsonArray& out, const providers::Provider* const gog_provider)
{
    QStringList gog_roots {
        paths::homePath() + QStringLiteral("/GOG Games"),
    };
    if (gog_provider) {
        const auto it = gog_provider->options().find(QLatin1String("directories"));
        if (it != gog_provider->options().cend()) {
            for (const QString& raw_dir : it->second) {
                const QString expanded = providers::expand_home_path(raw_dir);
                if (!expanded.isEmpty())
                    gog_roots.append(expanded);
            }
        }
    }

    QSet<QString> seen_roots;
    QStringList tracked_files;
    for (const QString& raw_root : qAsConst(gog_roots)) {
        const QFileInfo root_fi(raw_root);
        if (!root_fi.exists() || !root_fi.isDir())
            continue;
        const QString canonical = root_fi.canonicalFilePath();
        const QString key = canonical.isEmpty() ? QDir::cleanPath(raw_root) : canonical;
        if (seen_roots.contains(key))
            continue;
        seen_roots.insert(key);

        QDirIterator dir_it(key, QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::FollowSymlinks);
        while (dir_it.hasNext()) {
            const QString gamedir = dir_it.next();
            const QString start_sh = gamedir + QStringLiteral("/start.sh");
            if (QFileInfo::exists(start_sh)) {
                tracked_files.append(start_sh);
                const QString gameinfo = gamedir + QStringLiteral("/gameinfo");
                if (QFileInfo::exists(gameinfo))
                    tracked_files.append(gameinfo);
                collect_goggame_info_files(gamedir, tracked_files);
            }
        }
    }

    tracked_files.removeDuplicates();
    tracked_files.sort();
    for (const QString& path : qAsConst(tracked_files))
        add_file_fingerprint(out, path);
}

void add_lutris_fingerprints(QJsonArray& out)
{
    QJsonObject runtime_obj;
    runtime_obj[QStringLiteral("lutris_bin")] = QStandardPaths::findExecutable(QStringLiteral("lutris"));
#ifdef Q_OS_LINUX
    runtime_obj[QStringLiteral("flatpak_lutris_installed")] =
        providers::is_flatpak_app_installed(QStringLiteral("net.lutris.Lutris"));
    runtime_obj[QStringLiteral("flatpak_cli")] = providers::flatpak_cli_path();
#endif
    out.append(runtime_obj);

    const QStringList data_roots = QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
    for (const QString& root_path : data_roots) {
        const QString lutris_dir = root_path + QLatin1String("/lutris");
        if (!QFileInfo::exists(lutris_dir))
            continue;
        add_file_fingerprint(out, lutris_dir + QLatin1String("/pga.db"));
        add_file_fingerprint(out, lutris_dir + QLatin1String("/pga.db-wal"));
    }

#ifdef Q_OS_LINUX
    const QByteArray home_env = qgetenv("HOME");
    const QString real_home = !home_env.isEmpty()
        ? QString::fromLocal8Bit(home_env)
        : QDir::homePath();
    const QString flatpak_db = real_home
        + QStringLiteral("/.var/app/net.lutris.Lutris/data/lutris/pga.db");
    if (QFileInfo::exists(flatpak_db)) {
        add_file_fingerprint(out, flatpak_db);
        add_file_fingerprint(out, flatpak_db + QStringLiteral("-wal"));
    }
#endif
}

void add_es2_fingerprints(QJsonArray& out, const providers::Provider* const es2_provider)
{
    QStringList config_dirs;
    if (es2_provider) {
        const auto it = es2_provider->options().find(QStringLiteral("installdir"));
        if (it != es2_provider->options().cend() && !it->second.empty() && !it->second.front().isEmpty()) {
            const QString expanded = providers::expand_home_path(it->second.front());
            if (!expanded.isEmpty())
                config_dirs.append(QDir::cleanPath(expanded));
        }
    }
    if (config_dirs.isEmpty()) {
        config_dirs << (paths::homePath() + QStringLiteral("/.emulationstation"))
                    << QStringLiteral("/etc/emulationstation");
    }

    QStringList tracked_files;
    QStringList emulator_bins;
    const QRegularExpression re_sys_path(QStringLiteral("<path>([^<]+)</path>"));
    const QRegularExpression re_sys_cmd(QStringLiteral("<command>([^<]+)</command>"));
    for (const QString& dir : qAsConst(config_dirs)) {
        const QString systems_cfg = QDir(dir).absoluteFilePath(QStringLiteral("es_systems.cfg"));
        if (QFileInfo::exists(systems_cfg)) {
            tracked_files.append(systems_cfg);
            QFile cfg_file(systems_cfg);
            if (cfg_file.open(QIODevice::ReadOnly | QIODevice::Text)) {
                const QString xml = QString::fromUtf8(cfg_file.readAll());
                QRegularExpressionMatchIterator mit = re_sys_path.globalMatch(xml);
                while (mit.hasNext()) {
                    const QString raw_sys_path = mit.next().captured(1).trimmed();
                    const QString sys_path = providers::expand_home_path(raw_sys_path);
                    if (sys_path.isEmpty())
                        continue;
                    const QString sys_gamelist = QDir(sys_path).absoluteFilePath(QStringLiteral("gamelist.xml"));
                    if (QFileInfo::exists(sys_gamelist))
                        tracked_files.append(sys_gamelist);
                }

                // Fingerprint emulator binaries so replacing/removing a relative
                // command on PATH (or an absolute path) invalidates the cache.
                QRegularExpressionMatchIterator cit = re_sys_cmd.globalMatch(xml);
                while (cit.hasNext()) {
                    QString cmd = cit.next().captured(1).trimmed();
                    cmd.replace(QLatin1String("%ROM%"), QLatin1String("{file.path}"))
                       .replace(QLatin1String("%ROM_RAW%"), QLatin1String("{file.path}"))
                       .replace(QLatin1String("%BASENAME%"), QLatin1String("{file.basename}"));
                    const QStringList tokens = ::utils::tokenize_command(cmd);
                    if (tokens.isEmpty())
                        continue;
                    const QString& exe = tokens.first();
                    if (exe.contains(QLatin1Char('{')))
                        continue;
                    if (QFileInfo(exe).isAbsolute()) {
                        emulator_bins.append(exe);
                    } else if (!exe.contains(QLatin1Char('/')) && !exe.contains(QLatin1Char('\\'))) {
                        const QString resolved = QStandardPaths::findExecutable(exe);
                        emulator_bins.append(resolved.isEmpty() ? exe : resolved);
                    }
                }
            }
        }

        const QString gamelists_dir = QDir(dir).absoluteFilePath(QStringLiteral("gamelists"));
        if (QFileInfo(gamelists_dir).isDir()) {
            QDirIterator it(gamelists_dir, QDir::Dirs | QDir::NoDotAndDotDot);
            while (it.hasNext()) {
                const QString gl = QDir(it.next()).absoluteFilePath(QStringLiteral("gamelist.xml"));
                if (QFileInfo::exists(gl))
                    tracked_files.append(gl);
            }
        }
    }

    tracked_files.removeDuplicates();
    tracked_files.sort();
    for (const QString& path : qAsConst(tracked_files))
        add_file_fingerprint(out, path);

    emulator_bins.removeDuplicates();
    emulator_bins.sort();
    for (const QString& path : qAsConst(emulator_bins)) {
        if (QFileInfo(path).isAbsolute())
            add_file_fingerprint(out, path);
        else {
            QJsonObject missing;
            missing[QStringLiteral("emulator")] = path;
            missing[QStringLiteral("exists")] = false;
            out.append(missing);
        }
    }
}
#endif

bool cached_launch_commands_valid(const QJsonArray& games)
{
    for (const QJsonValue& value : games) {
        const QString launch_cmd = value.toObject().value(QStringLiteral("launch_cmd")).toString();
        if (launch_cmd.isEmpty())
            continue;
        const QStringList tokens = ::utils::tokenize_command(launch_cmd);
        if (tokens.isEmpty())
            continue;
        const QString& cmd = tokens.first();
        // `flatpak run …` — accept PATH or well-known absolute CLI paths.
        if (cmd.compare(QLatin1String("flatpak"), Qt::CaseInsensitive) == 0
            || QFileInfo(cmd).fileName().compare(QLatin1String("flatpak"), Qt::CaseInsensitive) == 0) {
#ifdef Q_OS_LINUX
            if (!providers::is_flatpak_cli_available()) {
                Log::info(LOGMSG("Ignoring game index cache: cached Flatpak launch but `flatpak` CLI is missing"));
                return false;
            }
            // Bare `flatpak` is only valid when the CLI resolves on PATH / well-known paths.
            if (!QFileInfo(cmd).isAbsolute()
                && QStandardPaths::findExecutable(QStringLiteral("flatpak")).isEmpty()
                && providers::flatpak_cli_path().isEmpty()) {
                Log::info(LOGMSG("Ignoring game index cache: relative `flatpak` launch but CLI is missing"));
                return false;
            }
            if (QFileInfo(cmd).isAbsolute() && !QFileInfo(cmd).isExecutable()) {
                Log::info(LOGMSG("Ignoring game index cache: cached Flatpak CLI missing (`%1`)").arg(cmd));
                return false;
            }
#endif
            continue;
        }
        if (cmd.compare(QLatin1String("lutris"), Qt::CaseInsensitive) == 0) {
            if (QStandardPaths::findExecutable(QStringLiteral("lutris")).isEmpty()) {
                Log::info(LOGMSG("Ignoring game index cache: cached Lutris launch but `lutris` is missing"));
                return false;
            }
            continue;
        }
        if (cmd.compare(QLatin1String("steam"), Qt::CaseInsensitive) == 0) {
            if (QStandardPaths::findExecutable(QStringLiteral("steam")).isEmpty()) {
                Log::info(LOGMSG("Ignoring game index cache: cached Steam launch but `steam` is missing"));
                return false;
            }
            continue;
        }
        // Template variables (ES2 {file.path}) — skip.
        if (cmd.contains(QLatin1Char('{')))
            continue;
        // Relative PATH commands (no slash): require the binary to resolve.
        if (!QFileInfo(cmd).isAbsolute()) {
            if (!cmd.contains(QLatin1Char('/')) && !cmd.contains(QLatin1Char('\\'))
                && QStandardPaths::findExecutable(cmd).isEmpty()) {
                Log::info(LOGMSG("Ignoring game index cache: cached launch command not on PATH (`%1`)").arg(cmd));
                return false;
            }
            // Relative with path separators needs a basedir at launch time.
            continue;
        }
        const QFileInfo fi(cmd);
        if (!fi.exists() || !fi.isFile() || !fi.isExecutable()) {
            Log::info(LOGMSG("Ignoring game index cache: cached launch executable missing (`%1`)").arg(cmd));
            return false;
        }
    }
    return true;
}

QJsonObject collection_to_json(const model::Collection& collection)
{
    QJsonObject obj;
    obj[QStringLiteral("name")] = collection.name();
    obj[QStringLiteral("sort_by")] = collection.sortBy();
    obj[QStringLiteral("short_name")] = collection.shortName();
    obj[QStringLiteral("summary")] = collection.summary();
    obj[QStringLiteral("description")] = collection.description();
    obj[QStringLiteral("common_launch_cmd")] = collection.commonLaunchCmd();
    obj[QStringLiteral("common_launch_workdir")] = collection.commonLaunchWorkdir();
    obj[QStringLiteral("common_relative_basedir")] = collection.commonLaunchCmdBasedir();
    obj[QStringLiteral("assets")] = assets_to_json(collection.assets());
    if (!collection.extraMap().isEmpty())
        obj[QStringLiteral("extra")] = QJsonObject::fromVariantMap(collection.extraMap());
    return obj;
}

QJsonObject game_to_json(
    const providers::SearchContext& sctx,
    const model::Game& game,
    const HashMap<const model::GameFile*, QStringList>& aliases_by_file,
    const HashMap<const model::GameFile*, QStringList>& uri_aliases_by_file)
{
    QJsonObject obj;
    obj[QStringLiteral("title")] = game.title();
    obj[QStringLiteral("sort_by")] = game.sortBy();
    if (game.hasSlug())
        obj[QStringLiteral("slug")] = game.slug();
    obj[QStringLiteral("summary")] = game.summary();
    obj[QStringLiteral("description")] = game.description();
    add_non_empty_array(obj, QStringLiteral("developers"), string_list_to_json(game.developerListConst()));
    add_non_empty_array(obj, QStringLiteral("publishers"), string_list_to_json(game.publisherListConst()));
    add_non_empty_array(obj, QStringLiteral("genres"), string_list_to_json(game.genreListConst()));
    add_non_empty_array(obj, QStringLiteral("tags"), string_list_to_json(game.tagListConst()));
    obj[QStringLiteral("player_count")] = game.playerCount();
    obj[QStringLiteral("rating")] = game.rating();
    obj[QStringLiteral("release_date")] = game.releaseDate().toString(Qt::ISODate);
    obj[QStringLiteral("missing")] = game.isMissing();
    if (sctx.is_cached_favorite(game))
        obj[QStringLiteral("provider_favorite")] = true;
    obj[QStringLiteral("launch_cmd")] = game.launchCmd();
    obj[QStringLiteral("launch_workdir")] = game.launchWorkdir();
    obj[QStringLiteral("relative_basedir")] = game.launchCmdBasedir();
    obj[QStringLiteral("assets")] = assets_to_json(game.assets());
    if (!game.extraMap().isEmpty())
        obj[QStringLiteral("extra")] = QJsonObject::fromVariantMap(game.extraMap());

    QJsonArray collection_names;
    if (game.collectionsModel()) {
        for (const model::Collection* const collection : game.collectionsModel()->entries()) {
            if (collection)
                collection_names.append(collection->name());
        }
    }
    add_non_empty_array(obj, QStringLiteral("collections"), collection_names);

    QJsonArray files;
    if (game.filesModel()) {
        for (const model::GameFile* const file : game.filesModel()->entries()) {
            if (!file)
                continue;

            QJsonObject file_obj;
            file_obj[QStringLiteral("path")] = file->path();
            file_obj[QStringLiteral("name")] = file->name();
            file_obj[QStringLiteral("uri")] = file->uri();
            const auto alias_it = aliases_by_file.find(file);
            if (alias_it != aliases_by_file.cend() && !alias_it->second.isEmpty())
                add_non_empty_array(file_obj, QStringLiteral("aliases"), string_list_to_json(alias_it->second));
            const auto uri_alias_it = uri_aliases_by_file.find(file);
            if (uri_alias_it != uri_aliases_by_file.cend() && !uri_alias_it->second.isEmpty())
                add_non_empty_array(file_obj, QStringLiteral("uri_aliases"), string_list_to_json(uri_alias_it->second));
            if (const auto* const stats = sctx.cached_playstats_for(file)) {
                if (stats->play_count > 0)
                    file_obj[QStringLiteral("provider_play_count")] = stats->play_count;
                if (stats->play_time > 0)
                    file_obj[QStringLiteral("provider_play_time")] = static_cast<qint64>(stats->play_time);
                if (stats->last_played.isValid())
                    file_obj[QStringLiteral("provider_last_played")] = stats->last_played.toString(Qt::ISODate);
            }
            files.append(file_obj);
        }
    }
    add_non_empty_array(obj, QStringLiteral("files"), files);

    return obj;
}
} // namespace

QString GameDataCache::cacheFilePath()
{
    return QDir(paths::writableCacheDir()).absoluteFilePath(QStringLiteral("gameindex-v1.json"));
}

QString GameDataCache::buildFingerprint(
    const providers::SearchContext& sctx,
    const std::vector<providers::Provider*>& providers)
{
    QJsonObject root;
    root[QStringLiteral("schema")] = CACHE_SCHEMA_VERSION;
    root[QStringLiteral("revision")] = QStringLiteral(GIT_REVISION);

    QJsonArray provider_ids;
    for (const providers::Provider* provider : providers) {
        if (provider)
            provider_ids.append(QString(provider->codename()));
    }
    root[QStringLiteral("providers")] = provider_ids;
    root[QStringLiteral("root_game_dirs")] = string_list_to_json(sctx.root_game_dirs());
    root[QStringLiteral("verify_files")] = AppSettings::general.verify_files;
    root[QStringLiteral("show_missing_games")] = AppSettings::general.show_missing_games;

    // Keep the fingerprint based only on inputs that are known before the
    // providers run. PegasusProvider may populate pegasus_game_dirs() during
    // scanning, so including it here would make load-time and save-time
    // fingerprints differ and cause permanent cache misses.
    QJsonArray metadata_files;
    for (const QString& dir : paths::configDirs()) {
        add_metadata_fingerprints(metadata_files, dir);
        add_file_fingerprint(metadata_files, QDir(dir).absoluteFilePath(QStringLiteral("settings.txt")));
    }
    add_metadata_fingerprints(metadata_files, QDir(paths::writableConfigDir()).absoluteFilePath(QStringLiteral("metafiles")));
    for (const QString& dir : sctx.root_game_dirs())
        add_metadata_fingerprints(metadata_files, dir);
    root[QStringLiteral("metadata_files")] = metadata_files;

#ifdef Q_OS_LINUX
    const providers::Provider* gog_provider = nullptr;
    const providers::Provider* es2_provider = nullptr;
    bool has_steam_provider = false;
    bool has_lutris_provider = false;
    for (const providers::Provider* provider : providers) {
        if (!provider)
            continue;
        if (provider->codename() == QLatin1String("gog"))
            gog_provider = provider;
        else if (provider->codename() == QLatin1String("steam"))
            has_steam_provider = true;
        else if (provider->codename() == QLatin1String("lutris"))
            has_lutris_provider = true;
        else if (provider->codename() == QLatin1String("es2"))
            es2_provider = provider;
    }

    if (has_steam_provider) {
        QJsonArray steam_files;
        add_steam_fingerprints(steam_files);
        if (!steam_files.isEmpty())
            root[QStringLiteral("steam_files")] = steam_files;
    }

    if (has_lutris_provider) {
        QJsonArray lutris_files;
        add_lutris_fingerprints(lutris_files);
        if (!lutris_files.isEmpty())
            root[QStringLiteral("lutris_files")] = lutris_files;
    }

    if (es2_provider) {
        QJsonArray es2_files;
        add_es2_fingerprints(es2_files, es2_provider);
        if (!es2_files.isEmpty())
            root[QStringLiteral("es2_files")] = es2_files;
    }

    if (gog_provider) {
        QJsonArray heroic_files;
        add_heroic_fingerprints(heroic_files, gog_provider);
        if (!heroic_files.isEmpty())
            root[QStringLiteral("heroic_files")] = heroic_files;

        QJsonArray gog_files;
        add_native_gog_fingerprints(gog_files, gog_provider);
        if (!gog_files.isEmpty())
            root[QStringLiteral("gog_files")] = gog_files;
    }
#endif

    const QJsonDocument doc(root);
    const QByteArray hash = QCryptographicHash::hash(doc.toJson(QJsonDocument::Compact), QCryptographicHash::Sha256).toHex();
    return QString::fromLatin1(hash);
}

bool GameDataCache::load(
    providers::SearchContext& sctx,
    const std::vector<providers::Provider*>& providers,
    const QString& fingerprint)
{
    const QString expected_fingerprint = fingerprint.isEmpty()
        ? buildFingerprint(sctx, providers)
        : fingerprint;
    QFile file(cacheFilePath());
    if (!file.open(QIODevice::ReadOnly))
        return false;

    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    const QJsonObject root = doc.object();
    if (root.value(QStringLiteral("schema")).toInt() != CACHE_SCHEMA_VERSION)
        return false;
    if (root.value(QStringLiteral("fingerprint")).toString() != expected_fingerprint){
        Log::info(LOGMSG("Ignoring game index cache: fingerprint mismatch"));
        return false;
    }

    const QJsonArray games = root.value(QStringLiteral("games")).toArray();
    if (!cached_launch_commands_valid(games))
        return false;

    const QJsonArray collections = root.value(QStringLiteral("collections")).toArray();
    for (const QJsonValue& value : collections) {
        const QJsonObject obj = value.toObject();
        const QString name = obj.value(QStringLiteral("name")).toString();
        if (name.isEmpty())
            continue;

        model::Collection* collection = sctx.get_or_create_collection(name);
        const QString coll_sort_by = obj.value(QStringLiteral("sort_by")).toString();
        if (!coll_sort_by.isEmpty())
            collection->setSortBy(coll_sort_by);
        const QString short_name = obj.value(QStringLiteral("short_name")).toString();
        if (!short_name.isEmpty())
            collection->setShortName(short_name);
        collection->setSummary(obj.value(QStringLiteral("summary")).toString());
        collection->setDescription(obj.value(QStringLiteral("description")).toString());
        collection->setCommonLaunchCmd(obj.value(QStringLiteral("common_launch_cmd")).toString());
        collection->setCommonLaunchWorkdir(obj.value(QStringLiteral("common_launch_workdir")).toString());
        collection->setCommonLaunchCmdBasedir(obj.value(QStringLiteral("common_relative_basedir")).toString());
        assets_from_json(collection->assetsMut(), obj.value(QStringLiteral("assets")));
        const QJsonObject coll_extra = obj.value(QStringLiteral("extra")).toObject();
        if (!coll_extra.isEmpty())
            collection->extraMapMut() = coll_extra.toVariantMap();
    }

    for (const QJsonValue& value : games) {
        const QJsonObject obj = value.toObject();
        const QString title = obj.value(QStringLiteral("title")).toString();
        if (title.isEmpty())
            continue;

        model::Game* game = sctx.create_game();
        game->setTitle(title);
        const QString game_sort_by = obj.value(QStringLiteral("sort_by")).toString();
        if (!game_sort_by.isEmpty())
            game->setSortBy(game_sort_by);
        const QString slug = obj.value(QStringLiteral("slug")).toString();
        if (!slug.isEmpty())
            game->setSlug(slug);
        game->setSummary(obj.value(QStringLiteral("summary")).toString());
        game->setDescription(obj.value(QStringLiteral("description")).toString());
        game->developerList().append(json_to_string_list(obj.value(QStringLiteral("developers"))));
        game->publisherList().append(json_to_string_list(obj.value(QStringLiteral("publishers"))));
        game->genreList().append(json_to_string_list(obj.value(QStringLiteral("genres"))));
        game->tagList().append(json_to_string_list(obj.value(QStringLiteral("tags"))));
        game->setPlayerCount(obj.value(QStringLiteral("player_count")).toInt(1));
        game->setRating(static_cast<float>(obj.value(QStringLiteral("rating")).toDouble(0.0)));
        game->setReleaseDate(QDate::fromString(obj.value(QStringLiteral("release_date")).toString(), Qt::ISODate));
        game->setMissing(obj.value(QStringLiteral("missing")).toBool(false));
        if (obj.value(QStringLiteral("provider_favorite")).toBool(false)) {
            game->setFavorite(true);
            sctx.mark_cached_favorite(*game);
        }
        game->setLaunchCmd(obj.value(QStringLiteral("launch_cmd")).toString());
        game->setLaunchWorkdir(obj.value(QStringLiteral("launch_workdir")).toString());
        game->setLaunchCmdBasedir(obj.value(QStringLiteral("relative_basedir")).toString());
        assets_from_json(game->assetsMut(), obj.value(QStringLiteral("assets")));
        const QJsonObject game_extra = obj.value(QStringLiteral("extra")).toObject();
        if (!game_extra.isEmpty())
            game->extraMapMut() = game_extra.toVariantMap();

        const QStringList collection_names = json_to_string_list(obj.value(QStringLiteral("collections")));
        for (const QString& collection_name : collection_names) {
            if (collection_name.isEmpty())
                continue;
            model::Collection* collection = sctx.get_or_create_collection(collection_name);
            sctx.game_add_to(*game, *collection);
        }

        const QJsonArray files = obj.value(QStringLiteral("files")).toArray();
        for (const QJsonValue& file_value : files) {
            const QJsonObject file_obj = file_value.toObject();
            const QString uri = file_obj.value(QStringLiteral("uri")).toString();
            const QString path = file_obj.value(QStringLiteral("path")).toString();
            // URI games (steam:, lutris:, ...) also have a non-empty path, so the URI
            // must win or favorites/playtime lookups by URI break after a restore.
            model::GameFile* game_file = nullptr;
            if (!uri.isEmpty())
                game_file = sctx.game_add_uri(*game, uri);
            else if (!path.isEmpty())
                game_file = sctx.game_add_filepath(*game, path);

            if (game_file) {
                const QString file_name = file_obj.value(QStringLiteral("name")).toString();
                if (!file_name.isEmpty())
                    game_file->setName(file_name);

                const QStringList aliases = json_to_string_list(file_obj.value(QStringLiteral("aliases")));
                for (const QString& alias : aliases) {
                    if (!alias.isEmpty())
                        sctx.game_add_filepath_alias(*game_file, alias);
                }
                const QStringList uri_aliases = json_to_string_list(file_obj.value(QStringLiteral("uri_aliases")));
                for (const QString& uri_alias : uri_aliases) {
                    if (!uri_alias.isEmpty())
                        sctx.game_add_uri_alias(*game_file, uri_alias);
                }

                const int prov_play_count = file_obj.value(QStringLiteral("provider_play_count")).toInt(0);
                const qint64 prov_play_time = static_cast<qint64>(file_obj.value(QStringLiteral("provider_play_time")).toDouble(0.0));
                const QDateTime prov_last_played = QDateTime::fromString(
                    file_obj.value(QStringLiteral("provider_last_played")).toString(), Qt::ISODate);
                if (prov_play_count > 0 || prov_play_time > 0 || prov_last_played.isValid()) {
                    game_file->update_playstats(prov_play_count, prov_play_time, prov_last_played);
                    sctx.record_cached_playstats(*game_file, prov_play_count, prov_play_time, prov_last_played);
                }
            }
        }
    }

    Log::info(LOGMSG("Loaded game index cache"));
    return true;
}

void GameDataCache::save(
    const providers::SearchContext& sctx,
    const std::vector<providers::Provider*>& providers,
    const std::vector<model::Collection*>& collections,
    const std::vector<model::Game*>& games,
    const QString& fingerprint)
{
    if (sctx.has_failed_downloads()) {
        Log::warning(LOGMSG("Skipping game index cache save because %1 online metadata download(s) failed; will retry on next launch")
            .arg(QString::number(sctx.failed_download_count())));
        clear();
        return;
    }

    QJsonObject root;
    root[QStringLiteral("schema")] = CACHE_SCHEMA_VERSION;
    root[QStringLiteral("fingerprint")] = fingerprint.isEmpty()
        ? buildFingerprint(sctx, providers)
        : fingerprint;

    QJsonArray collection_array;
    for (const model::Collection* collection : collections) {
        if (collection)
            collection_array.append(collection_to_json(*collection));
    }
    add_non_empty_array(root, QStringLiteral("collections"), collection_array);

    std::unordered_set<const model::GameFile*> live_files;
    for (const model::Game* game : games) {
        if (!game || !game->filesModel())
            continue;
        for (const model::GameFile* file : game->filesModel()->entries()) {
            if (file)
                live_files.insert(file);
        }
    }

    HashMap<const model::GameFile*, QStringList> aliases_by_file;
    for (const auto& entry : sctx.current_filepath_to_entry_map()) {
        const model::GameFile* const file = entry.second;
        if (!file || live_files.count(file) == 0)
            continue;
        const QString& alias_path = entry.first;
        if (alias_path.isEmpty()
            || alias_path == file->path()
            || alias_path == ::clean_abs_path(file->fileinfo())) {
            continue;
        }
        aliases_by_file[file].append(alias_path);
    }
    for (auto& pair : aliases_by_file) {
        pair.second.removeDuplicates();
        pair.second.sort();
    }

    HashMap<const model::GameFile*, QStringList> uri_aliases_by_file;
    for (const auto& entry : sctx.current_uri_to_entry_map()) {
        const model::GameFile* const file = entry.second;
        if (!file || live_files.count(file) == 0)
            continue;
        const QString& alias_uri = entry.first;
        if (alias_uri.isEmpty() || alias_uri == file->uri())
            continue;
        uri_aliases_by_file[file].append(alias_uri);
    }
    for (auto& pair : uri_aliases_by_file) {
        pair.second.removeDuplicates();
        pair.second.sort();
    }

    QJsonArray game_array;
    for (const model::Game* game : games) {
        if (game)
            game_array.append(game_to_json(sctx, *game, aliases_by_file, uri_aliases_by_file));
    }
    add_non_empty_array(root, QStringLiteral("games"), game_array);

    QDir().mkpath(paths::writableCacheDir());
    QSaveFile file(cacheFilePath());
    if (!file.open(QIODevice::WriteOnly)) {
        Log::warning(LOGMSG("Could not open game index cache for writing"));
        return;
    }

    const QByteArray payload = QJsonDocument(root).toJson(QJsonDocument::Compact);
    if (file.write(payload) != payload.size()) {
        file.cancelWriting();
        Log::warning(LOGMSG("Could not write game index cache"));
        return;
    }
    if (!file.commit())
        Log::warning(LOGMSG("Could not write game index cache"));
    else
        Log::info(LOGMSG("Saved game index cache"));
}

void GameDataCache::clear()
{
    QFile::remove(cacheFilePath());
}
