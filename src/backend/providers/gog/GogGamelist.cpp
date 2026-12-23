// Pegasus Frontend
// Copyright (C) 2017-2020  Mátyás Mustoha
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


#include "GogGamelist.h"

#include "Log.h"
#include "Paths.h"
#include "model/gaming/Assets.h"
#include "model/gaming/Collection.h"
#include "model/gaming/Game.h"
#include "types/AssetType.h"
#include "providers/ProviderUtils.h"
#include "providers/SearchContext.h"
#include "utils/CommandTokenizer.h"
#include "utils/MoveOnly.h"
#include "utils/PathTools.h"

#include <QCryptographicHash>
#include <QDate>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QLocale>
#include <QRegularExpression>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QStringBuilder>
#include <QTextStream>
#include <QUrl>

#include <algorithm>


namespace {
// TODO: C++20
struct GogEntry {
    QString id;
    QString name;
    QString exe;
    QString launch_cmd;
    QString workdir;
    QString install_dir;
    QString config_root;
    QString launcher_app_name;
    QString art_cover;
    QString art_square;
    QString art_logo;
    QString art_background;
    QString summary;
    QString description;
    QString developer;
    QString publisher;
    QStringList genres;
    QStringList screenshots;
    QDate release_date;
    float rating = 0.f;
    bool sideload = false;

    GogEntry(QString id, QString name, QString exe, QString launch_cmd, QString workdir, QString install_dir = QString())
        : id(std::move(id))
        , name(std::move(name))
        , exe(std::move(exe))
        , launch_cmd(std::move(launch_cmd))
        , workdir(std::move(workdir))
        , install_dir(std::move(install_dir))
    {}

    MOVE_ONLY(GogEntry)
};

bool is_heroic_launch(const QString& launch_cmd)
{
    return launch_cmd.contains(QLatin1String("heroic://"));
}

bool invalid_entry(const GogEntry& entry)
{
    if (entry.name.isEmpty() || entry.launch_cmd.isEmpty() || entry.exe.isEmpty())
        return true;

    // Heroic entries may point at an unmounted multi-drive install_path; still list them.
    if (is_heroic_launch(entry.launch_cmd))
        return false;

    return !QFileInfo::exists(entry.exe);
}

QString canonical_dir_key(const QString& dir_path)
{
    if (dir_path.isEmpty())
        return {};
    const QFileInfo fi(dir_path);
    const QString canonical = fi.exists() ? fi.canonicalFilePath() : QString();
    return canonical.isEmpty() ? QDir::cleanPath(dir_path) : canonical;
}

QString canonical_file_key(const QString& path)
{
    return canonical_dir_key(path);
}

struct SideloadHistoryAlias {
    QString sideload_uri;
    QString kept_id;
    QString kept_exe;
    QString kept_install_dir;
};

void remember_sideload_alias(
    std::vector<SideloadHistoryAlias>& history_aliases,
    const GogEntry& dropped,
    const GogEntry& kept)
{
    if (dropped.id.isEmpty() || dropped.id == kept.id)
        return;
    history_aliases.push_back({
        QLatin1String("gog:") % dropped.id,
        kept.id,
        kept.exe,
        kept.install_dir,
    });
}

struct SideloadPathKeys {
    QStringList exe_keys;
};

bool path_is_inside_dir(const QString& path_key, const QString& dir_key)
{
    return !path_key.isEmpty()
        && !dir_key.isEmpty()
        && (path_key == dir_key || path_key.startsWith(dir_key + QLatin1Char('/')));
}

void add_sideload_path_keys(SideloadPathKeys& keys, const GogEntry& entry)
{
    // Same executable path means the same Heroic/Dark1HGL import.
    // A folder, or a directory used as the launch path, is not enough to merge
    // another game whose executable only lives inside that folder.
    // Launch-URL entries with no local executable use a placeholder, not a path.
    if (entry.exe.isEmpty() || !QFileInfo(entry.exe).isAbsolute())
        return;
    const QString exe_key = canonical_file_key(entry.exe);
    if (exe_key.isEmpty())
        return;
    if (!keys.exe_keys.contains(exe_key))
        keys.exe_keys.append(exe_key);
}

bool sideload_keys_overlap(const SideloadPathKeys& left, const SideloadPathKeys& right)
{
    for (const QString& exe_key : left.exe_keys) {
        if (right.exe_keys.contains(exe_key))
            return true;
    }
    return false;
}

void absorb_sideload_path_keys(SideloadPathKeys& into, const SideloadPathKeys& from)
{
    for (const QString& exe_key : from.exe_keys) {
        if (!into.exe_keys.contains(exe_key))
            into.exe_keys.append(exe_key);
    }
}

#ifdef Q_OS_LINUX
constexpr QLatin1String HEROIC_FLATPAK_PKG("com.heroicgameslauncher.hgl");

struct HeroicLaunchers {
    QString explicit_prefix;  // providers.gog.launch_helper override
    QString dark1hgl_prefix;  // Dark1HGL AppImage / binary / desktop entry
    QString stock_prefix;     // Stock native Heroic AppImage / binary / desktop entry
    QString flatpak_prefix;   // "flatpak run com.heroicgameslauncher.hgl" or empty

    bool empty() const {
        return explicit_prefix.isEmpty()
            && dark1hgl_prefix.isEmpty()
            && stock_prefix.isEmpty()
            && flatpak_prefix.isEmpty();
    }
};

QString normalize_install_path(QString path)
{
    path.replace(QLatin1Char('\\'), QLatin1Char('/'));
    return QDir::cleanPath(path);
}

QString sideload_folder_for_exe(const QString& exe, const QString& stored_folder)
{
    // The game folder is the folder of the absolute executable Heroic points at.
    // A relative path must not be turned into a folder under the process cwd.
    if (!exe.isEmpty() && QFileInfo(exe).isAbsolute()) {
        const QString cleaned = normalize_install_path(exe);
        if ((!stored_folder.isEmpty() && cleaned == stored_folder) || QFileInfo(cleaned).isDir())
            return cleaned;
        return QFileInfo(cleaned).absolutePath();
    }
    if (!stored_folder.isEmpty() && QFileInfo(stored_folder).isAbsolute())
        return stored_folder;
    return {};
}

bool json_truthy(const QJsonValue& value)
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

bool looks_numeric_gog_id(const QString& value)
{
    static const QRegularExpression re(QStringLiteral("^\\d+$"));
    return re.match(value).hasMatch();
}

bool is_wrapper_token(const QString& token)
{
    const QString base = QFileInfo(token).fileName().toLower();
    return base == QLatin1String("env")
        || base == QLatin1String("sh")
        || base == QLatin1String("bash")
        || base == QLatin1String("zsh")
        || base == QLatin1String("dash")
        || base == QLatin1String("nice")
        || base == QLatin1String("ionice")
        || base == QLatin1String("systemd-run")
        || base == QLatin1String("dbus-launch");
}

QStringList appimage_search_roots()
{
    const QString home = paths::homePath();
    QStringList roots {
        home + QStringLiteral("/Applications"),
        home + QStringLiteral("/AppImages"),
        home + QStringLiteral("/appimages"),
        home + QStringLiteral("/Games"),
        home + QStringLiteral("/bin"),
        home + QStringLiteral("/.local/bin"),
        QStringLiteral("/opt"),
        home + QStringLiteral("/Downloads"),
        home + QStringLiteral("/Desktop"),
    };
    const QString downloads = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (!downloads.isEmpty())
        roots << downloads;
    const QString desktop = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    if (!desktop.isEmpty())
        roots << desktop;
    roots.removeDuplicates();
    return roots;
}

bool name_looks_like_heroic(const QString& filename)
{
    const QString lower = filename.toLower();
    return lower.contains(QLatin1String("heroic"))
        || lower.contains(QLatin1String("dark1hgl"))
        || lower.contains(QLatin1String("dark1-hgl"));
}

bool name_looks_like_dark1hgl(const QString& filename)
{
    const QString lower = filename.toLower();
    // Dark1HGL ships as Heroic-*-gog.<n>-*.AppImage as well as dark1hgl-named builds.
    // Require a Heroic/Dark1 stem before -gog. so unrelated AppImages are not preferred.
    if (lower.contains(QLatin1String("dark1hgl")) || lower.contains(QLatin1String("dark1-hgl")))
        return true;
    const bool heroic_stem = lower.contains(QLatin1String("heroic"));
    return heroic_stem
        && (lower.contains(QLatin1String("-gog.")) || lower.contains(QLatin1String("_gog.")));
}

bool is_appimage_path(const QString& path_or_name)
{
    return QFileInfo(path_or_name).fileName().endsWith(QLatin1String(".AppImage"), Qt::CaseInsensitive);
}

struct CandidateRank {
    bool is_dark1hgl = false;
    bool is_appimage = false;
    int ver_major = 0;
    int ver_minor = 0;
    int ver_patch = 0;
    int gog_rev = 0;
    qint64 mtime_secs = 0;
    bool valid = false;

