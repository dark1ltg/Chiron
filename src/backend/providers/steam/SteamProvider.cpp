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


#include "SteamProvider.h"

#include "Log.h"
#include "Paths.h"
#include "providers/ProviderUtils.h"
#include "providers/SearchContext.h"
#include "providers/steam/SteamGamelist.h"
#include "providers/steam/SteamMetadata.h"
#include "utils/CommandTokenizer.h"
#include "utils/StdHelpers.h"

#include <QDir>
#include <QFileInfo>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QStringBuilder>
#include <QTextStream>


namespace {
struct SteamInstallation {
    QString datadir;
    QString steam_call;
};

std::vector<SteamInstallation> find_steam_installations()
{
    std::vector<SteamInstallation> candidates;

#ifdef Q_OS_WIN
    const QSettings reg_base(QStringLiteral("HKEY_CURRENT_USER\\Software\\Valve\\Steam"), QSettings::NativeFormat);
    const QString reg_value = reg_base.value(QLatin1String("SteamPath")).toString();
    if (!reg_value.isEmpty())
        candidates.push_back({ reg_value + QChar('/'), providers::find_steam_call() });
#endif

#ifdef Q_OS_LINUX
    const QString flatpak_pkg = QStringLiteral("com.valvesoftware.Steam");
    // Index Flatpak Steam when the host `flatpak` binary exists (PATH or
    // well-known absolute path). AppImages often strip PATH.
    if (providers::is_flatpak_app_installed(flatpak_pkg)) {
        const QString flatpak = providers::flatpak_cli_path();
        if (!flatpak.isEmpty()) {
            candidates.push_back({
                providers::steam_flatpak_data_dir(),
                ::utils::escape_command(flatpak) + QStringLiteral(" run ") + flatpak_pkg,
            });
        }
    }
#endif // linux

#ifdef Q_OS_UNIX
    const QString native_call =
#ifdef Q_OS_MACOS
        QStringLiteral("open -a Steam --args");
#else
        QStringLiteral("steam");
#endif
    // Linux: ~/.local/share/Steam
    // macOS: ~/Library/Application Support/Steam
    const QStringList std_paths = QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
    for (const QString& dir : std_paths)
        candidates.push_back({ dir + QLatin1String("/Steam/"), native_call });

#ifdef Q_OS_LINUX
    // Flatpak host data is under real $HOME, not CHIRON_HOME/PEGASUS_HOME.
    candidates.push_back({
        providers::real_home_path() + QLatin1String("/.steam/steam/"),
        native_call,
    });
#endif // linux
#endif // unix

    std::vector<SteamInstallation> result;
    QSet<QString> seen_canonical;
    auto consider = [&](const SteamInstallation& inst, const bool require_steamapps) {
        if (!QFileInfo::exists(inst.datadir))
            return;
        if (require_steamapps && !QFileInfo::exists(inst.datadir + QLatin1String("steamapps")))
            return;
#ifdef Q_OS_LINUX
        // Refuse bare `steam` when it is not on PATH — Flatpak-only installs
        // reached via ~/.steam/steam must not cache a dead launch command.
        if (inst.steam_call.compare(QLatin1String("steam"), Qt::CaseInsensitive) == 0
            && QStandardPaths::findExecutable(QStringLiteral("steam")).isEmpty()) {
            return;
        }
#endif
        const QString canonical = QFileInfo(inst.datadir).canonicalFilePath();
        const QString key = canonical.isEmpty() ? QDir::cleanPath(inst.datadir) : canonical;
        if (seen_canonical.contains(key))
            return;
        seen_canonical.insert(key);
        result.push_back(inst);
    };

    for (const SteamInstallation& inst : candidates)
        consider(inst, /*require_steamapps=*/true);
    if (result.empty()) {
        for (const SteamInstallation& inst : candidates)
            consider(inst, /*require_steamapps=*/false);
    }

    return result;
}

void find_installdirs_in_vdf(
    const QString& log_tag,
    const QString& vdf_path,
    const std::vector<QString>& entry_patterns,
    std::vector<QString>& installdirs)
{
    QFile vdf(vdf_path);
    if (!vdf.open(QIODevice::ReadOnly | QIODevice::Text))
        return;

    Log::info(log_tag, LOGMSG("Found `%1`").arg(vdf_path));

    std::vector<QRegularExpression> entry_regexes;
    entry_regexes.reserve(entry_patterns.size());
    for (const QString& pattern : entry_patterns)
        entry_regexes.emplace_back(pattern, QRegularExpression::CaseInsensitiveOption);

    QTextStream stream(&vdf);
    stream.setCodec("UTF-8");

    while (!stream.atEnd()) {
        const QString line = stream.readLine();
        for (const QRegularExpression& entry_regex : entry_regexes) {
            const auto match = entry_regex.match(line);
            if (match.hasMatch()) {
                QString base_path = match.captured(1);
                if (!base_path.contains(QChar('/')) && !base_path.contains(QChar('\\')))
                    continue;
                base_path.replace(QLatin1String("\\\\"), QLatin1String("/"));
                QString path = QDir::cleanPath(base_path) % QLatin1String("/steamapps/");
                installdirs.emplace_back(std::move(path));
                break;
            }
        }
    }
}

std::vector<QString> find_steam_installdirs(const QString& log_tag, const QString& steam_datadir)
{
    std::vector<QString> installdirs;
    Q_ASSERT(steam_datadir.endsWith(QChar('/')));
    installdirs.emplace_back(steam_datadir + QLatin1String("steamapps/"));

    const QString config_path = steam_datadir + QLatin1String("config/config.vdf");
    const std::vector<QString> config_pattern {
        QStringLiteral(R""("BaseInstallFolder_\d+"\s+"([^"]+)")""),
    };
    find_installdirs_in_vdf(log_tag, config_path, config_pattern, installdirs);

    const std::vector<QString> folderlist_patterns {
        QStringLiteral(R""("\d+"\s+"([^"]+)")""),
        QStringLiteral(R""("path"\s+"([^"]+)")""),
    };
    // Modern Steam clients write config/libraryfolders.vdf as primary;
    // older clients use steamapps/libraryfolders.vdf.
    find_installdirs_in_vdf(log_tag, steam_datadir + QLatin1String("config/libraryfolders.vdf"), folderlist_patterns, installdirs);
    find_installdirs_in_vdf(log_tag, installdirs.front() + QLatin1String("libraryfolders.vdf"), folderlist_patterns, installdirs);

    std::vector<QString> unique_dirs;
    unique_dirs.reserve(installdirs.size());
    QSet<QString> seen_canonical;
    for (const QString& path : installdirs) {
        const QFileInfo fi(path);
        if (!fi.exists() || !fi.isDir())
            continue;
        const QString canonical = fi.canonicalFilePath();
        const QString key = canonical.isEmpty() ? QDir::cleanPath(path) : canonical;
        if (seen_canonical.contains(key))
            continue;
        seen_canonical.insert(key);
        unique_dirs.emplace_back(path);
    }
    return unique_dirs;
}

void fill_metadata_from_cache(HashMap<QString, model::Game*>& appid_game_map, const providers::steam::Metadata& metahelper)
{
    std::vector<QString> found_appids;
    found_appids.reserve(appid_game_map.size());

    // TODO: C++17
    for (const auto& entry : appid_game_map) {
        const QString& appid = entry.first;
        model::Game& game = *entry.second;

        const bool found = metahelper.fill_from_cache(appid, game);
        if (found)
            found_appids.emplace_back(appid);
    }

    for (const QString& appid : found_appids)
        appid_game_map.erase(appid);
}

void fill_metadata_from_network(
    const HashMap<QString, model::Game*>& appid_game_map,
    const providers::steam::Metadata& metahelper,
    providers::SearchContext& sctx)
{
    if (appid_game_map.empty())
        return;

    if (!sctx.has_network())
        return;

    // TODO: C++17
    for (const auto& entry : appid_game_map) {
        const QString& appid = entry.first;
        model::Game* const game = entry.second;
        metahelper.fill_from_network(appid, *game, sctx);
    }
}
} // namespace