    bool operator>(const CandidateRank& other) const
    {
        if (valid != other.valid)
            return valid;
        if (is_dark1hgl != other.is_dark1hgl)
            return is_dark1hgl;
        if (is_appimage != other.is_appimage)
            return is_appimage;
        if (ver_major != other.ver_major)
            return ver_major > other.ver_major;
        if (ver_minor != other.ver_minor)
            return ver_minor > other.ver_minor;
        if (ver_patch != other.ver_patch)
            return ver_patch > other.ver_patch;
        if (gog_rev != other.gog_rev)
            return gog_rev > other.gog_rev;
        return mtime_secs > other.mtime_secs;
    }
};

CandidateRank rank_heroic_candidate(const QString& path, const bool is_dark1hgl_hint = false)
{
    const QString lower = QFileInfo(path).fileName().toLower();
    CandidateRank r;
    r.is_dark1hgl = is_dark1hgl_hint || name_looks_like_dark1hgl(lower);
    if (!r.is_dark1hgl && !lower.contains(QLatin1String("heroic")) && !is_appimage_path(lower))
        return r;

    r.valid = true;
    r.is_appimage = is_appimage_path(lower);

    // Match Heroic-2.22.5-gog.7, dark1hgl-2.22.5-gog.7, or Heroic-2.22.5.
    static const QRegularExpression ver_re(
        QStringLiteral(R"((?:heroic|dark1-?hgl)[^0-9]*(\d+)\.(\d+)\.(\d+)(?:.*?gog\.(\d+))?)"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch m = ver_re.match(lower);
    if (m.hasMatch()) {
        r.ver_major = m.captured(1).toInt();
        r.ver_minor = m.captured(2).toInt();
        r.ver_patch = m.captured(3).toInt();
        if (!m.captured(4).isEmpty())
            r.gog_rev = m.captured(4).toInt();
    }

    const QFileInfo finfo(path);
    if (finfo.exists())
        r.mtime_secs = finfo.lastModified().toSecsSinceEpoch();
    return r;
}

QStringList tokenize_desktop_exec(const QString& exec)
{
    // Freedesktop Exec= supports double quotes and backslash-escaped spaces (\ ).
    QStringList out;
    QString current;
    bool in_single = false;
    bool in_double = false;
    bool escaped = false;

    for (const QChar c : exec) {
        if (escaped) {
            current.append(c);
            escaped = false;
            continue;
        }
        if (c == QLatin1Char('\\') && !in_single) {
            escaped = true;
            continue;
        }
        if (c == QLatin1Char('\'') && !in_double) {
            in_single = !in_single;
            continue;
        }
        if (c == QLatin1Char('"') && !in_single) {
            in_double = !in_double;
            continue;
        }
        if (c.isSpace() && !in_single && !in_double) {
            if (!current.isEmpty()) {
                out.append(current);
                current.clear();
            }
            continue;
        }
        current.append(c);
    }
    if (escaped)
        current.append(QLatin1Char('\\'));
    if (!current.isEmpty())
        out.append(current);
    return out;
}

QString resolve_helper_path(const QString& candidate)
{
    const QString trimmed = providers::expand_home_path(candidate);
    if (trimmed.isEmpty())
        return {};
    if (trimmed.contains(QLatin1Char('/'))) {
        const QFileInfo finfo(trimmed);
        if (finfo.exists() && finfo.isFile() && finfo.isExecutable())
            return finfo.absoluteFilePath();
        return {};
    }
    return QStandardPaths::findExecutable(trimmed);
}

struct DiscoveredHelpers {
    QString dark1hgl;
    CandidateRank dark1hgl_rank;
    QString stock;
    CandidateRank stock_rank;

    void consider(const QString& path, const bool is_dark1hgl, const CandidateRank& rank)
    {
        if (path.isEmpty() || !rank.valid)
            return;
        if (is_dark1hgl) {
            if (rank > dark1hgl_rank) {
                dark1hgl_rank = rank;
                dark1hgl = path;
            }
        } else if (rank > stock_rank) {
            stock_rank = rank;
            stock = path;
        }
    }
};

void scan_dir_for_appimages(const QString& dir_path, const int max_depth, DiscoveredHelpers& out)
{
    QDir dir(dir_path);
    if (!dir.exists())
        return;

    // Filter manually rather than "*.AppImage" because QDir::entryList is case-sensitive on Linux.
    const QFileInfoList entries = dir.entryInfoList(
        QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable);
    for (const QFileInfo& fi : entries) {
        if (fi.isFile()) {
            const QString file = fi.fileName();
            if (!is_appimage_path(file) || !name_looks_like_heroic(file))
                continue;
            if (!fi.isExecutable())
                continue;
            const QString path = fi.absoluteFilePath();
            const bool is_dark1hgl = name_looks_like_dark1hgl(file);
            out.consider(path, is_dark1hgl, rank_heroic_candidate(path, is_dark1hgl));
        } else if (max_depth > 0 && fi.isDir() && !fi.isSymLink()) {
            const QString name = fi.fileName();
            if (name.startsWith(QLatin1Char('.')))
                continue;
            scan_dir_for_appimages(fi.absoluteFilePath(), max_depth - 1, out);
        }
    }
}

void find_heroic_appimages(DiscoveredHelpers& out)
{
    for (const QString& root : appimage_search_roots())
        scan_dir_for_appimages(root, 2, out);

    // Also check top-level ~/ without recursing into the entire home directory.
    scan_dir_for_appimages(paths::homePath(), 0, out);
}

void find_heroic_desktop_execs(DiscoveredHelpers& out)
{
    const QStringList desktop_dirs = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    for (const QString& dir_path : desktop_dirs) {
        QDirIterator it(dir_path, QStringList { QStringLiteral("*.desktop") }, QDir::Files);
        while (it.hasNext()) {
            const QString path = it.next();
            const QString base = it.fileName().toLower();

            QFile file(path);
            if (!file.open(QFile::ReadOnly | QFile::Text))
                continue;

            QTextStream stream(&file);
            stream.setCodec("UTF-8");
            QString line;
            QString desktop_name;
            QString exec_line;
            bool in_desktop_entry = false;
            while (stream.readLineInto(&line)) {
                const QString trimmed = line.trimmed();
                if (trimmed.startsWith(QLatin1Char('['))) {
                    if (trimmed == QLatin1String("[Desktop Entry]")) {
                        in_desktop_entry = true;
                    } else if (in_desktop_entry) {
                        break;
                    }
                    continue;
                }
                if (!in_desktop_entry)
                    continue;
                if (desktop_name.isEmpty() && trimmed.startsWith(QLatin1String("Name=")))
                    desktop_name = trimmed.mid(5).trimmed();
                else if (exec_line.isEmpty() && trimmed.startsWith(QLatin1String("Exec=")))
                    exec_line = trimmed.mid(5).trimmed();
            }

            if (exec_line.isEmpty())
                continue;
            const bool desktop_matches_heroic = name_looks_like_heroic(base)
                || name_looks_like_heroic(desktop_name);
            if (!desktop_matches_heroic && !name_looks_like_heroic(exec_line))
                continue;

            exec_line.replace(QRegularExpression(QStringLiteral("%[fFuUdDnNickvm]")), QString());
            const QStringList parts = tokenize_desktop_exec(exec_line);

            QString chosen;
            for (const QString& part : parts) {
                if (part.startsWith(QLatin1Char('-')))
                    continue;
                if (is_wrapper_token(part))
                    continue;
                if (part.contains(QLatin1Char('=')) && !part.startsWith(QLatin1Char('/')))
                    continue;
                // Require the resolved binary itself to look like Heroic/Dark1HGL.
                // A Heroic-named .desktop whose Exec= points at an unrelated AppImage
                // must not become the GOG launch helper.
                const bool part_matches = name_looks_like_heroic(part)
                    || name_looks_like_heroic(QFileInfo(part).fileName());
                if (!part_matches)
                    continue;
                const QString resolved = resolve_helper_path(part);
                if (!resolved.isEmpty()) {
                    chosen = resolved;
                    break;
                }
            }
            if (chosen.isEmpty())
                continue;

            const bool is_dark1hgl = name_looks_like_dark1hgl(chosen)
                || name_looks_like_dark1hgl(base)
                || name_looks_like_dark1hgl(desktop_name);
            out.consider(chosen, is_dark1hgl, rank_heroic_candidate(chosen, is_dark1hgl));
        }
    }
}

bool is_flatpak_heroic_root(const QString& root)
{
    return root.contains(QLatin1String("/.var/app/") + HEROIC_FLATPAK_PKG);
}

bool is_dark1hgl_config_root(const QString& root)
{
    const QString leaf = QFileInfo(root).fileName().toLower();
    return leaf == QLatin1String("dark1hgl") || leaf == QLatin1String("dark1-hgl");
}

HeroicLaunchers find_heroic_launchers(const HashMap<QString, std::vector<QString>>& options, const QString& log_tag)
{
    HeroicLaunchers out;

    const auto helper_it = options.find(QLatin1String("launch_helper"));
    if (helper_it != options.cend() && !helper_it->second.empty() && !helper_it->second.front().isEmpty()) {
        const QString raw = helper_it->second.front();
        const QString resolved = resolve_helper_path(raw);
        if (!resolved.isEmpty()) {
            out.explicit_prefix = ::utils::escape_command(resolved);
            Log::info(log_tag, LOGMSG("Using providers.gog.launch_helper: `%1`").arg(resolved));
        } else {
            Log::warning(log_tag, LOGMSG(
                "`providers.gog.launch_helper` is set to `%1` but that path is missing or not executable; ignoring.")
                .arg(raw));
        }
    }

    DiscoveredHelpers discovered;
    find_heroic_appimages(discovered);
    find_heroic_desktop_execs(discovered);

    if (!discovered.dark1hgl.isEmpty()) {
        out.dark1hgl_prefix = ::utils::escape_command(discovered.dark1hgl);
        Log::info(log_tag, LOGMSG("Found Dark1HGL helper: `%1`").arg(discovered.dark1hgl));
    } else {
        const QStringList candidates {
            QStringLiteral("dark1hgl"),
            QStringLiteral("Dark1HGL"),
        };
        for (const QString& name : candidates) {
            const QString found = QStandardPaths::findExecutable(name);
            if (found.isEmpty())
                continue;
            out.dark1hgl_prefix = ::utils::escape_command(found);
            Log::info(log_tag, LOGMSG("Found Dark1HGL in PATH: `%1`").arg(found));
            break;
        }
    }

    if (!discovered.stock.isEmpty()) {
        out.stock_prefix = ::utils::escape_command(discovered.stock);
        Log::info(log_tag, LOGMSG("Found Heroic helper: `%1`").arg(discovered.stock));
    } else {
        for (const QString& name : { QStringLiteral("heroic"), QStringLiteral("Heroic") }) {
            const QString found = QStandardPaths::findExecutable(name);
            if (found.isEmpty())
                continue;
            out.stock_prefix = ::utils::escape_command(found);
            Log::info(log_tag, LOGMSG("Found system Heroic in PATH: `%1`").arg(found));
            break;
        }
    }

    {
        const QByteArray home_env = qgetenv("HOME");
        const QString real_home = !home_env.isEmpty()
            ? QString::fromLocal8Bit(home_env)
            : QDir::homePath();
        const QString flatpak_cfg = real_home
            % QLatin1String("/.var/app/")
            % HEROIC_FLATPAK_PKG
            % QLatin1String("/config/heroic/");
        if (QFileInfo::exists(flatpak_cfg)
            && providers::is_flatpak_app_installed(HEROIC_FLATPAK_PKG)) {
            const QString flatpak = providers::flatpak_cli_path();
            if (!flatpak.isEmpty())
                out.flatpak_prefix = ::utils::escape_command(flatpak) % QLatin1String(" run ") % HEROIC_FLATPAK_PKG;
        }
    }

    if (out.empty()) {
        Log::warning(log_tag, LOGMSG(
            "Dark1HGL/Heroic AppImage not found in ~/, ~/Applications, ~/AppImages, ~/Games, ~/Downloads, "
            "~/Desktop, ~/.local/bin, ~/bin, or /opt (look for Heroic-*-gog.*.AppImage). "
            "Set providers.gog.launch_helper to your Dark1HGL AppImage path. "
            "Library entries are still imported; launch needs that helper."));
    }

    return out;
}

QString launch_prefix_for_root(
    const HeroicLaunchers& launchers,
    const QString& root,
    const bool dark1hgl_root_has_games,
    const QString& log_tag)
{
    // Never cross-launch Flatpak's installed.json with a native binary or vice versa.
    if (is_flatpak_heroic_root(root))
        return launchers.flatpak_prefix;

    // Dark1HGL roots must not be handed to stock Heroic (that reports "not installed").
    // Honor providers.gog.launch_helper only when it looks like Dark1HGL; otherwise
    // prefer auto-discovered Dark1HGL over a stock override.
    if (is_dark1hgl_config_root(root)) {
        const auto prefix_looks_dark1hgl = [](const QString& prefix) {
            const QStringList tokens = ::utils::tokenize_command(prefix);
            if (tokens.isEmpty())
                return false;
            return name_looks_like_dark1hgl(QFileInfo(tokens.first()).fileName());
        };
        if (!launchers.explicit_prefix.isEmpty() && prefix_looks_dark1hgl(launchers.explicit_prefix))
            return launchers.explicit_prefix;
        if (!launchers.dark1hgl_prefix.isEmpty()) {
            if (!launchers.explicit_prefix.isEmpty()
                && !prefix_looks_dark1hgl(launchers.explicit_prefix)) {
                Log::warning(log_tag, LOGMSG(
                    "`providers.gog.launch_helper` does not look like Dark1HGL; "
                    "using auto-discovered Dark1HGL for `%1` instead.").arg(root));
            }
            return launchers.dark1hgl_prefix;
        }
        Log::warning(log_tag, LOGMSG(
            "Found Dark1HGL games under `%1` but no Dark1HGL binary/AppImage was detected; "
            "refusing to launch them with stock Heroic (which would report them as not installed). "
            "The library is still imported. Set providers.gog.launch_helper to your Dark1HGL AppImage path.").arg(root));
        return {};
    }

    if (!launchers.explicit_prefix.isEmpty())
        return launchers.explicit_prefix;

    // Prefer Dark1HGL whenever it is available. It is pinned to this exact config
    // root via --user-data-dir, so ~/.config/heroic entries still resolve correctly.
    // Forcing stock Heroic whenever a Dark1HGL library also exists misroutes games
    // that Dark1HGL still owns under the heroic config path.
    Q_UNUSED(dark1hgl_root_has_games);
    if (!launchers.dark1hgl_prefix.isEmpty())
        return launchers.dark1hgl_prefix;

    return launchers.stock_prefix;
}

QStringList heroic_config_roots()
{
    // Prefer Dark1HGL config first so library/launch match the Dark1HGL AppImage.
    QStringList candidates;

    const QStringList config_roots = QStandardPaths::standardLocations(QStandardPaths::GenericConfigLocation);
    for (const QString& root : config_roots) {
        candidates << (root + QStringLiteral("/Dark1HGL"));
        candidates << (root + QStringLiteral("/dark1hgl"));
        candidates << (root + QStringLiteral("/Dark1-HGL"));
        candidates << (root + QStringLiteral("/dark1-hgl"));
    }
    for (const QString& root : config_roots) {
        candidates << (root + QStringLiteral("/Heroic"));
        candidates << (root + QStringLiteral("/heroic"));
    }

    // Flatpak host data is under the real $HOME, not CHIRON_HOME/PEGASUS_HOME.
    const QByteArray home_env = qgetenv("HOME");
    const QString real_home = !home_env.isEmpty()
        ? QString::fromLocal8Bit(home_env)
        : QDir::homePath();
    candidates << (real_home
        % QLatin1String("/.var/app/")
        % HEROIC_FLATPAK_PKG
        % QLatin1String("/config/heroic"));

    // Deduplicate both exact paths and symlinks pointing at the same target directory.
    QStringList roots;
    QSet<QString> seen_canonical;
    for (const QString& raw : candidates) {
        const QString cleaned = QDir::cleanPath(raw);
        const QFileInfo fi(cleaned);
        const QString key = fi.exists() ? fi.canonicalFilePath() : cleaned;
        if (seen_canonical.contains(key))
            continue;
        seen_canonical.insert(key);
        roots << cleaned;
    }
    return roots;
}

// Shallow only: install root + one directory level. Avoid walking Proton/Wine trees.
QString read_goggame_info_name(const QString& install_path, const QString& preferred_id, QString* o_id)
{
    QFileInfoList info_files;

    const QDir root(install_path);
    info_files += root.entryInfoList(QStringList { QStringLiteral("goggame-*.info") }, QDir::Files);

    const QFileInfoList subdirs = root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QFileInfo& subdir : subdirs) {
        const QString base = subdir.fileName();
        if (base.compare(QLatin1String("dosdevices"), Qt::CaseInsensitive) == 0
            || base.compare(QLatin1String("drive_c"), Qt::CaseInsensitive) == 0
            || base.compare(QLatin1String("pfx"), Qt::CaseInsensitive) == 0
            || base.startsWith(QLatin1Char('.')))
            continue;

        info_files += QDir(subdir.absoluteFilePath())
                          .entryInfoList(QStringList { QStringLiteral("goggame-*.info") }, QDir::Files);
    }

    if (info_files.isEmpty())
        return {};

    struct ParsedInfo {
        QString name;
        QString game_id;
        QString root_game_id;
        bool is_dlc = false;
    };

    auto parse_info = [](const QFileInfo& finfo, ParsedInfo& out) -> bool {
        out = {};
        QFile file(finfo.absoluteFilePath());
        if (!file.open(QFile::ReadOnly | QFile::Text))
            return false;
        const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
        if (!doc.isObject())
            return false;
        const QJsonObject obj = doc.object();
        out.name = obj.value(QLatin1String("name")).toString();
        out.game_id = obj.value(QLatin1String("gameId")).toVariant().toString();
        out.root_game_id = obj.value(QLatin1String("rootGameId")).toVariant().toString();
        out.is_dlc = !out.root_game_id.isEmpty()
            && !out.game_id.isEmpty()
            && out.root_game_id != out.game_id;
        if (out.game_id.isEmpty())
            out.game_id = out.root_game_id;
        return !out.name.isEmpty() || !out.game_id.isEmpty();
    };

    auto maybe_set_id = [&](const QString& id) {
        if (!o_id || id.isEmpty())
            return;
        // Prefer numeric GOG product ids for metadata API lookups.
        if (o_id->isEmpty() || (!looks_numeric_gog_id(*o_id) && looks_numeric_gog_id(id)))
            *o_id = id;
    };

    if (!preferred_id.isEmpty()) {
        for (const QFileInfo& finfo : info_files) {
            if (finfo.completeBaseName() == QLatin1String("goggame-") + preferred_id
                || finfo.fileName() == QLatin1String("goggame-") + preferred_id + QLatin1String(".info")) {
                ParsedInfo parsed;
                if (parse_info(finfo, parsed)) {
                    maybe_set_id(parsed.game_id);
                    if (!parsed.name.isEmpty())
                        return parsed.name;
                }
            }
        }
    }

    const QString install_abs = QDir(install_path).absolutePath();
    std::sort(info_files.begin(), info_files.end(), [&install_abs](const QFileInfo& a, const QFileInfo& b) {
        const bool a_root = QDir(a.absolutePath()).absolutePath() == install_abs;
        const bool b_root = QDir(b.absolutePath()).absolutePath() == install_abs;
        if (a_root != b_root)
            return a_root;
        return a.fileName() < b.fileName();
    });

    QString base_fallback_name;
    QString base_fallback_id;
    QString dlc_fallback_id;
    for (const QFileInfo& finfo : info_files) {
        ParsedInfo parsed;
        if (!parse_info(finfo, parsed))
            continue;

        if (!preferred_id.isEmpty() && parsed.game_id == preferred_id) {
            maybe_set_id(parsed.game_id);
            if (!parsed.name.isEmpty())
                return parsed.name;
        }

        if (!parsed.is_dlc) {
            if (base_fallback_name.isEmpty() && !parsed.name.isEmpty())
                base_fallback_name = parsed.name;
            if (base_fallback_id.isEmpty()
                || (!looks_numeric_gog_id(base_fallback_id) && looks_numeric_gog_id(parsed.game_id))) {
                base_fallback_id = parsed.game_id;
            }
        } else {
            // Keep DLC only for product-id fallback — never use the DLC title as
            // the base game's display name under gog:<rootGameId>.
            const QString preferred_dlc_id = !parsed.root_game_id.isEmpty()
                ? parsed.root_game_id
                : parsed.game_id;
            if (dlc_fallback_id.isEmpty()
                || (!looks_numeric_gog_id(dlc_fallback_id) && looks_numeric_gog_id(preferred_dlc_id))) {
                dlc_fallback_id = preferred_dlc_id;
            }
        }
    }

    if (!base_fallback_id.isEmpty())
        maybe_set_id(base_fallback_id);
    else if (!dlc_fallback_id.isEmpty())
        maybe_set_id(dlc_fallback_id);

    // Prefer a real base-game name; otherwise let the caller keep install folder / appName.
    return base_fallback_name;
}

QString build_heroic_launch_cmd(
    const QString& launch_prefix,
    const QString& config_root,
    const QString& app_name,
    const QString& runner = QStringLiteral("gog"))
{
    const QString encoded = QString::fromUtf8(QUrl::toPercentEncoding(app_name));
    // gui=false is honored by Heroic/Dark1HGL protocol handling even when a
    // second instance only forwards argv to an already-running Dark1HGL.
    const QString url = QLatin1String("heroic://launch/")
        % runner
        % QLatin1Char('/')
        % encoded
        % QLatin1String("?gui=false");

    // Nested AppImage→AppImage launches (Chiron AppImage starting Dark1HGL
    // AppImage) often fail FUSE mounts; extract-and-run avoids a silent no-op.
    const QStringList prefix_tokens = ::utils::tokenize_command(launch_prefix);
    bool helper_is_appimage = false;
    if (!prefix_tokens.isEmpty()) {
        const QString& exe_token = prefix_tokens.first();
        helper_is_appimage = is_appimage_path(exe_token);
        if (!helper_is_appimage && exe_token.contains(QLatin1Char('/'))) {
            const QString canonical = QFileInfo(exe_token).canonicalFilePath();
            if (!canonical.isEmpty())
                helper_is_appimage = is_appimage_path(canonical);
        }
    }
    QString cmd = launch_prefix;
    if (helper_is_appimage)
        cmd += QLatin1String(" --appimage-extract-and-run");

    // Pin Electron's userData directory to the exact config root whose
    // gog_store/installed.json Chiron read, so Dark1HGL/Heroic cannot look up
    // the game in a different userData dir and report it as "not installed".
    if (!config_root.isEmpty() && !is_flatpak_heroic_root(config_root)) {
        cmd += QChar(' ');
        cmd += ::utils::escape_command(QLatin1String("--user-data-dir=") % config_root);
    }

    cmd += QLatin1String(" --no-gui ");
    cmd += url;

    // Env sanitization is done in ProcessLauncher for the child process.
    return cmd;
}

QJsonArray read_installed_gog_array(const QString& installed_path)
{
    QFile installed_file(installed_path);
    if (!installed_file.open(QFile::ReadOnly | QFile::Text))
        return {};

    const QJsonDocument doc = QJsonDocument::fromJson(installed_file.readAll());
    if (doc.isObject())
        return doc.object().value(QLatin1String("installed")).toArray();
    if (doc.isArray())
        return doc.array();
    return {};
}

QString resolve_sideload_path(QString path, const QString& folder, const QString& root)
{
    path = normalize_install_path(path);
    if (path.isEmpty() || QFileInfo(path).isAbsolute())
        return path;
    if (!folder.isEmpty())
        return normalize_install_path(folder + QChar('/') + path);
    if (!root.isEmpty())
        return normalize_install_path(root + QChar('/') + path);
    return path;
}

void append_unique_path(QStringList& into, const QString& path)
{
    const QString cleaned = QDir::cleanPath(path);
    if (cleaned.isEmpty() || into.contains(cleaned))
        return;
    into.append(cleaned);
}

// Dark1HGL/Heroic cache remote covers under images-cache, named by the SHA-256
// of the exact URL string. appFolder is always <config>/heroic, while the
// library itself can live in a sibling userData folder such as Dark1HGL.
QStringList launcher_image_cache_dirs(const QString& preferred_root)
{
    QStringList dirs;
    const auto add_root = [&](const QString& root) {
        if (root.isEmpty())
            return;
        append_unique_path(dirs, root + QStringLiteral("/images-cache"));
        append_unique_path(dirs, QFileInfo(root).absolutePath() + QStringLiteral("/heroic/images-cache"));
    };
    add_root(preferred_root);
    for (const QString& root : heroic_config_roots())
        add_root(root);
    return dirs;
}

QString launcher_cached_image_uri(const QString& url, const QString& preferred_root)
{
    if (url.isEmpty())
        return {};
    const QByteArray digest = QCryptographicHash::hash(url.toUtf8(), QCryptographicHash::Sha256).toHex();
    const QString file_name = QString::fromLatin1(digest);
    for (const QString& dir : launcher_image_cache_dirs(preferred_root)) {
        const QFileInfo cached(dir + QChar('/') + file_name);
        if (cached.exists() && cached.isFile() && cached.size() > 0)
            return QUrl::fromLocalFile(cached.absoluteFilePath()).toString();
    }
    return {};
}

QString local_file_uri(const QString& path)
{
    if (path.isEmpty())
        return {};
    const QFileInfo info(path);
    if (!info.isAbsolute())
        return {};
    return QUrl::fromLocalFile(info.absoluteFilePath()).toString();
}

QString file_url_to_local_path(const QString& raw)
{
    const QUrl url(raw);
    QString local = url.toLocalFile();
    if (!local.isEmpty())
        return local;

    QString stripped = raw.trimmed();
    if (stripped.startsWith(QLatin1String("file:"), Qt::CaseInsensitive))
        stripped = stripped.mid(5);
    while (stripped.startsWith(QLatin1String("//")))
        stripped.remove(0, 1);
    return QUrl::fromPercentEncoding(stripped.toUtf8());
}

QString sideload_asset_uri(const QString& raw, const QString& folder, const QString& root)
{
    QString path = raw.trimmed();
    if (path.isEmpty())
        return {};
    if (path.startsWith(QLatin1String("//")))
        path = QStringLiteral("https:") + path;

    if (path.startsWith(QLatin1String("http://"), Qt::CaseInsensitive)
        || path.startsWith(QLatin1String("https://"), Qt::CaseInsensitive)) {
        const QString cached = launcher_cached_image_uri(path, root);
        return cached.isEmpty() ? path : cached;
    }

    if (path.startsWith(QLatin1String("file:"), Qt::CaseInsensitive))
        return local_file_uri(file_url_to_local_path(path));

    const QString resolved = resolve_sideload_path(path, folder, root);
    return local_file_uri(resolved);
}

bool launcher_art_source_usable(const QString& raw, const QString& folder, const QString& root)
{
    const QString uri = sideload_asset_uri(raw, folder, root);
    if (uri.isEmpty())
        return false;
    if (uri.startsWith(QLatin1String("http://"), Qt::CaseInsensitive)
        || uri.startsWith(QLatin1String("https://"), Qt::CaseInsensitive)) {
        return true;
    }
    const QUrl url(uri);
    if (!url.isLocalFile())
        return false;
    const QFileInfo info(url.toLocalFile());
    return info.exists() && info.isFile() && info.size() > 0;
}

QJsonObject read_json_object_file(const QString& path)
{
    QFile file(path);
    if (!file.open(QFile::ReadOnly | QFile::Text))
        return {};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    return doc.isObject() ? doc.object() : QJsonObject {};
}

QJsonObject load_launcher_game_overrides(const QString& root)
{
    // electron-store writes { "overrides": { "<appName>": { art_cover, art_square } } }.
    const QJsonObject store = read_json_object_file(root + QStringLiteral("/store/game-overrides.json"));
    const QJsonValue overrides = store.value(QLatin1String("overrides"));
    if (overrides.isObject())
        return overrides.toObject();
    return store;
}

QHash<QString, QJsonObject> load_launcher_gog_library(const QString& root)
{
    QHash<QString, QJsonObject> games;
    const QJsonObject store = read_json_object_file(root + QStringLiteral("/store_cache/gog_library.json"));
    QJsonArray list = store.value(QLatin1String("games")).toArray();
    if (list.isEmpty() && store.isEmpty()) {
        QFile file(root + QStringLiteral("/store_cache/gog_library.json"));
        if (file.open(QFile::ReadOnly | QFile::Text)) {
            const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
            if (doc.isArray())
                list = doc.array();
        }
    }
    for (const QJsonValue& value : list) {
        const QJsonObject game = value.toObject();
        const QString app_name = game.value(QLatin1String("app_name")).toString().trimmed();
        if (!app_name.isEmpty())
            games.insert(app_name, game);
    }
    return games;
}

void fill_launcher_art_from_gameinfo(GogEntry& entry, const QJsonObject& obj)
{
    const QJsonObject extra = obj.value(QLatin1String("extra")).toObject();
    if (entry.art_cover.isEmpty())
        entry.art_cover = obj.value(QLatin1String("art_cover")).toString().trimmed();
    if (entry.art_cover.isEmpty())
        entry.art_cover = extra.value(QLatin1String("cover")).toString().trimmed();
    if (entry.art_square.isEmpty())
        entry.art_square = obj.value(QLatin1String("art_square")).toString().trimmed();
    if (entry.art_logo.isEmpty())
        entry.art_logo = obj.value(QLatin1String("art_logo")).toString().trimmed();
    if (entry.art_logo.isEmpty())
        entry.art_logo = obj.value(QLatin1String("art_icon")).toString().trimmed();
    if (entry.art_background.isEmpty())
        entry.art_background = obj.value(QLatin1String("art_background")).toString().trimmed();
    if (entry.art_background.isEmpty())
        entry.art_background = extra.value(QLatin1String("background")).toString().trimmed();
}

void apply_launcher_art_overrides(
    GogEntry& entry,
    const QJsonObject& overrides,
    const QString& app_name,
    const QString& root)
{
    if (app_name.isEmpty() || overrides.isEmpty())
        return;
    const QJsonObject override = overrides.value(app_name).toObject();
    if (override.isEmpty())
        return;

    // Dark1HGL shows overrides?.art_cover || art_cover. Keep the library art when
    // the override points at a local file that is no longer there.
    const QString cover = override.value(QLatin1String("art_cover")).toString().trimmed();
    if (launcher_art_source_usable(cover, entry.install_dir, root))
        entry.art_cover = cover;
    const QString square = override.value(QLatin1String("art_square")).toString().trimmed();
    if (launcher_art_source_usable(square, entry.install_dir, root))
        entry.art_square = square;
}

QJsonArray read_sideload_games(const QString& library_path)
{
    QFile library_file(library_path);
    if (!library_file.open(QFile::ReadOnly | QFile::Text))
        return {};

    const QJsonDocument doc = QJsonDocument::fromJson(library_file.readAll());
    if (doc.isObject())
        return doc.object().value(QLatin1String("games")).toArray();
    if (doc.isArray())
        return doc.array();
    return {};
}

void append_unique_trimmed(QStringList& into, const QString& value)
{
    const QString trimmed = value.trimmed();
    if (trimmed.isEmpty() || into.contains(trimmed))
        return;
    into.append(trimmed);
}

void append_unique_list(QStringList& into, const QStringList& values)
{
    for (const QString& value : values)
        append_unique_trimmed(into, value);
}

QStringList split_name_list(const QString& raw)
{
    QStringList out;
    const QStringList parts = raw.split(QRegularExpression(QStringLiteral("[,;/|]")), Qt::SkipEmptyParts);
    for (const QString& part : parts)
        append_unique_trimmed(out, part);
    return out;
}

QStringList string_list_from_json(const QJsonValue& value)
{
    QStringList out;
    if (value.isArray()) {
        for (const QJsonValue& entry : value.toArray()) {
            if (entry.isString())
                append_unique_trimmed(out, entry.toString());
            else if (entry.isObject()) {
                const QJsonObject obj = entry.toObject();
                const QString name = obj.value(QLatin1String("name")).toString();
                if (!name.isEmpty())
                    append_unique_trimmed(out, name);
                else
                    append_unique_trimmed(out, obj.value(QLatin1String("*")).toString());
            }
        }
        return out;
    }
    if (value.isString())
        return split_name_list(value.toString());
    return out;
}

// Match Heroic/Dark1HGL removeSpecialcharacters() so wiki cache keys line up.
QString heroic_wiki_title_key(QString title)
{
    static const QRegularExpression specials(
        QStringLiteral(R"([:|/|*|?|<|>|\\|&|{|}|%|$|@|`|!|™|+|'|"|®])"));
    return title.replace(specials, QString());
}

QDate parse_heroic_release_date(QString raw)
{
    raw = raw.trimmed();
    if (raw.isEmpty())
        return {};

    // "Windows: 15 May 2018" / "PC: May 15, 2018"
    const int colon = raw.indexOf(QLatin1Char(':'));
    if (colon >= 0 && colon + 1 < raw.size())
        raw = raw.mid(colon + 1).trimmed();

    QDate date = QDate::fromString(raw, Qt::ISODate);
    if (date.isValid())
        return date;

    const QStringList formats = {
        QStringLiteral("yyyy-MM-dd"),
        QStringLiteral("dd MMM yyyy"),
        QStringLiteral("d MMM yyyy"),
        QStringLiteral("MMMM d, yyyy"),
        QStringLiteral("MMM d, yyyy"),
        QStringLiteral("d MMMM yyyy"),
        QStringLiteral("MMMM d yyyy"),
        QStringLiteral("yyyy"),
    };
    const QLocale english(QLocale::English);
    for (const QString& format : formats) {
        date = english.toDate(raw, format);
        if (date.isValid())
            return date;
        date = QDate::fromString(raw, format);
        if (date.isValid())
            return date;
    }
    return {};
}

float parse_heroic_rating(const QJsonValue& value)
{
    bool ok = false;
    double score = 0.0;
    if (value.isDouble()) {
        score = value.toDouble();
        ok = true;
    } else if (value.isString()) {
        QString raw = value.toString().trimmed();
        if (raw.endsWith(QLatin1Char('%')))
            raw.chop(1);
        score = raw.toDouble(&ok);
    }
    if (!ok || score <= 0.0)
        return 0.f;
    if (score > 1.0 && score <= 10.0)
        score /= 10.0;
    else if (score > 10.0)
        score /= 100.0;
    return static_cast<float>(qBound(0.0, score, 1.0));
}

void fill_entry_metadata_from_gameinfo(GogEntry& entry, const QJsonObject& obj, const QString& root)
{
    entry.config_root = root;

    const QJsonObject extra = obj.value(QLatin1String("extra")).toObject();
    const QJsonObject about = extra.value(QLatin1String("about")).toObject();

    QString description = obj.value(QLatin1String("description")).toString().trimmed();
    if (description.isEmpty())
        description = about.value(QLatin1String("description")).toString().trimmed();
    if (!description.isEmpty())
        entry.description = providers::html_to_plain_text(description);

    QString summary = about.value(QLatin1String("shortDescription")).toString().trimmed();
    if (summary.isEmpty())
        summary = obj.value(QLatin1String("summary")).toString().trimmed();
    if (!summary.isEmpty())
        entry.summary = providers::html_to_plain_text(summary);
    else if (!entry.description.isEmpty())
        entry.summary = entry.description.section(QChar('\n'), 0, 0).trimmed();

    if (entry.developer.isEmpty())
        entry.developer = obj.value(QLatin1String("developer")).toString().trimmed();
    if (entry.publisher.isEmpty())
        entry.publisher = obj.value(QLatin1String("publisher")).toString().trimmed();

    append_unique_list(entry.genres, string_list_from_json(extra.value(QLatin1String("genres"))));
    append_unique_list(entry.genres, string_list_from_json(obj.value(QLatin1String("genres"))));

    if (!entry.release_date.isValid()) {
        QDate release = parse_heroic_release_date(extra.value(QLatin1String("releaseDate")).toString());
        if (!release.isValid())
            release = parse_heroic_release_date(obj.value(QLatin1String("release_date")).toString());
        if (!release.isValid())
            release = parse_heroic_release_date(obj.value(QLatin1String("releaseDate")).toString());
        if (release.isValid())
            entry.release_date = release;
    }

    if (entry.rating <= 0.f) {
        float rating = parse_heroic_rating(extra.value(QLatin1String("score")));
        if (rating <= 0.f)
            rating = parse_heroic_rating(obj.value(QLatin1String("rating")));
        if (rating > 0.f)
            entry.rating = rating;
    }

    if (entry.art_cover.isEmpty())
        entry.art_cover = obj.value(QLatin1String("art_cover")).toString().trimmed();
    if (entry.art_cover.isEmpty())
        entry.art_cover = extra.value(QLatin1String("cover")).toString().trimmed();
    if (entry.art_square.isEmpty())
        entry.art_square = obj.value(QLatin1String("art_square")).toString().trimmed();
    if (entry.art_logo.isEmpty())
        entry.art_logo = obj.value(QLatin1String("art_logo")).toString().trimmed();
    if (entry.art_background.isEmpty())
        entry.art_background = obj.value(QLatin1String("art_background")).toString().trimmed();
    if (entry.art_background.isEmpty())
        entry.art_background = extra.value(QLatin1String("background")).toString().trimmed();

    const QJsonArray shots = extra.value(QLatin1String("screenshots")).toArray();
    for (const QJsonValue& shot_val : shots) {
        QString url;
        if (shot_val.isString())
            url = shot_val.toString().trimmed();
        else if (shot_val.isObject())
            url = shot_val.toObject().value(QLatin1String("full")).toString().trimmed();
        append_unique_trimmed(entry.screenshots, url);
    }
}

QJsonObject load_heroic_wiki_cache(const QString& root)
{
    // Heroic and Dark1HGL both keep wiki extras under store_cache/wikigameinfo.json.
    const QString path = root + QStringLiteral("/store_cache/wikigameinfo.json");
    QFile file(path);
    if (!file.open(QFile::ReadOnly | QFile::Text))
        return {};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    return doc.isObject() ? doc.object() : QJsonObject {};
}

void enrich_entry_from_wiki_cache(GogEntry& entry, const QJsonObject& wiki_cache)
{
    if (wiki_cache.isEmpty() || entry.name.isEmpty())
        return;

    const QStringList keys = {
        heroic_wiki_title_key(entry.name),
        entry.name,
    };
    QJsonObject wiki;
    for (const QString& key : keys) {
        if (key.isEmpty())
            continue;
        const QJsonValue value = wiki_cache.value(key);
        if (value.isObject()) {
            wiki = value.toObject();
            break;
        }
    }
    if (wiki.isEmpty())
        return;

    const QJsonObject pcgw = wiki.value(QLatin1String("pcgamingwiki")).toObject();
    if (!pcgw.isEmpty()) {
        append_unique_list(entry.genres, string_list_from_json(pcgw.value(QLatin1String("genres"))));
        if (!entry.release_date.isValid()) {
            for (const QJsonValue& date_val : pcgw.value(QLatin1String("releaseDate")).toArray()) {
                const QDate date = parse_heroic_release_date(date_val.toString());
                if (date.isValid()) {
                    entry.release_date = date;
                    break;
                }
            }
        }
        if (entry.art_cover.isEmpty())
            entry.art_cover = pcgw.value(QLatin1String("cover")).toString().trimmed();
    }

    const QJsonObject scores = wiki.value(QLatin1String("scores")).toObject();
    if (entry.rating <= 0.f && !scores.isEmpty()) {
        for (const QString& key : { QStringLiteral("metacritic"), QStringLiteral("opencritic") }) {
            const float rating = parse_heroic_rating(
                scores.value(key).toObject().value(QLatin1String("score")));
            if (rating > 0.f) {
                entry.rating = rating;
                break;
            }
        }
    }
}

void absorb_sideload_metadata(GogEntry& into, const GogEntry& from)
{
    if (into.summary.isEmpty() && !from.summary.isEmpty())
        into.summary = from.summary;
    if (into.description.isEmpty() && !from.description.isEmpty())
        into.description = from.description;
    if (into.developer.isEmpty() && !from.developer.isEmpty())
        into.developer = from.developer;
    if (into.publisher.isEmpty() && !from.publisher.isEmpty())
        into.publisher = from.publisher;
    if (!into.release_date.isValid() && from.release_date.isValid())
        into.release_date = from.release_date;
    if (into.rating <= 0.f && from.rating > 0.f)
        into.rating = from.rating;
    if (into.art_cover.isEmpty() && !from.art_cover.isEmpty())
        into.art_cover = from.art_cover;
    if (into.art_square.isEmpty() && !from.art_square.isEmpty())
        into.art_square = from.art_square;
    if (into.art_logo.isEmpty() && !from.art_logo.isEmpty())
        into.art_logo = from.art_logo;
    if (into.art_background.isEmpty() && !from.art_background.isEmpty())
        into.art_background = from.art_background;
    if (into.config_root.isEmpty() && !from.config_root.isEmpty())
        into.config_root = from.config_root;
    if (into.launcher_app_name.isEmpty() && !from.launcher_app_name.isEmpty())
        into.launcher_app_name = from.launcher_app_name;
    append_unique_list(into.genres, from.genres);
    append_unique_list(into.screenshots, from.screenshots);
}

void apply_launcher_metadata_to_game(model::Game& game, const GogEntry& entry)
{
    if (!entry.summary.isEmpty() && game.summary().isEmpty())
        game.setSummary(entry.summary);
    if (!entry.description.isEmpty() && game.description().isEmpty())
        game.setDescription(entry.description);
    if (entry.release_date.isValid() && !game.releaseDate().isValid())
        game.setReleaseDate(entry.release_date);
    if (entry.rating > 0.f && game.rating() <= 0.f)
        game.setRating(entry.rating);

    for (const QString& developer : split_name_list(entry.developer))
        append_unique_trimmed(game.developerList(), developer);
    for (const QString& publisher : split_name_list(entry.publisher))
        append_unique_trimmed(game.publisherList(), publisher);
    append_unique_list(game.genreList(), entry.genres);

    model::Assets& assets = game.assetsMut();
    const QString root = entry.config_root;
    const QString folder = entry.install_dir;
    const auto add_asset = [&](AssetType type, const QString& raw) {
        const QString uri = sideload_asset_uri(raw, folder, root);
        if (!uri.isEmpty())
            assets.add_uri(type, uri);
    };

    add_asset(AssetType::BOX_FRONT, entry.art_cover);
    add_asset(AssetType::UI_TILE, entry.art_square);
    add_asset(AssetType::UI_STEAMGRID, entry.art_square);
    if (entry.art_cover.isEmpty())
        add_asset(AssetType::BOX_FRONT, entry.art_square);
    add_asset(AssetType::LOGO, entry.art_logo);
    add_asset(AssetType::BACKGROUND, entry.art_background);
    for (const QString& shot : entry.screenshots)
        add_asset(AssetType::SCREENSHOT, shot);
}

void append_heroic_entries(
    std::vector<GogEntry>& entries,
    const HashMap<QString, std::vector<QString>>& options,
    const QString& log_tag)
{
    const HeroicLaunchers launchers = find_heroic_launchers(options, log_tag);

    const QStringList roots = heroic_config_roots();
    bool dark1hgl_root_has_games = false;
    for (const QString& root : roots) {
        if (!is_dark1hgl_config_root(root))
            continue;
        if (!read_installed_gog_array(root + QStringLiteral("/gog_store/installed.json")).isEmpty()) {
            dark1hgl_root_has_games = true;
            break;
        }
    }

    QSet<QString> seen_keys;

    for (const QString& root : roots) {
        const QString installed_path = root + QStringLiteral("/gog_store/installed.json");
        const QJsonArray installed = read_installed_gog_array(installed_path);
        const QString sideload_path = root + QStringLiteral("/sideload_apps/library.json");
        const QJsonArray sideloads = read_sideload_games(sideload_path);
        if (installed.isEmpty() && sideloads.isEmpty())
            continue;

        const QJsonObject game_overrides = load_launcher_game_overrides(root);
        const QHash<QString, QJsonObject> gog_library = installed.isEmpty()
            ? QHash<QString, QJsonObject> {}
            : load_launcher_gog_library(root);

        QString launch_prefix = launch_prefix_for_root(launchers, root, dark1hgl_root_has_games, log_tag);
        if (launch_prefix.isEmpty()) {
            // Keep the library even when the helper binary is missing. The
            // configured executable path is still the one Chiron should list.
            // Launch uses the helper name and fails until that helper is present.
            if (is_flatpak_heroic_root(root)) {
                launch_prefix = QStringLiteral("flatpak run ") % HEROIC_FLATPAK_PKG;
                Log::warning(log_tag, LOGMSG(
                    "Found Flatpak Heroic games under `%1`, but the host `flatpak` CLI "
                    "is missing. Importing those titles; launch needs Flatpak.")
                    .arg(root));
            } else if (is_dark1hgl_config_root(root)) {
                launch_prefix = QStringLiteral("dark1hgl");
                Log::warning(log_tag, LOGMSG(
                    "Found Dark1HGL games under `%1`, but no Dark1HGL helper was detected. "
                    "Importing those titles; launch needs Dark1HGL.")
                    .arg(root));
            } else {
                launch_prefix = QStringLiteral("heroic");
                Log::warning(log_tag, LOGMSG(
                    "Found Heroic games under `%1`, but no Heroic helper was detected. "
                    "Importing those titles; launch needs Heroic.")
                    .arg(root));
            }
        }

        if (!installed.isEmpty() && !QFileInfo::exists(root + QStringLiteral("/gog_store/config.json"))) {
            Log::warning(log_tag, LOGMSG(
                "Found GOG installs in `%1`, but `%2/gog_store/config.json` is missing. "
                "Log in to GOG inside Dark1HGL/Heroic so it loads its installed GOG games.")
                .arg(installed_path, root));
        }

        int added_from_root = 0;

        for (const QJsonValue& value : installed) {
            const QJsonObject obj = value.toObject();
            if (obj.isEmpty())
                continue;
            if (json_truthy(obj.value(QLatin1String("is_dlc"))))
                continue;

            const QString app_name = obj.value(QLatin1String("appName")).toString();
            QString install_path = normalize_install_path(obj.value(QLatin1String("install_path")).toString());
            if (app_name.isEmpty() || install_path.isEmpty())
                continue;

            const QString dedupe_key = app_name % QChar('|') % install_path;
            if (seen_keys.contains(dedupe_key))
                continue;
            seen_keys.insert(dedupe_key);

            const bool path_missing = !QFileInfo::exists(install_path);
            if (path_missing) {
                Log::warning(log_tag, LOGMSG(
                    "Heroic GOG install for `%1` is missing at `%2` (drive unmounted?). "
                    "Keeping the entry; launch may fail until the path is available.")
                    .arg(app_name, install_path));
            }

            QString id = app_name;
            QString name;
            if (!path_missing)
                name = read_goggame_info_name(install_path, app_name, &id);
            if (name.isEmpty())
                name = QFileInfo(install_path).fileName();
            if (name.isEmpty())
                name = app_name;

            // Keep a per-game identity even when the install path is missing so
            // SearchContext does not collapse every unmounted title onto one filepath.
            QString exe = install_path;
            const QString relative_exe = normalize_install_path(obj.value(QLatin1String("executable")).toString());
            if (!path_missing && !relative_exe.isEmpty()) {
                const QString candidate = QFileInfo(relative_exe).isAbsolute()
                    ? relative_exe
                    : (install_path + QChar('/') + relative_exe);
                if (QFileInfo::exists(candidate))
                    exe = candidate;
            }

            // Workdir is for starting Dark1HGL itself, not the Windows/Proton
            // game tree — Proton prefixes stay inside Dark1HGL/gogdl.
            GogEntry entry {
                std::move(id),
                std::move(name),
                std::move(exe),
                build_heroic_launch_cmd(launch_prefix, root, app_name),
                paths::homePath(),
                std::move(install_path),
            };
            entry.config_root = root;
            entry.launcher_app_name = app_name;
            const auto library_it = gog_library.constFind(app_name);
            if (library_it != gog_library.cend())
                fill_launcher_art_from_gameinfo(entry, library_it.value());
            apply_launcher_art_overrides(entry, game_overrides, app_name, root);
            entries.emplace_back(std::move(entry));
            added_from_root++;
        }

        int added_sideloads = 0;
        // Same GameInfo shape for Heroic and Dark1HGL sideload libraries.
        const QJsonObject wiki_cache = sideloads.isEmpty()
            ? QJsonObject {}
            : load_heroic_wiki_cache(root);
        for (const QJsonValue& value : sideloads) {
            const QJsonObject obj = value.toObject();
            if (obj.isEmpty())
                continue;

            const QString runner = obj.value(QLatin1String("runner")).toString().trimmed();
            if (!runner.isEmpty() && runner.compare(QLatin1String("sideload"), Qt::CaseInsensitive) != 0)
                continue;

            const QJsonValue installed_flag = obj.value(QLatin1String("is_installed"));
            if (!installed_flag.isUndefined() && !installed_flag.isNull() && !json_truthy(installed_flag))
                continue;

            const QJsonObject install = obj.value(QLatin1String("install")).toObject();
            if (json_truthy(obj.value(QLatin1String("is_dlc")))
                || json_truthy(install.value(QLatin1String("is_dlc")))) {
                continue;
            }

            const QString app_name = obj.value(QLatin1String("app_name")).toString().trimmed();
            if (app_name.isEmpty())
                continue;

            QString folder = normalize_install_path(obj.value(QLatin1String("folder_name")).toString());
            if (folder.isEmpty())
                folder = normalize_install_path(install.value(QLatin1String("install_path")).toString());

            // Heroic/Dark1HGL already points at the executable. Chiron reads that
            // path and uses the executable's folder. Do not invent a folder under
            // the launcher config directory.
            QString exe = normalize_install_path(install.value(QLatin1String("executable")).toString());
            if (!exe.isEmpty()
                && !QFileInfo(exe).isAbsolute()
                && !folder.isEmpty()
                && QFileInfo(folder).isAbsolute()) {
                exe = normalize_install_path(folder + QChar('/') + exe);
            }

            const QString browser_url = obj.value(QLatin1String("browserUrl")).toString().trimmed();
            const QString launch_url = obj.value(QLatin1String("launchUrl")).toString().trimmed();
            const bool helper_can_launch = !browser_url.isEmpty() || !launch_url.isEmpty();
            if (exe.isEmpty() && !helper_can_launch && folder.isEmpty())
                continue;
            if (exe.isEmpty() && !folder.isEmpty())
                exe = folder;
            if (exe.isEmpty() && !helper_can_launch)
                continue;

            // Keep the library entry when the executable is on an unmounted drive,
            // matching Heroic GOG installs. The URI stays stable so favorites and
            // play time survive until the drive comes back.
            // A launch URL does not hide a missing local executable.
            // A relative path is not checked against the process working directory.
            const bool has_local_exe = !exe.isEmpty() && QFileInfo(exe).isAbsolute();
            const bool path_missing = has_local_exe && !QFileInfo::exists(exe);
            if (path_missing) {
                Log::warning(log_tag, LOGMSG(
                    "Sideloaded game `%1` is missing at `%2` (drive unmounted?). "
                    "Keeping the entry; launch may fail until the path is available.")
                    .arg(app_name, exe));
            }

            const QString dedupe_key = QLatin1String("sideload|") % app_name % QChar('|') % exe;
            if (seen_keys.contains(dedupe_key))
                continue;
            seen_keys.insert(dedupe_key);

            QString name = obj.value(QLatin1String("title")).toString().trimmed();
            if (name.isEmpty())
                name = QFileInfo(exe).completeBaseName();
            if (name.isEmpty())
                name = app_name;

            const QString install_dir = sideload_folder_for_exe(exe, folder);
            // A launch URL can have no local path. Keep the entry launchable
            // without treating the launcher config directory as the game folder.
            if (exe.isEmpty() && helper_can_launch)
                exe = app_name;

            GogEntry entry {
                QLatin1String("sideload-") % app_name,
                std::move(name),
                exe,
                build_heroic_launch_cmd(launch_prefix, root, app_name, QStringLiteral("sideload")),
                paths::homePath(),
                std::move(install_dir),
            };
            entry.sideload = true;
            entry.launcher_app_name = app_name;
            fill_entry_metadata_from_gameinfo(entry, obj, root);
            enrich_entry_from_wiki_cache(entry, wiki_cache);
            apply_launcher_art_overrides(entry, game_overrides, app_name, root);
            entries.emplace_back(std::move(entry));
            added_sideloads++;
        }

        if (!installed.isEmpty() || added_from_root > 0) {
            Log::info(log_tag, LOGMSG("Imported %1 GOG game(s) from `%2` via `%3` (userData `%4`)")
                .arg(QString::number(added_from_root), installed_path, launch_prefix, root));
        }
        if (added_sideloads > 0) {
            Log::info(log_tag, LOGMSG("Imported %1 sideloaded game(s) from `%2` via `%3` (userData `%4`)")
                .arg(QString::number(added_sideloads), sideload_path, launch_prefix, root));
        }
    }
}

void collapse_sideload_entries(
    std::vector<GogEntry>& entries,
    std::vector<SideloadHistoryAlias>& history_aliases)
{
    // One library game per sideload id. Dark1HGL is scanned first, so it keeps
    // the launch unless its copy is missing and a later profile copy is present.
    HashMap<QString, size_t> index;
    std::vector<GogEntry> out;
    std::vector<SideloadPathKeys> out_keys;
    out.reserve(entries.size());
    out_keys.reserve(entries.size());
    for (GogEntry& entry : entries) {
        if (!entry.sideload || entry.id.isEmpty()) {
            out.emplace_back(std::move(entry));
            out_keys.emplace_back();
            continue;
        }
        const auto it = index.find(entry.id);
        if (it == index.end()) {
            index.emplace(entry.id, out.size());
            SideloadPathKeys path_keys;
            add_sideload_path_keys(path_keys, entry);
            out.emplace_back(std::move(entry));
            out_keys.emplace_back(std::move(path_keys));
            continue;
        }
        GogEntry& existing = out[it->second];
        SideloadPathKeys incoming_keys;
        add_sideload_path_keys(incoming_keys, entry);
        // A shared sideload id is one library row. If the two launchers point
        // that id at different executables, keep the chosen copy's path only.
        // The other path must not swallow a separate game that uses it.
        const bool same_path = sideload_keys_overlap(out_keys[it->second], incoming_keys)
            || (out_keys[it->second].exe_keys.isEmpty() && incoming_keys.exe_keys.isEmpty());
        const bool entry_ok = QFileInfo(entry.exe).isAbsolute() && QFileInfo::exists(entry.exe);
        const bool existing_ok = QFileInfo(existing.exe).isAbsolute() && QFileInfo::exists(existing.exe);
        if (entry_ok && !existing_ok) {
            // Keep whichever launcher still has a usable path, but pull in any
            // richer Heroic/Dark1HGL metadata from the discarded copy.
            absorb_sideload_metadata(entry, existing);
            existing = std::move(entry);
            if (same_path)
                absorb_sideload_path_keys(out_keys[it->second], incoming_keys);
            else
                out_keys[it->second] = std::move(incoming_keys);
        } else {
            absorb_sideload_metadata(existing, entry);
            if (same_path)
                absorb_sideload_path_keys(out_keys[it->second], incoming_keys);
        }
    }

    // The same hand-imported game can be added twice, or once in each launcher,
    // under different sideload ids. Keep one copy when both records were given
    // the same executable path, and remember the dropped id.
    // A directory launch path does not match a different executable inside it.
    std::vector<GogEntry> merged;
    std::vector<SideloadPathKeys> merged_keys;
    merged.reserve(out.size());
    merged_keys.reserve(out.size());
    for (size_t i = 0; i < out.size(); ++i) {
        GogEntry& entry = out[i];
        if (!entry.sideload) {
            merged.emplace_back(std::move(entry));
            merged_keys.emplace_back();
            continue;
        }
        size_t match = merged.size();
        for (size_t j = 0; j < merged.size(); ++j) {
            if (merged[j].sideload && sideload_keys_overlap(out_keys[i], merged_keys[j])) {
                match = j;
                break;
            }
        }
        if (match == merged.size()) {
            merged.emplace_back(std::move(entry));
            merged_keys.emplace_back(std::move(out_keys[i]));
            continue;
        }
        GogEntry& existing = merged[match];
        const bool entry_ok = QFileInfo(entry.exe).isAbsolute() && QFileInfo::exists(entry.exe);
        const bool existing_ok = QFileInfo(existing.exe).isAbsolute() && QFileInfo::exists(existing.exe);
        if (entry_ok && !existing_ok) {
            remember_sideload_alias(history_aliases, existing, entry);
            absorb_sideload_metadata(entry, existing);
            existing = std::move(entry);
        } else {
            remember_sideload_alias(history_aliases, entry, existing);
            absorb_sideload_metadata(existing, entry);
        }
        absorb_sideload_path_keys(merged_keys[match], out_keys[i]);
    }
    entries = std::move(merged);
}

bool sideload_matches_gog_dir(const GogEntry& sideload, const QString& gog_dir)
{
    if (gog_dir.isEmpty())
        return false;
    // Drop the sideload only when the executable configured on that Heroic
    // record is this GOG install. A matching folder_name alone can belong to a
    // different game.
    const QString exe_key = canonical_file_key(sideload.exe);
    return path_is_inside_dir(exe_key, gog_dir);
}

void drop_sideloads_already_listed(
    std::vector<GogEntry>& entries,
    std::vector<SideloadHistoryAlias>& history_aliases)
{
    // A sideload of a folder Chiron already lists as a GOG install is the same
    // game. Keep the native or Heroic GOG entry and drop the duplicate sideload.
    // Remember the sideload URI so favorites and play time stay on the kept game.
    struct KeptGog {
        QString dir_key;
        QString id;
        QString exe;
        QString install_dir;
    };
    std::vector<KeptGog> kept;
    for (const GogEntry& entry : entries) {
        if (entry.sideload || entry.install_dir.isEmpty())
            continue;
        const QString key = canonical_dir_key(entry.install_dir);
        if (!key.isEmpty())
            kept.push_back({ key, entry.id, entry.exe, entry.install_dir });
    }

    // Keep launcher art from the dropped sideload when the GOG entry has none.
    for (const GogEntry& entry : entries) {
        if (!entry.sideload)
            continue;
        for (GogEntry& gog : entries) {
            if (gog.sideload || gog.install_dir.isEmpty())
                continue;
            if (!sideload_matches_gog_dir(entry, canonical_dir_key(gog.install_dir)))
                continue;
            absorb_sideload_metadata(gog, entry);
        }
    }

    entries.erase(std::remove_if(entries.begin(), entries.end(), [&](const GogEntry& entry) {
        if (!entry.sideload)
            return false;
        for (const KeptGog& gog : kept) {
            if (!sideload_matches_gog_dir(entry, gog.dir_key))
                continue;
            if (!entry.id.isEmpty()) {
                history_aliases.push_back({
                    QLatin1String("gog:") % entry.id,
                    gog.id,
                    gog.exe,
                    gog.install_dir,
                });
            }
            return true;
        }
        return false;
    }), entries.end());
}

void retarget_sideload_history_aliases(
    const std::vector<GogEntry>& entries,
    std::vector<SideloadHistoryAlias>& history_aliases)
{
    // A collapsed sideload may later be dropped in favor of a GOG install, and
    // GOG dedupe can replace that install with another copy of the same folder.
    for (SideloadHistoryAlias& alias : history_aliases) {
        const GogEntry* kept = nullptr;
        for (const GogEntry& entry : entries) {
            if (!alias.kept_id.isEmpty() && entry.id == alias.kept_id) {
                kept = &entry;
                break;
            }
        }
        if (!kept) {
            const QString alias_dir = canonical_dir_key(alias.kept_install_dir);
            const QString alias_exe = canonical_file_key(alias.kept_exe);
            for (const GogEntry& entry : entries) {
                const QString dir_key = canonical_dir_key(entry.install_dir);
                const bool same_dir = !alias_dir.isEmpty() && dir_key == alias_dir;
                const bool same_exe = !alias_exe.isEmpty()
                    && canonical_file_key(entry.exe) == alias_exe;
                const bool exe_inside = !entry.sideload
                    && !dir_key.isEmpty()
                    && !alias_exe.isEmpty()
                    && (alias_exe == dir_key || alias_exe.startsWith(dir_key + QLatin1Char('/')));
                if (!same_dir && !same_exe && !exe_inside)
                    continue;
                if (!kept || (!entry.sideload && kept->sideload))
                    kept = &entry;
                if (kept && !kept->sideload)
                    break;
            }
        }
        if (!kept)
            continue;
        alias.kept_id = kept->id;
        alias.kept_exe = kept->exe;
        alias.kept_install_dir = kept->install_dir;
    }
}

void dedupe_entries_by_gog_id(std::vector<GogEntry>& entries)
{
    // If a native Linux start.sh install had neither gameinfo nor goggame-*.info,
    // inherit the GOG product ID from a Heroic entry pointing at the same install_dir
    // so both deduplicate cleanly and native start.sh still wins.
    HashMap<QString, std::pair<QString, QString>> heroic_by_dir;
    for (const GogEntry& entry : entries) {
        if (entry.sideload || !is_heroic_launch(entry.launch_cmd) || entry.id.isEmpty() || entry.install_dir.isEmpty())
            continue;
        const QString key = canonical_dir_key(entry.install_dir);
        if (!key.isEmpty())
            heroic_by_dir.emplace(key, std::make_pair(entry.id, entry.name));
    }
    for (GogEntry& entry : entries) {
        if (is_heroic_launch(entry.launch_cmd) || entry.install_dir.isEmpty())
            continue;
        const QString key = canonical_dir_key(entry.install_dir);
        const auto it = heroic_by_dir.find(key);
        if (it == heroic_by_dir.cend())
            continue;

        const QString& heroic_id = it->second.first;
        // Adopt Heroic's id when native has none, or when native's id is a worse
        // non-numeric label for the same install tree (so gog: URIs merge).
        if (entry.id.isEmpty()
            || (entry.id != heroic_id
                && looks_numeric_gog_id(heroic_id)
                && !looks_numeric_gog_id(entry.id))) {
            entry.id = heroic_id;
        }
        if ((entry.name.isEmpty() || entry.name == QFileInfo(entry.install_dir).fileName())
            && !it->second.second.isEmpty()) {
            entry.name = it->second.second;
        }
    }

    // Dedupe by GOG id *and* install dir so two usable copies of the same
    // product (e.g. SSD + HDD) both survive. Same-dir native/Heroic pairs still
    // collapse, preferring a launch whose install actually exists.
    HashMap<QString, size_t> id_dir_index;
    QSet<QString> seen_idless_dirs;
    std::vector<GogEntry> out;
    out.reserve(entries.size());

    auto entry_usable = [](const GogEntry& entry) -> bool {
        // For Heroic, `exe` is the install path or game binary — not the fallback workdir.
        return QFileInfo::exists(entry.exe);
    };
    auto merge_key = [](const GogEntry& entry) -> QString {
        const QString dir_key = canonical_dir_key(entry.install_dir);
        return entry.id % QChar('\0') % dir_key;
    };

    for (GogEntry& entry : entries) {
        if (entry.id.isEmpty()) {
            const QString dir_key = canonical_dir_key(entry.install_dir);
            if (!dir_key.isEmpty()) {
                if (seen_idless_dirs.contains(dir_key))
                    continue;
                seen_idless_dirs.insert(dir_key);
            }
            out.emplace_back(std::move(entry));
            continue;
        }

        const QString key = merge_key(entry);
        const auto it = id_dir_index.find(key);
        if (it == id_dir_index.end()) {
            id_dir_index.emplace(key, out.size());
            out.emplace_back(std::move(entry));
            continue;
        }

        GogEntry& existing = out[it->second];
        const bool entry_ok = entry_usable(entry);
        const bool existing_ok = entry_usable(existing);
        const bool entry_heroic = is_heroic_launch(entry.launch_cmd);
        const bool existing_heroic = is_heroic_launch(existing.launch_cmd);

        // Replace missing/broken with a usable sibling.
        if (entry_ok && !existing_ok) {
            absorb_sideload_metadata(entry, existing);
            existing = std::move(entry);
            continue;
        }
        if (!entry_ok) {
            absorb_sideload_metadata(existing, entry);
            continue;
        }

        // Both usable: keep native Linux start.sh over Heroic/Proton.
        if (!entry_heroic && existing_heroic) {
            absorb_sideload_metadata(entry, existing);
            existing = std::move(entry);
        } else {
            absorb_sideload_metadata(existing, entry);
        }
    }

    entries = std::move(out);
}
#endif // Q_OS_LINUX

std::vector<GogEntry> find_game_entries(
    const HashMap<QString, std::vector<QString>>& options,
    const QString& log_tag,
    std::vector<SideloadHistoryAlias>* history_aliases = nullptr)
{
    std::vector<GogEntry> entries;

#ifdef Q_OS_WIN
    Q_UNUSED(options);
    Q_UNUSED(log_tag);

    QSettings reg_base(QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\Wow6432Node\\GOG.com\\Games"),
                       QSettings::NativeFormat);

    const QStringList reg_games = reg_base.childGroups();
    for (const QString& reg_game : reg_games) {
        reg_base.beginGroup(reg_game);

        entries.emplace_back(
            reg_base.value(QStringLiteral("gameID")).toString(),
            reg_base.value(QStringLiteral("gameName")).toString(),
            reg_base.value(QStringLiteral("exe")).toString(),
            ::utils::escape_command(reg_base.value(QStringLiteral("launchCommand")).toString()),
            reg_base.value(QStringLiteral("workingDir")).toString()
        );

        reg_base.endGroup();
    }
#endif

#ifdef Q_OS_LINUX
    const std::vector<QString> directories = [&options]{
        std::vector<QString> out {
            paths::homePath() + QStringLiteral("/GOG Games"),
        };
        const auto directories_it = options.find(QLatin1String("directories"));
        if (directories_it != options.cend()) {
            for (const QString& raw_dir : directories_it->second) {
                const QString expanded = providers::expand_home_path(raw_dir);
                if (!expanded.isEmpty())
                    out.push_back(expanded);
            }
        }

        return out;
    }();

    constexpr auto dir_filters = QDir::Dirs | QDir::NoDotAndDotDot;
    constexpr auto dir_flags = QDirIterator::FollowSymlinks;
    const QRegularExpression re_numeric(QStringLiteral("^\\d+$"));

    for (const QString& root : directories) {
        QDirIterator dir_it(root, dir_filters, dir_flags);
        while (dir_it.hasNext()) {
            const QString gamedir(dir_it.next());

            const QString launcher_path(gamedir + QStringLiteral("/start.sh"));
            const QFileInfo launcher_file(launcher_path);
            if (!launcher_file.exists() || !launcher_file.isFile() || !launcher_file.isExecutable())
                continue;

            GogEntry entry {
                QString(),
                dir_it.fileName(),
                launcher_path,
                ::utils::escape_command(launcher_path),
                dir_it.filePath(),
                gamedir,
            };

            bool has_gameinfo_name = false;
            const QString gameinfo_path(gamedir + QStringLiteral("/gameinfo"));
            QFile config_file(gameinfo_path);
            if (config_file.open(QFile::ReadOnly | QFile::Text)) {
                QTextStream stream(&config_file);
                stream.setCodec("UTF-8");

                QString line;
                unsigned short lineno = 0;
                // Older GOG Linux installers put the numeric product ID on line 3;
                // newer installers put the locale (e.g. "en-US") on line 3 and the ID on line 4.
                while (stream.readLineInto(&line, 256) && lineno <= 6) {
                    const QString trimmed = line.trimmed();
                    if (lineno == 0 && !trimmed.isEmpty()) {
                        entry.name = trimmed;
                        has_gameinfo_name = true;
                    }

                    if (entry.id.isEmpty() && lineno >= 3 && re_numeric.match(trimmed).hasMatch())
                        entry.id = trimmed;

                    lineno++;
                }
            }

            if (entry.id.isEmpty()) {
                const QString info_name = read_goggame_info_name(gamedir, QString(), &entry.id);
                if (!has_gameinfo_name && !info_name.isEmpty())
                    entry.name = info_name;
            }

            entries.emplace_back(std::move(entry));
        }
    }

    append_heroic_entries(entries, options, log_tag);
    std::vector<SideloadHistoryAlias> dropped_aliases;
    collapse_sideload_entries(entries, dropped_aliases);
    drop_sideloads_already_listed(entries, dropped_aliases);
    dedupe_entries_by_gog_id(entries);
    retarget_sideload_history_aliases(entries, dropped_aliases);
    if (history_aliases)
        *history_aliases = std::move(dropped_aliases);
#else
    Q_UNUSED(log_tag);
#endif


    entries.erase(std::remove_if(entries.begin(), entries.end(), invalid_entry), entries.end());
    return entries;
}

void apply_sideload_history_aliases(
    const GogEntry& gogentry,
    model::GameFile* file_ptr,
    const std::vector<SideloadHistoryAlias>& history_aliases,
    providers::SearchContext& sctx)
{
    if (!file_ptr)
        return;
    const QString exe_key = gogentry.exe.isEmpty() ? QString() : QDir::cleanPath(gogentry.exe);
    const QString dir_key = canonical_dir_key(gogentry.install_dir);
    for (const SideloadHistoryAlias& alias : history_aliases) {
        const bool same_id = !alias.kept_id.isEmpty() && alias.kept_id == gogentry.id;
        const bool same_exe = !exe_key.isEmpty()
            && !alias.kept_exe.isEmpty()
            && QDir::cleanPath(alias.kept_exe) == exe_key;
        const bool same_dir = !dir_key.isEmpty() && canonical_dir_key(alias.kept_install_dir) == dir_key;
        if (same_id || same_exe || same_dir)
            sctx.game_add_uri_alias(*file_ptr, alias.sideload_uri);
    }
}

HashMap<QString, model::Game*> register_game_entries(
    const std::vector<GogEntry>& gogentries,
    model::Collection& collection,
    providers::SearchContext& sctx,
    const std::vector<SideloadHistoryAlias>& history_aliases)
{
    // NOTE: Games without known GOG ID will be present in SCTX, but not in this output map
    HashMap<QString, model::Game*> gogid_map;

    for (const GogEntry& gogentry : gogentries) {
        model::Game* game_ptr = nullptr;

        if (!gogentry.id.isEmpty()) {
            const QString gog_uri = QLatin1String("gog:") % gogentry.id;
            game_ptr = sctx.game_by_uri(gog_uri);
            model::GameFile* file_ptr = nullptr;
            const bool already_registered = game_ptr != nullptr;
            if (!game_ptr) {
                game_ptr = sctx.create_game_for(collection);
                file_ptr = sctx.game_add_uri(*game_ptr, gog_uri);
            } else {
                sctx.game_add_to(*game_ptr, collection);
                file_ptr = sctx.gamefile_by_uri(gog_uri);
            }
            // Sideload paths stay off the shared filepath map. ES2 and Logiqx scan
            // later and would otherwise adopt this GOG entry when a ROM path matches.
            if (file_ptr && !gogentry.sideload) {
                if (!gogentry.exe.isEmpty())
                    sctx.game_add_filepath_alias(*file_ptr, ::clean_abs_path(QFileInfo(gogentry.exe)));
                if (!gogentry.install_dir.isEmpty())
                    sctx.game_add_filepath_alias(*file_ptr, ::clean_abs_path(QFileInfo(gogentry.install_dir)));
            }
            if (file_ptr) {
                for (const SideloadHistoryAlias& alias : history_aliases) {
                    if (!alias.kept_id.isEmpty() && alias.kept_id == gogentry.id)
                        sctx.game_add_uri_alias(*file_ptr, alias.sideload_uri);
                }
            }
            if (!gogentry.sideload)
                apply_sideload_history_aliases(gogentry, file_ptr, history_aliases, sctx);
            if (gogentry.sideload && already_registered)
                continue;
        } else {
            QFileInfo finfo(gogentry.exe);
            QString path = ::clean_abs_path(finfo);
            game_ptr = sctx.game_by_filepath(path);
            model::GameFile* file_ptr = nullptr;
            if (!game_ptr) {
                game_ptr = sctx.create_game_for(collection);
                file_ptr = sctx.game_add_filepath(*game_ptr, std::move(path));
            } else {
                sctx.game_add_to(*game_ptr, collection);
                file_ptr = sctx.gamefile_by_filepath(path);
            }
            if (!gogentry.sideload)
                apply_sideload_history_aliases(gogentry, file_ptr, history_aliases, sctx);
        }

        (*game_ptr)
            .setTitle(gogentry.name)
            .setLaunchCmd(gogentry.launch_cmd)
            .setLaunchWorkdir(gogentry.workdir);

        if (gogentry.sideload || !gogentry.config_root.isEmpty())
            apply_launcher_metadata_to_game(*game_ptr, gogentry);

        if (looks_numeric_gog_id(gogentry.id))
            gogid_map.emplace(gogentry.id, game_ptr);
    }

    return gogid_map;
}
} // namespace


namespace providers {
namespace gog {

Gamelist::Gamelist(QString log_tag)
    : m_log_tag(std::move(log_tag))
{}

HashMap<QString, model::Game*> Gamelist::find(
    const HashMap<QString, std::vector<QString>>& options,
    model::Collection& collection,
    providers::SearchContext& sctx) const
{
    std::vector<SideloadHistoryAlias> history_aliases;
    const std::vector<GogEntry> gogentries = find_game_entries(options, m_log_tag, &history_aliases);
    Log::info(m_log_tag, LOGMSG("%1 games found").arg(QString::number(gogentries.size())));

    return register_game_entries(gogentries, collection, sctx, history_aliases);
}

} // namespace steam
} // namespace providers