namespace providers {
namespace steam {

SteamProvider::SteamProvider(QObject* parent)
    : Provider(QLatin1String("steam"), QStringLiteral("Steam"), PROVIDER_FLAG_CACHEABLE, parent)
{}

Provider& SteamProvider::run(SearchContext& sctx)
{
    const std::vector<SteamInstallation> installations = find_steam_installations();
    if (installations.empty()) {
        Log::info(display_name(), LOGMSG("No installation found"));
        return *this;
    }

    struct ScannedDir {
        QString installdir;
        QString steam_call;
    };
    std::vector<ScannedDir> scan_targets;
    QSet<QString> seen_dirs;

    for (const SteamInstallation& inst : installations) {
        Log::info(display_name(), LOGMSG("Found installation at `%1`").arg(inst.datadir));
        for (QString& dir : find_steam_installdirs(display_name(), inst.datadir)) {
            const QString canonical = QFileInfo(dir).canonicalFilePath();
            const QString key = canonical.isEmpty() ? QDir::cleanPath(dir) : canonical;
            if (seen_dirs.contains(key))
                continue;
            seen_dirs.insert(key);
            scan_targets.push_back({ std::move(dir), inst.steam_call });
        }
    }

    if (scan_targets.empty()) {
        Log::warning(display_name(), LOGMSG("No game directories found"));
        return *this;
    }


    model::Collection& collection = *sctx.get_or_create_collection(QStringLiteral("Steam"));

    const float progress_step = 1.f / scan_targets.size();
    float progress = 0.f;

    const Gamelist gamehelper(display_name());

    HashMap<QString, model::Game*> appid_game_map;
    for (const ScannedDir& target : scan_targets) {
        HashMap<QString, model::Game*> local_games = gamehelper.find_in(target.steam_call, target.installdir, collection, sctx);

        appid_game_map.insert(
            std::make_move_iterator(local_games.begin()),
            std::make_move_iterator(local_games.end()));

        progress = qMin(1.f, progress + progress_step);
        emit progressChanged(progress);
    }

    Log::info(display_name(), LOGMSG("%1 games found").arg(QString::number(appid_game_map.size())));
    if (appid_game_map.empty())
        return *this;


    const Metadata metahelper(display_name());
    fill_metadata_from_cache(appid_game_map, metahelper);
    fill_metadata_from_network(appid_game_map, metahelper, sctx);

    return *this;
}

} // namespace steam
} // namespace providers
