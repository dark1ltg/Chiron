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


#include <QtTest/QtTest>

#include <QUrl>

#include "Paths.h"
#include "model/gaming/Assets.h"
#include "model/gaming/Collection.h"
#include "model/gaming/Game.h"
#include "model/gaming/GameFile.h"
#include "providers/GameDataCache.h"
#include "providers/ProviderUtils.h"
#include "providers/SearchContext.h"
#include "providers/es2/Es2Provider.h"
#include "providers/gog/GogGamelist.h"
#include "providers/gog/GogMetadata.h"
#include "providers/gog/GogProvider.h"
#include "providers/lutris/LutrisProvider.h"
#include "providers/pegasus_favorites/Favorites.h"
#include "providers/steam/SteamGamelist.h"
#include "providers/steam/SteamMetadata.h"
#include "providers/steam/SteamProvider.h"


class test_GameDataCache : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void uri_games_survive_restore();
    void filepath_aliases_survive_restore();
    void failed_downloads_skip_cache_save();
#ifdef Q_OS_LINUX
    void native_gog_fingerprint_invalidates_on_change();
    void gog_five_line_gameinfo_id_parsed();
    void gog_native_without_gameinfo_prefers_base_goggame_info();
    void gog_tilde_directory_expansion();
    void heroic_gog_uri_favorites_migration_and_native_dedupe();
    void heroic_cache_fingerprint_tracks_mount_and_path_helper();
    void heroic_launcher_art_uses_overrides_and_image_cache();
    void heroic_art_fingerprint_tracks_overrides_and_cache();
    void metafiles_steam_bin_and_lutris_cache_invalidation();
#endif
    void steam_manifest_parsing_and_stateflags();
    void steam_metadata_cache_html_mp4_and_negative();
    void gog_metadata_cache_partial_and_html();
    void parentless_game_does_not_leave_dangling_file_in_cache_save();
    void pre_scan_fingerprint_detects_mid_scan_change();
    void es2_favorite_playstats_and_fingerprint_survive_cache();
#ifdef Q_OS_LINUX
    void native_gog_registers_gog_uri_for_heroic_favorites();
#endif

private:
    QTemporaryDir m_test_home;
};


void test_GameDataCache::initTestCase()
{
    QVERIFY(m_test_home.isValid());
    qputenv("PEGASUS_HOME", m_test_home.path().toUtf8());
    QStandardPaths::setTestModeEnabled(true);
    GameDataCache::clear();
}

void test_GameDataCache::cleanupTestCase()
{
    GameDataCache::clear();
}

void test_GameDataCache::uri_games_survive_restore()
{
    const std::vector<providers::Provider*> no_providers;

    {
        providers::SearchContext sctx(QStringList {});
        model::Collection& steam = *sctx.get_or_create_collection(QStringLiteral("Steam"));
        model::Collection& files = *sctx.get_or_create_collection(QStringLiteral("Files"));

        model::Game& steam_game = *sctx.create_game_for(steam);
        sctx.game_add_uri(steam_game, QStringLiteral("steam:1337"));
        steam_game.setTitle(QStringLiteral("Steam Game"));
        steam_game.extraMapMut().insert(QStringLiteral("series"), QStringList { QStringLiteral("Half-Life") });
        steam.extraMapMut().insert(QStringLiteral("region"), QStringList { QStringLiteral("Global") });

        model::Game& file_game = *sctx.create_game_for(files);
        sctx.game_add_filepath(file_game, QStringLiteral(":/roms/file_game.bin"));

        const auto [collections, games] = sctx.finalize(this->thread());
        GameDataCache::save(sctx, no_providers, collections, games);
        qDeleteAll(games);
        qDeleteAll(collections);
    }

    providers::SearchContext sctx(QStringList {});
    QVERIFY(GameDataCache::load(sctx, no_providers));

    model::GameFile* const steam_file = sctx.gamefile_by_uri(QStringLiteral("steam:1337"));
    QVERIFY(steam_file != nullptr);
    QVERIFY(steam_file->hasUri());
    QCOMPARE(steam_file->uri(), QStringLiteral("steam:1337"));
    QCOMPARE(steam_file->parentGame()->extraMap().value(QStringLiteral("series")).toStringList(),
             QStringList { QStringLiteral("Half-Life") });

    QVERIFY(sctx.gamefile_by_filepath(QStringLiteral(":/roms/file_game.bin")) != nullptr);

    QTemporaryFile fav_file;
    QVERIFY(fav_file.open());
    fav_file.write("# List of favorites, one path per line\nsteam:1337\n");
    fav_file.close();

    providers::favorites::Favorites favorites(fav_file.fileName());
    favorites.run(sctx);
    QVERIFY(steam_file->parentGame()->isFavorite());

    const auto [collections, games] = sctx.finalize(this->thread());
    const auto steam_coll_it = std::find_if(collections.cbegin(), collections.cend(),
        [](const model::Collection* c) { return c->name() == QLatin1String("Steam"); });
    QVERIFY(steam_coll_it != collections.cend());
    QCOMPARE((*steam_coll_it)->extraMap().value(QStringLiteral("region")).toStringList(),
             QStringList { QStringLiteral("Global") });
    qDeleteAll(games);
    qDeleteAll(collections);
}

void test_GameDataCache::filepath_aliases_survive_restore()
{
    const std::vector<providers::Provider*> no_providers;

    {
        providers::SearchContext sctx(QStringList {});
        model::Collection& gog = *sctx.get_or_create_collection(QStringLiteral("GOG"));
        model::Game& game = *sctx.create_game_for(gog);
        model::GameFile* const gf = sctx.game_add_uri(game, QStringLiteral("gog:1207664643"));
        QVERIFY(gf != nullptr);
        sctx.game_add_filepath_alias(*gf, QStringLiteral("/games/witcher3/witcher3.exe"));
        game.setTitle(QStringLiteral("The Witcher 3"));

        const auto [collections, games] = sctx.finalize(this->thread());
        GameDataCache::save(sctx, no_providers, collections, games);
        qDeleteAll(games);
        qDeleteAll(collections);
    }

    providers::SearchContext restored(QStringList {});
    QVERIFY(GameDataCache::load(restored, no_providers));

    model::GameFile* const by_uri = restored.gamefile_by_uri(QStringLiteral("gog:1207664643"));
    model::GameFile* const by_alias = restored.gamefile_by_filepath(QStringLiteral("/games/witcher3/witcher3.exe"));
    QVERIFY(by_uri != nullptr);
    QCOMPARE(by_alias, by_uri);

    QTemporaryFile fav_file;
    QVERIFY(fav_file.open());
    fav_file.write("# List of favorites\n/games/witcher3/witcher3.exe\n");
    fav_file.close();

    providers::favorites::Favorites favorites(fav_file.fileName());
    favorites.run(restored);
    QVERIFY(by_uri->parentGame()->isFavorite());

    const auto [collections, games] = restored.finalize(this->thread());
    qDeleteAll(games);
    qDeleteAll(collections);
}

void test_GameDataCache::failed_downloads_skip_cache_save()
{
    const std::vector<providers::Provider*> no_providers;

    // Seed a valid cache first so we also verify stale cache gets cleared on failed downloads.
    {
        providers::SearchContext sctx(QStringList {});
        model::Collection& steam = *sctx.get_or_create_collection(QStringLiteral("Steam"));
        model::Game& game = *sctx.create_game_for(steam);
        sctx.game_add_uri(game, QStringLiteral("steam:100"));
        game.setTitle(QStringLiteral("Seed Game"));
        const auto [collections, games] = sctx.finalize(this->thread());
        GameDataCache::save(sctx, no_providers, collections, games);
        qDeleteAll(games);
        qDeleteAll(collections);
    }
    {
        providers::SearchContext check_sctx(QStringList {});
        QVERIFY(GameDataCache::load(check_sctx, no_providers));
    }

    {
        providers::SearchContext sctx(QStringList {});
        model::Collection& steam = *sctx.get_or_create_collection(QStringLiteral("Steam"));
        model::Game& game = *sctx.create_game_for(steam);
        sctx.game_add_uri(game, QStringLiteral("steam:100"));
        game.setTitle(QStringLiteral("Offline Game"));
        sctx.mark_download_failed();
        QVERIFY(sctx.has_failed_downloads());
        QCOMPARE(sctx.failed_download_count(), static_cast<size_t>(1));

        const auto [collections, games] = sctx.finalize(this->thread());
        GameDataCache::save(sctx, no_providers, collections, games);
        qDeleteAll(games);
        qDeleteAll(collections);
    }

    providers::SearchContext reload_sctx(QStringList {});
    QVERIFY(!GameDataCache::load(reload_sctx, no_providers));
}

#ifdef Q_OS_LINUX
void test_GameDataCache::native_gog_fingerprint_invalidates_on_change()
{
    QTemporaryDir gog_root;
    QVERIFY(gog_root.isValid());

    providers::gog::GogProvider gog_provider;
    gog_provider.setOption(QStringLiteral("directories"), { gog_root.path() });
    const std::vector<providers::Provider*> provider_list { &gog_provider };

    auto save_cache = [&]() {
        providers::SearchContext sctx(QStringList {});
        model::Collection& coll = *sctx.get_or_create_collection(QStringLiteral("GOG"));
        model::Game& game = *sctx.create_game_for(coll);
        sctx.game_add_uri(game, QStringLiteral("gog:test"));
        game.setTitle(QStringLiteral("Cached GOG"));
        const auto [collections, games] = sctx.finalize(this->thread());
        GameDataCache::save(sctx, provider_list, collections, games);
        qDeleteAll(games);
        qDeleteAll(collections);
    };

    save_cache();
    {
        providers::SearchContext sctx(QStringList {});
        QVERIFY(GameDataCache::load(sctx, provider_list));
    }

    const QString game_dir = QDir(gog_root.path()).filePath(QStringLiteral("MyGogGame"));
    QVERIFY(QDir().mkpath(game_dir));
    QFile start_sh(QDir(game_dir).filePath(QStringLiteral("start.sh")));
    QVERIFY(start_sh.open(QIODevice::WriteOnly | QIODevice::Text));
    start_sh.write("#!/bin/sh\nexit 0\n");
    start_sh.close();
    QVERIFY(start_sh.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));

    // Adding a native Linux GOG game must invalidate the cached game index.
    {
        providers::SearchContext sctx(QStringList {});
        QVERIFY(!GameDataCache::load(sctx, provider_list));
    }

    save_cache();
    {
        providers::SearchContext sctx(QStringList {});
        QVERIFY(GameDataCache::load(sctx, provider_list));
    }

    QFile gameinfo(QDir(game_dir).filePath(QStringLiteral("gameinfo")));
    QVERIFY(gameinfo.open(QIODevice::WriteOnly | QIODevice::Text));
    gameinfo.write("My GOG Game\n1.0\nbuild\nen-US\n1207658924\n");
    gameinfo.close();

    // Adding or updating gameinfo must also invalidate the cache.
    {
        providers::SearchContext sctx(QStringList {});
        QVERIFY(!GameDataCache::load(sctx, provider_list));
    }
}

void test_GameDataCache::gog_five_line_gameinfo_id_parsed()
{
    QTemporaryDir gog_root;
    QVERIFY(gog_root.isValid());

    const QString game_dir = QDir(gog_root.path()).filePath(QStringLiteral("Witcher3"));
    QVERIFY(QDir().mkpath(game_dir));

    QFile start_sh(QDir(game_dir).filePath(QStringLiteral("start.sh")));
    QVERIFY(start_sh.open(QIODevice::WriteOnly | QIODevice::Text));
    start_sh.write("#!/bin/sh\nexit 0\n");
    start_sh.close();
    QVERIFY(start_sh.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));

    QFile gameinfo(QDir(game_dir).filePath(QStringLiteral("gameinfo")));
    QVERIFY(gameinfo.open(QIODevice::WriteOnly | QIODevice::Text));
    gameinfo.write("The Witcher 3\n4.04\n12345\nen-US\n1207664643\n");
    gameinfo.close();

    providers::SearchContext sctx(QStringList {});
    model::Collection& coll = *sctx.get_or_create_collection(QStringLiteral("GOG"));
    HashMap<QString, std::vector<QString>> opts;
    opts.emplace(QStringLiteral("directories"), std::vector<QString> { gog_root.path() });

    const providers::gog::Gamelist gamelist(QStringLiteral("GOG"));
    const HashMap<QString, model::Game*> found = gamelist.find(opts, coll, sctx);
    const auto it = found.find(QStringLiteral("1207664643"));
    QVERIFY(it != found.cend());
    QCOMPARE(it->second->title(), QStringLiteral("The Witcher 3"));
}

namespace {
struct ScopedEnvVar {
    QByteArray key;
    bool had_value = false;
    QByteArray old_value;

    ScopedEnvVar(const char* name, const QString& new_value)
        : key(name)
        , had_value(qEnvironmentVariableIsSet(name))
        , old_value(qgetenv(name))
    {
        qputenv(key.constData(), new_value.toUtf8());
    }

    ~ScopedEnvVar()
    {
        if (had_value)
            qputenv(key.constData(), old_value);
        else
            qunsetenv(key.constData());
    }
};

void write_executable_script(const QString& path)
{
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
    f.write("#!/bin/sh\nexit 0\n");
    f.close();
    QVERIFY(f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
}
} // namespace

void test_GameDataCache::gog_native_without_gameinfo_prefers_base_goggame_info()
{
    QTemporaryDir gog_root;
    QVERIFY(gog_root.isValid());

    const QString game_dir = QDir(gog_root.path()).filePath(QStringLiteral("MyNativeGame"));
    QVERIFY(QDir().mkpath(game_dir));
    write_executable_script(QDir(game_dir).filePath(QStringLiteral("start.sh")));

    // DLC .info sorts alphabetically BEFORE base game .info
    {
        QFile dlc_info(QDir(game_dir).filePath(QStringLiteral("goggame-100001.info")));
        QVERIFY(dlc_info.open(QIODevice::WriteOnly | QIODevice::Text));
        dlc_info.write(R"({"gameId":"100001","rootGameId":"200002","name":"Bonus Soundtrack DLC"})");
    }
    {
        QFile base_info(QDir(game_dir).filePath(QStringLiteral("goggame-200002.info")));
        QVERIFY(base_info.open(QIODevice::WriteOnly | QIODevice::Text));
        base_info.write(R"({"gameId":"200002","rootGameId":"200002","name":"Actual Base Game"})");
    }

    providers::SearchContext sctx(QStringList {});
    model::Collection& coll = *sctx.get_or_create_collection(QStringLiteral("GOG"));
    HashMap<QString, std::vector<QString>> opts;
    opts.emplace(QStringLiteral("directories"), std::vector<QString> { gog_root.path() });

    const providers::gog::Gamelist gamelist(QStringLiteral("GOG"));
    const HashMap<QString, model::Game*> found = gamelist.find(opts, coll, sctx);
    const auto it = found.find(QStringLiteral("200002"));
    QVERIFY(it != found.cend());
    QCOMPARE(it->second->title(), QStringLiteral("Actual Base Game"));
    QVERIFY(found.find(QStringLiteral("100001")) == found.cend());
}

void test_GameDataCache::gog_tilde_directory_expansion()
{
    const QString custom_root = QDir(paths::homePath()).filePath(QStringLiteral("custom_gog_tilde_test"));
    const QString game_dir = QDir(custom_root).filePath(QStringLiteral("TildeGame"));
    QVERIFY(QDir().mkpath(game_dir));
    write_executable_script(QDir(game_dir).filePath(QStringLiteral("start.sh")));

    providers::gog::GogProvider gog_provider;
    gog_provider.setOption(QStringLiteral("directories"), { QStringLiteral("~/custom_gog_tilde_test") });
    const std::vector<providers::Provider*> provider_list { &gog_provider };

    auto save_cache = [&]() {
        providers::SearchContext cache_sctx(QStringList {});
        model::Collection& coll = *cache_sctx.get_or_create_collection(QStringLiteral("GOG"));
        model::Game& game = *cache_sctx.create_game_for(coll);
        cache_sctx.game_add_uri(game, QStringLiteral("gog:tilde"));
        game.setTitle(QStringLiteral("Tilde Cached"));
        const auto [collections, games] = cache_sctx.finalize(this->thread());
        GameDataCache::save(cache_sctx, provider_list, collections, games);
        qDeleteAll(games);
        qDeleteAll(collections);
    };

    save_cache();
    {
        providers::SearchContext load_sctx(QStringList {});
        QVERIFY(GameDataCache::load(load_sctx, provider_list));
    }

    {
        QFile base_info(QDir(game_dir).filePath(QStringLiteral("goggame-333444.info")));
        QVERIFY(base_info.open(QIODevice::WriteOnly | QIODevice::Text));
        base_info.write(R"({"gameId":"333444","rootGameId":"333444","name":"Tilde Expanded Game"})");
    }

    {
        providers::SearchContext load_sctx(QStringList {});
        QVERIFY(!GameDataCache::load(load_sctx, provider_list));
    }

    providers::SearchContext sctx(QStringList {});
    model::Collection& coll = *sctx.get_or_create_collection(QStringLiteral("GOG"));
    HashMap<QString, std::vector<QString>> opts;
    opts.emplace(QStringLiteral("directories"), std::vector<QString> { QStringLiteral("~/custom_gog_tilde_test") });

    const providers::gog::Gamelist gamelist(QStringLiteral("GOG"));
    const HashMap<QString, model::Game*> found = gamelist.find(opts, coll, sctx);
    const auto it = found.find(QStringLiteral("333444"));
    QVERIFY(it != found.cend());
    QCOMPARE(it->second->title(), QStringLiteral("Tilde Expanded Game"));
}

void test_GameDataCache::heroic_gog_uri_favorites_migration_and_native_dedupe()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    const QString fake_home = QDir(sandbox.path()).filePath(QStringLiteral("home"));
    QVERIFY(QDir().mkpath(fake_home));

    // QStandardPaths::setTestModeEnabled(true) uses $HOME/.qttest/config
    ScopedEnvVar env_home("HOME", fake_home);

    const QString helper_path = QDir(sandbox.path()).filePath(QStringLiteral("dark1hgl"));
    write_executable_script(helper_path);

    // Heroic-only Windows game
    const QString win_install_dir = QDir(sandbox.path()).filePath(QStringLiteral("WinGame"));
    QVERIFY(QDir().mkpath(win_install_dir));
    const QString win_exe = QDir(win_install_dir).filePath(QStringLiteral("game.exe"));
    {
        QFile f(win_exe);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("MZ");
    }

    // Native Linux game without gameinfo or goggame-*.info, also tracked by Heroic
    const QString native_root = QDir(sandbox.path()).filePath(QStringLiteral("NativeGogRoot"));
    const QString native_dir = QDir(native_root).filePath(QStringLiteral("SharedNativeGame"));
    QVERIFY(QDir().mkpath(native_dir));
    const QString native_start = QDir(native_dir).filePath(QStringLiteral("start.sh"));
    write_executable_script(native_start);

    // Put installed.json in QStandardPaths::GenericConfigLocation (under $HOME/.qttest/config in test mode)
    const QString qttest_heroic = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
        + QStringLiteral("/Dark1HGL/gog_store");
    QVERIFY(QDir().mkpath(qttest_heroic));
    {
        QFile installed(qttest_heroic + QStringLiteral("/installed.json"));
        QVERIFY(installed.open(QIODevice::WriteOnly | QIODevice::Text));
        const QByteArray payload = QStringLiteral(R"({
            "installed": [
                {
                    "appName": "1207664643",
                    "install_path": "%1",
                    "executable": "game.exe",
                    "platform": "windows",
                    "is_dlc": false
                },
                {
                    "appName": "1444555666",
                    "install_path": "%2",
                    "executable": "start.sh",
                    "platform": "linux",
                    "is_dlc": false
                }
            ]
        })").arg(win_install_dir, native_dir).toUtf8();
        installed.write(payload);
    }

    providers::SearchContext sctx(QStringList {});
    model::Collection& coll = *sctx.get_or_create_collection(QStringLiteral("GOG"));
    HashMap<QString, std::vector<QString>> opts;
    opts.emplace(QStringLiteral("launch_helper"), std::vector<QString> { helper_path });
    opts.emplace(QStringLiteral("directories"), std::vector<QString> { native_root });

    const providers::gog::Gamelist gamelist(QStringLiteral("GOG"));
    const HashMap<QString, model::Game*> found = gamelist.find(opts, coll, sctx);

    // Heroic-only game must be registered under stable gog:<id> URI
    const auto win_it = found.find(QStringLiteral("1207664643"));
    QVERIFY(win_it != found.cend());
    QCOMPARE(sctx.game_by_uri(QStringLiteral("gog:1207664643")), win_it->second);
    // Legacy filepath alias still resolves during migration
    QCOMPARE(sctx.game_by_filepath(QFileInfo(win_exe).canonicalFilePath()), win_it->second);

    // Native game without gameinfo/goggame-*.info must deduplicate with Heroic,
    // inherit GOG ID 1444555666, and keep native start.sh launch
    const auto native_it = found.find(QStringLiteral("1444555666"));
    QVERIFY(native_it != found.cend());
    QVERIFY(native_it->second->launchCmd().contains(QStringLiteral("start.sh")));
    QVERIFY(!native_it->second->launchCmd().contains(QStringLiteral("heroic://")));

    // Legacy favorites.txt containing win_exe must match and migrate to gog:1207664643
    const QString fav_path = QDir(sandbox.path()).filePath(QStringLiteral("favorites.txt"));
    {
        QFile fav(fav_path);
        QVERIFY(fav.open(QIODevice::WriteOnly | QIODevice::Text));
        fav.write((QFileInfo(win_exe).canonicalFilePath() + QLatin1Char('\n')).toUtf8());
    }

    providers::favorites::Favorites fav_provider(fav_path);
    fav_provider.run(sctx);
    QVERIFY(win_it->second->isFavorite());

    // Confirm favorites.txt was rewritten with the stable gog: URI
    {
        QFile fav(fav_path);
        QVERIFY(fav.open(QIODevice::ReadOnly | QIODevice::Text));
        const QString migrated = QString::fromUtf8(fav.readAll());
        QVERIFY(migrated.contains(QStringLiteral("gog:1207664643")));
        QVERIFY(!migrated.contains(win_exe));
    }

    // Finalize and confirm only 2 GOG games exist (no duplicate for native/Heroic)
    const auto [collections, games] = sctx.finalize(this->thread());
    QCOMPARE(games.size(), static_cast<size_t>(2));
    qDeleteAll(games);
    qDeleteAll(collections);
}

void write_bytes(const QString& path, const QByteArray& bytes)
{
    QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(bytes), bytes.size());
}

QString file_uri(const QString& path)
{
    return QUrl::fromLocalFile(QFileInfo(path).absoluteFilePath()).toString();
}

void test_GameDataCache::heroic_launcher_art_uses_overrides_and_image_cache()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    const QString fake_home = QDir(sandbox.path()).filePath(QStringLiteral("home"));
    QVERIFY(QDir().mkpath(fake_home));
    ScopedEnvVar env_home("HOME", fake_home);
    ScopedEnvVar env_pegasus_home("PEGASUS_HOME", fake_home);

    const QString config_root = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    const QString dark_root = config_root + QStringLiteral("/Dark1HGL");
    const QString heroic_cache = config_root + QStringLiteral("/heroic/images-cache");
    QVERIFY(QDir().mkpath(dark_root + QStringLiteral("/sideload_apps")));
    QVERIFY(QDir().mkpath(dark_root + QStringLiteral("/gog_store")));
    QVERIFY(QDir().mkpath(dark_root + QStringLiteral("/store")));
    QVERIFY(QDir().mkpath(dark_root + QStringLiteral("/store_cache")));
    QVERIFY(QDir().mkpath(heroic_cache));

    const QString sideload_dir = QDir(sandbox.path()).filePath(QStringLiteral("SideloadGame"));
    QVERIFY(QDir().mkpath(sideload_dir));
    const QString sideload_exe = QDir(sideload_dir).filePath(QStringLiteral("game.exe"));
    write_bytes(sideload_exe, QByteArray("MZ"));

    const QString cached_sideload_dir = QDir(sandbox.path()).filePath(QStringLiteral("CachedSideloadGame"));
    QVERIFY(QDir().mkpath(cached_sideload_dir));
    const QString cached_sideload_exe = QDir(cached_sideload_dir).filePath(QStringLiteral("cached.exe"));
    write_bytes(cached_sideload_exe, QByteArray("MZ"));

    const QString gog_dir = QDir(sandbox.path()).filePath(QStringLiteral("GogGame"));
    QVERIFY(QDir().mkpath(gog_dir));
    const QString gog_exe = QDir(gog_dir).filePath(QStringLiteral("gog.exe"));
    write_bytes(gog_exe, QByteArray("MZ"));

    const QString sideload_url = QStringLiteral("https://cdn.example.test/sideload-cover.jpg");
    const QString gog_url = QStringLiteral("https://cdn.example.test/gog-cover.jpg");
    const QString sideload_cached = dark_root + QStringLiteral("/images-cache/")
        + QStringLiteral("07a26fc9b7014001ff9b03c332c3ab0fb28d4c36046a7a2f09ab51d844002d0f");
    const QString gog_cached = heroic_cache + QChar('/')
        + QStringLiteral("ae86c5ca1fb3a2c0d3ea7524b51a0c958d03398db7b410063154cce721a659ab");
    write_bytes(sideload_cached, QByteArray("sideload-cover"));
    write_bytes(gog_cached, QByteArray("gog-cover"));

    const QString override_cover = QDir(sandbox.path()).filePath(QStringLiteral("override-cover.png"));
    write_bytes(override_cover, QByteArray("override-cover"));

    {
        QFile library(dark_root + QStringLiteral("/sideload_apps/library.json"));
        QVERIFY(library.open(QIODevice::WriteOnly | QIODevice::Text));
        library.write(QStringLiteral(R"({
            "games": [
                {
                    "runner": "sideload",
                    "app_name": "sideload-art",
                    "title": "Sideload Art",
                    "is_installed": true,
                    "art_cover": "%1",
                    "install": { "executable": "%2", "platform": "windows" },
                    "folder_name": "%3"
                },
                {
                    "runner": "sideload",
                    "app_name": "sideload-cached",
                    "title": "Sideload Cached",
                    "is_installed": true,
                    "art_cover": "%1",
                    "install": { "executable": "%4", "platform": "windows" },
                    "folder_name": "%5"
                }
            ]
        })").arg(sideload_url, sideload_exe, sideload_dir, cached_sideload_exe, cached_sideload_dir).toUtf8());
    }
    {
        QFile installed(dark_root + QStringLiteral("/gog_store/installed.json"));
        QVERIFY(installed.open(QIODevice::WriteOnly | QIODevice::Text));
        installed.write(QStringLiteral(R"({
            "installed": [
                {
                    "appName": "424242",
                    "install_path": "%1",
                    "executable": "gog.exe",
                    "platform": "windows",
                    "is_dlc": false
                }
            ]
        })").arg(gog_dir).toUtf8());
    }
    {
        QFile library(dark_root + QStringLiteral("/store_cache/gog_library.json"));
        QVERIFY(library.open(QIODevice::WriteOnly | QIODevice::Text));
        library.write(QStringLiteral(R"({
            "games": [
                {
                    "app_name": "424242",
                    "title": "GOG Art",
                    "art_cover": "%1",
                    "art_square": "%1"
                }
            ]
        })").arg(gog_url).toUtf8());
    }
    {
        QFile overrides(dark_root + QStringLiteral("/store/game-overrides.json"));
        QVERIFY(overrides.open(QIODevice::WriteOnly | QIODevice::Text));
        overrides.write(QStringLiteral(R"({
            "overrides": {
                "sideload-art": {
                    "art_cover": "%1"
                }
            }
        })").arg(override_cover).toUtf8());
    }

    providers::SearchContext sctx(QStringList {});
    model::Collection& coll = *sctx.get_or_create_collection(QStringLiteral("GOG"));
    HashMap<QString, std::vector<QString>> opts;
    const providers::gog::Gamelist gamelist(QStringLiteral("GOG"));
    const HashMap<QString, model::Game*> found = gamelist.find(opts, coll, sctx);

    model::Game* sideload = sctx.game_by_uri(QStringLiteral("gog:sideload-sideload-art"));
    QVERIFY(sideload != nullptr);
    QCOMPARE(sideload->assets().boxFront(), file_uri(override_cover));

    model::Game* cached_sideload = sctx.game_by_uri(QStringLiteral("gog:sideload-sideload-cached"));
    QVERIFY(cached_sideload != nullptr);
    QCOMPARE(cached_sideload->assets().boxFront(), file_uri(sideload_cached));

    const auto gog_it = found.find(QStringLiteral("424242"));
    QVERIFY(gog_it != found.cend());
    QCOMPARE(gog_it->second->assets().boxFront(), file_uri(gog_cached));

    const auto [collections, games] = sctx.finalize(this->thread());
    qDeleteAll(games);
    qDeleteAll(collections);
}

void test_GameDataCache::heroic_art_fingerprint_tracks_overrides_and_cache()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    const QString fake_home = QDir(sandbox.path()).filePath(QStringLiteral("home"));
    QVERIFY(QDir().mkpath(fake_home));
    ScopedEnvVar env_home("HOME", fake_home);
    ScopedEnvVar env_pegasus_home("PEGASUS_HOME", fake_home);

    const QString dark_root = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
        + QStringLiteral("/Dark1HGL");
    QVERIFY(QDir().mkpath(dark_root + QStringLiteral("/sideload_apps")));
    QVERIFY(QDir().mkpath(dark_root + QStringLiteral("/store")));

    const QString game_dir = QDir(sandbox.path()).filePath(QStringLiteral("FingerprintGame"));
    QVERIFY(QDir().mkpath(game_dir));
    const QString exe = QDir(game_dir).filePath(QStringLiteral("game.exe"));
    write_bytes(exe, QByteArray("MZ"));

    {
        QFile library(dark_root + QStringLiteral("/sideload_apps/library.json"));
        QVERIFY(library.open(QIODevice::WriteOnly | QIODevice::Text));
        library.write(QStringLiteral(R"({
            "games": [
                {
                    "runner": "sideload",
                    "app_name": "fingerprint-art",
                    "title": "Fingerprint Art",
                    "is_installed": true,
                    "art_cover": "https://cdn.example.test/sideload-cover.jpg",
                    "install": { "executable": "%1", "platform": "windows" },
                    "folder_name": "%2"
                }
            ]
        })").arg(exe, game_dir).toUtf8());
    }

    providers::gog::GogProvider gog_provider;
    const std::vector<providers::Provider*> provider_list { &gog_provider };
    providers::SearchContext sctx(QStringList {});
    const QString before = GameDataCache::buildFingerprint(sctx, provider_list);

    {
        QFile overrides(dark_root + QStringLiteral("/store/game-overrides.json"));
        QVERIFY(overrides.open(QIODevice::WriteOnly | QIODevice::Text));
        overrides.write(R"({
            "overrides": {
                "fingerprint-art": {
                    "art_cover": "https://cdn.example.test/override-cover.jpg"
                }
            }
        })");
    }
    const QString after_override = GameDataCache::buildFingerprint(sctx, provider_list);
    QVERIFY(before != after_override);

    const QString cached = dark_root + QStringLiteral("/images-cache/")
        + QStringLiteral("4ed92eb43e265483260400cfbb06a1b250f88ab86ca0f06c19536768451ff93f");
    write_bytes(cached, QByteArray("override-cached"));
    const QString after_cache = GameDataCache::buildFingerprint(sctx, provider_list);
    QVERIFY(after_override != after_cache);
}

void test_GameDataCache::heroic_cache_fingerprint_tracks_mount_and_path_helper()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    const QString fake_home = QDir(sandbox.path()).filePath(QStringLiteral("home"));
    const QString fake_bin = QDir(sandbox.path()).filePath(QStringLiteral("bin"));
    QVERIFY(QDir().mkpath(fake_home));
    QVERIFY(QDir().mkpath(fake_bin));

    ScopedEnvVar env_home("HOME", fake_home);
    ScopedEnvVar env_pegasus_home("PEGASUS_HOME", fake_home);
    ScopedEnvVar env_path("PATH", fake_bin + QLatin1Char(':') + QString::fromLocal8Bit(qgetenv("PATH")));

    const QString unmounted_dir = QDir(sandbox.path()).filePath(QStringLiteral("ExternalDrive/GameA"));
    const QString qttest_heroic = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
        + QStringLiteral("/Dark1HGL/gog_store");
    QVERIFY(QDir().mkpath(qttest_heroic));
    {
        QFile installed(qttest_heroic + QStringLiteral("/installed.json"));
        QVERIFY(installed.open(QIODevice::WriteOnly | QIODevice::Text));
        const QByteArray payload = QStringLiteral(R"({
            "installed": [
                {
                    "appName": "777888",
                    "install_path": "%1",
                    "executable": "game.exe",
                    "platform": "windows",
                    "is_dlc": false
                }
            ]
        })").arg(unmounted_dir).toUtf8();
        installed.write(payload);
    }

    providers::gog::GogProvider gog_provider;
    const std::vector<providers::Provider*> provider_list { &gog_provider };

    auto save_cache = [&]() {
        providers::SearchContext cache_sctx(QStringList {});
        model::Collection& coll = *cache_sctx.get_or_create_collection(QStringLiteral("GOG"));
        model::Game& game = *cache_sctx.create_game_for(coll);
        cache_sctx.game_add_uri(game, QStringLiteral("gog:777888"));
        game.setTitle(QStringLiteral("Heroic Cached"));
        const auto [collections, games] = cache_sctx.finalize(this->thread());
        GameDataCache::save(cache_sctx, provider_list, collections, games);
        qDeleteAll(games);
        qDeleteAll(collections);
    };

    save_cache();
    {
        providers::SearchContext sctx(QStringList {});
        QVERIFY(GameDataCache::load(sctx, provider_list));
    }

    // Mount the drive (create install_path directory) -> cache must invalidate
    QVERIFY(QDir().mkpath(unmounted_dir));
    {
        providers::SearchContext sctx(QStringList {});
        QVERIFY(!GameDataCache::load(sctx, provider_list));
    }

    save_cache();
    {
        providers::SearchContext sctx(QStringList {});
        QVERIFY(GameDataCache::load(sctx, provider_list));
    }

    // Add goggame-*.info inside mounted dir -> cache must invalidate
    {
        QFile info(QDir(unmounted_dir).filePath(QStringLiteral("goggame-777888.info")));
        QVERIFY(info.open(QIODevice::WriteOnly | QIODevice::Text));
        info.write(R"({"gameId":"777888","rootGameId":"777888","name":"Mounted Game"})");
    }
    {
        providers::SearchContext sctx(QStringList {});
        QVERIFY(!GameDataCache::load(sctx, provider_list));
    }

    save_cache();
    {
        providers::SearchContext sctx(QStringList {});
        QVERIFY(GameDataCache::load(sctx, provider_list));
    }

    // Add dark1hgl binary on PATH -> cache must invalidate
    write_executable_script(QDir(fake_bin).filePath(QStringLiteral("dark1hgl")));
    {
        providers::SearchContext sctx(QStringList {});
        QVERIFY(!GameDataCache::load(sctx, provider_list));
    }
}

void test_GameDataCache::metafiles_steam_bin_and_lutris_cache_invalidation()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    const QString fake_home = QDir(sandbox.path()).filePath(QStringLiteral("home"));
    const QString fake_bin = QDir(sandbox.path()).filePath(QStringLiteral("bin"));
    QVERIFY(QDir().mkpath(fake_home));
    QVERIFY(QDir().mkpath(fake_bin));

    ScopedEnvVar env_home("HOME", fake_home);
    ScopedEnvVar env_pegasus_home("PEGASUS_HOME", fake_home);
    ScopedEnvVar env_path("PATH", fake_bin);

    // 1. Global writableConfigDir()/metafiles changes must invalidate cache
    {
        const std::vector<providers::Provider*> no_providers;
        auto save_cache = [&]() {
            providers::SearchContext sctx(QStringList {});
            model::Collection& coll = *sctx.get_or_create_collection(QStringLiteral("Meta"));
            model::Game& game = *sctx.create_game_for(coll);
            sctx.game_add_uri(game, QStringLiteral("meta:1"));
            const auto [collections, games] = sctx.finalize(this->thread());
            GameDataCache::save(sctx, no_providers, collections, games);
            qDeleteAll(games);
            qDeleteAll(collections);
        };

        save_cache();
        {
            providers::SearchContext sctx(QStringList {});
            QVERIFY(GameDataCache::load(sctx, no_providers));
        }

        const QString metafiles_dir = QDir(paths::writableConfigDir()).filePath(QStringLiteral("metafiles"));
        QVERIFY(QDir().mkpath(metafiles_dir));
        {
            QFile meta(QDir(metafiles_dir).filePath(QStringLiteral("custom.metadata.pegasus.txt")));
            QVERIFY(meta.open(QIODevice::WriteOnly | QIODevice::Text));
            meta.write("collection: Custom\n");
        }
        {
            providers::SearchContext sctx(QStringList {});
            QVERIFY(!GameDataCache::load(sctx, no_providers));
        }
    }

    // 2. Native steam binary appearance on PATH must invalidate Steam cache
    {
        providers::steam::SteamProvider steam_provider;
        const std::vector<providers::Provider*> provider_list { &steam_provider };
        {
            providers::SearchContext sctx(QStringList {});
            model::Collection& coll = *sctx.get_or_create_collection(QStringLiteral("Steam"));
            model::Game& game = *sctx.create_game_for(coll);
            sctx.game_add_uri(game, QStringLiteral("steam:42"));
            const auto [collections, games] = sctx.finalize(this->thread());
            GameDataCache::save(sctx, provider_list, collections, games);
            qDeleteAll(games);
            qDeleteAll(collections);
        }
        {
            providers::SearchContext sctx(QStringList {});
            QVERIFY(GameDataCache::load(sctx, provider_list));
        }

        write_executable_script(QDir(fake_bin).filePath(QStringLiteral("steam")));
        {
            providers::SearchContext sctx(QStringList {});
            QVERIFY(!GameDataCache::load(sctx, provider_list));
        }
    }

    // 3. Lutris pga.db creation/update must invalidate Lutris cache
    {
        providers::lutris::LutrisProvider lutris_provider;
        const std::vector<providers::Provider*> provider_list { &lutris_provider };
        {
            providers::SearchContext sctx(QStringList {});
            model::Collection& coll = *sctx.get_or_create_collection(QStringLiteral("Lutris"));
            model::Game& game = *sctx.create_game_for(coll);
            sctx.game_add_uri(game, QStringLiteral("lutris:demo"));
            const auto [collections, games] = sctx.finalize(this->thread());
            GameDataCache::save(sctx, provider_list, collections, games);
            qDeleteAll(games);
            qDeleteAll(collections);
        }
        {
            providers::SearchContext sctx(QStringList {});
            QVERIFY(GameDataCache::load(sctx, provider_list));
        }

        const QString lutris_dir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
            + QStringLiteral("/lutris");
        QVERIFY(QDir().mkpath(lutris_dir));
        {
            QFile db(QDir(lutris_dir).filePath(QStringLiteral("pga.db")));
            QVERIFY(db.open(QIODevice::WriteOnly));
            db.write("SQLite format 3");
        }
        {
            providers::SearchContext sctx(QStringList {});
            QVERIFY(!GameDataCache::load(sctx, provider_list));
        }
    }
}
#endif

void test_GameDataCache::steam_manifest_parsing_and_stateflags()
{
    QTemporaryDir steamapps_dir;
    QVERIFY(steamapps_dir.isValid());

    auto write_acf = [&](const QString& filename, const QByteArray& content) {
        QFile f(QDir(steamapps_dir.path()).filePath(filename));
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        f.write(content);
        f.close();
    };

    // Installed game (StateFlags 4) with nested block "name" and escaped quote in top-level "name"
    write_acf(QStringLiteral("appmanifest_1001.acf"),
        "\"AppState\"\n"
        "{\n"
        "\t\"appid\"\t\t\"1001\"\n"
        "\t\"UserConfig\"\n"
        "\t{\n"
        "\t\t\"name\"\t\t\"Wrong Nested Name\"\n"
        "\t}\n"
        "\t\"name\"\t\t\"Game \\\"Quoted\\\" Edition\"\n"
        "\t\"StateFlags\"\t\t\"4\"\n"
        "}\n");

    // Installed + update required (StateFlags 6 = 4 | 2) -> must still be included
    write_acf(QStringLiteral("appmanifest_1002.acf"),
        "\"AppState\"\n"
        "{\n"
        "\t\"appid\"\t\t\"1002\"\n"
        "\t\"name\"\t\t\"Update Queued Game\"\n"
        "\t\"StateFlags\"\t\t\"6\"\n"
        "}\n");

    // Uninstalled/downloading manifest (StateFlags 1026) -> must be skipped
    write_acf(QStringLiteral("appmanifest_1003.acf"),
        "\"AppState\"\n"
        "{\n"
        "\t\"appid\"\t\t\"1003\"\n"
        "\t\"name\"\t\t\"Incomplete Download\"\n"
        "\t\"StateFlags\"\t\t\"1026\"\n"
        "}\n");

    providers::SearchContext sctx(QStringList {});
    model::Collection& coll = *sctx.get_or_create_collection(QStringLiteral("Steam"));
    const providers::steam::Gamelist gamelist(QStringLiteral("Steam"));
    const HashMap<QString, model::Game*> found = gamelist.find_in(
        QStringLiteral("steam"), steamapps_dir.path(), coll, sctx);

    QCOMPARE(found.size(), static_cast<size_t>(2));
    QVERIFY(found.count(QStringLiteral("1001")) == 1);
    QCOMPARE(found.at(QStringLiteral("1001"))->title(), QStringLiteral("Game \"Quoted\" Edition"));
    QVERIFY(found.count(QStringLiteral("1002")) == 1);
    QCOMPARE(found.at(QStringLiteral("1002"))->title(), QStringLiteral("Update Queued Game"));
    QVERIFY(found.count(QStringLiteral("1003")) == 0);
}

void test_GameDataCache::steam_metadata_cache_html_mp4_and_negative()
{
    const QString cache_dir = paths::writableCacheDir() + QStringLiteral("/steam");
    QVERIFY(QDir().mkpath(cache_dir));

    auto write_cache = [&](const QString& entry, const QByteArray& bytes) {
        QFile f(cache_dir + QChar('/') + entry + QStringLiteral(".json"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        QCOMPARE(f.write(bytes), static_cast<qint64>(bytes.size()));
    };

    const QString appid = QStringLiteral("999001");
    const QByteArray sample_json =
        R"({
            "999001": {
                "success": true,
                "data": {
                    "name": "Test Steam Game",
                    "short_description": "<p>Short &amp; <b>bold</b></p>",
                    "about_the_game": "Line 1<br>Line 2 &#39;ok&#39;",
                    "genres": [ {}, { "description": "Action" } ],
                    "screenshots": [ {}, { "path_thumbnail": "https://cdn.example/shot1.jpg" } ],
                    "movies": [ {}, { "mp4": { "480": "https://cdn.example/trailer480.mp4" } } ]
                }
            }
        })";

    write_cache(appid, sample_json);
    model::Game game(QStringLiteral("App #999001"));
    const providers::steam::Metadata meta(QStringLiteral("Steam"));
    QVERIFY(meta.fill_from_cache(appid, game));
    QCOMPARE(game.title(), QStringLiteral("Test Steam Game"));
    QCOMPARE(game.summary(), QStringLiteral("Short & bold"));
    QCOMPARE(game.description(), QStringLiteral("Line 1\nLine 2 'ok'"));
    QCOMPARE(game.genreListConst(), QStringList { QStringLiteral("Action") });
    QCOMPARE(game.assets().screenshotList(), QStringList { QStringLiteral("https://cdn.example/shot1.jpg") });
    QCOMPARE(game.assets().videoList(), QStringList { QStringLiteral("https://cdn.example/trailer480.mp4") });

    // Negative cache entry (success: false) must be recognized as cached
    const QString delisted_id = QStringLiteral("999002");
    write_cache(delisted_id, R"({"999002":{"success":false}})");
    model::Game delisted(QStringLiteral("Delisted"));
    QVERIFY(meta.fill_from_cache(delisted_id, delisted));

    QFile::remove(cache_dir + QChar('/') + appid + QStringLiteral(".json"));
    QFile::remove(cache_dir + QChar('/') + delisted_id + QStringLiteral(".json"));
}

void test_GameDataCache::gog_metadata_cache_partial_and_html()
{
    const QString cache_dir = paths::writableCacheDir() + QStringLiteral("/gog");
    QVERIFY(QDir().mkpath(cache_dir));

    auto write_cache = [&](const QString& entry, const QByteArray& bytes) {
        QFile f(cache_dir + QChar('/') + entry + QStringLiteral(".json"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        QCOMPARE(f.write(bytes), static_cast<qint64>(bytes.size()));
    };

    const QString gogid = QStringLiteral("1207658924");
    const QByteArray api_json =
        R"({
            "title": "GOG Classic",
            "description": {
                "lead": "<p>Lead &amp; intro</p>",
                "full": "Full<br/>body"
            },
            "images": {
                "logo": "//images.gog.com/logo.png"
            }
        })";
    const QByteArray empty_embed_json = R"({"products":[]})";

    const QString api_path = cache_dir + QChar('/') + gogid + QStringLiteral("_api.json");
    const QString embed_path = cache_dir + QChar('/') + gogid + QStringLiteral("_embed.json");
    write_cache(gogid + QStringLiteral("_api"), api_json);
    QFile::remove(embed_path);

    const providers::gog::Metadata meta(QStringLiteral("GOG"));
    {
        model::Game game(gogid);
        const auto status = meta.fill_from_cache(gogid, game);
        QVERIFY(status.api_cached);
        QVERIFY(!status.embed_cached);
        QVERIFY(!status.complete());
        QCOMPARE(game.title(), QStringLiteral("GOG Classic"));
        QCOMPARE(game.summary(), QStringLiteral("Lead & intro"));
        QCOMPARE(game.description(), QStringLiteral("Full\nbody"));
        QCOMPARE(game.assets().boxFront(), QStringLiteral("https://images.gog.com/logo.png"));
    }

    write_cache(gogid + QStringLiteral("_embed"), empty_embed_json);
    {
        model::Game game(gogid);
        const auto status = meta.fill_from_cache(gogid, game);
        QVERIFY(status.api_cached);
        QVERIFY(status.embed_cached);
        QVERIFY(status.complete());
    }

    QFile::remove(api_path);
    QFile::remove(embed_path);
}

void test_GameDataCache::parentless_game_does_not_leave_dangling_file_in_cache_save()
{
    providers::SearchContext sctx(QStringList {});
    model::Collection& coll = *sctx.get_or_create_collection(QStringLiteral("LiveColl"));
    model::Game& live_game = *sctx.create_game_for(coll);
    live_game.setTitle(QStringLiteral("Live Game"));
    sctx.game_add_uri(live_game, QStringLiteral("test:live"));

    // Create a parentless game (not attached to any collection) with filepath and URI entries.
    // finalize() deletes it and must purge its GameFile* entries before GameDataCache::save().
    model::Game& orphan = *sctx.create_game();
    orphan.setTitle(QStringLiteral("Orphan Game"));
    sctx.game_add_filepath(orphan, QStringLiteral("/tmp/orphan/game.rom"));
    sctx.game_add_uri(orphan, QStringLiteral("test:orphan"));

    const auto [collections, games] = sctx.finalize(this->thread());
    QCOMPARE(games.size(), 1);
    QVERIFY(sctx.game_by_uri(QStringLiteral("test:orphan")) == nullptr);
    QVERIFY(sctx.game_by_filepath(QStringLiteral("/tmp/orphan/game.rom")) == nullptr);

    const std::vector<providers::Provider*> no_providers;
    GameDataCache::save(sctx, no_providers, collections, games);

    providers::SearchContext restored(QStringList {});
    QVERIFY(GameDataCache::load(restored, no_providers));
    QVERIFY(restored.game_by_uri(QStringLiteral("test:live")) != nullptr);
    QVERIFY(restored.game_by_uri(QStringLiteral("test:orphan")) == nullptr);

    const auto [restored_colls, restored_games] = restored.finalize(this->thread());
    QCOMPARE(restored_games.size(), 1);
    QCOMPARE(restored_games.at(0)->title(), QStringLiteral("Live Game"));

    qDeleteAll(restored_games);
    qDeleteAll(restored_colls);
    qDeleteAll(games);
    qDeleteAll(collections);
}

void test_GameDataCache::pre_scan_fingerprint_detects_mid_scan_change()
{
    providers::SearchContext sctx(QStringList {});
    model::Collection& coll = *sctx.get_or_create_collection(QStringLiteral("FPColl"));
    model::Game& game = *sctx.create_game_for(coll);
    game.setTitle(QStringLiteral("FP Game"));
    sctx.game_add_uri(game, QStringLiteral("fp:1"));

    const auto [collections, games] = sctx.finalize(this->thread());
    const std::vector<providers::Provider*> no_providers;

    // Saving with a pre-scan fingerprint that differs from the current fingerprint
    // must cause the next load() to treat the cache as stale.
    GameDataCache::save(sctx, no_providers, collections, games, QStringLiteral("stale-pre-scan-fp"));

    providers::SearchContext load_sctx(QStringList {});
    QVERIFY(!GameDataCache::load(load_sctx, no_providers));

    const QString live_fp = GameDataCache::buildFingerprint(sctx, no_providers);
    GameDataCache::save(sctx, no_providers, collections, games, live_fp);
    QVERIFY(GameDataCache::load(load_sctx, no_providers, live_fp));

    const auto [loaded_colls, loaded_games] = load_sctx.finalize(this->thread());
    qDeleteAll(loaded_games);
    qDeleteAll(loaded_colls);
    qDeleteAll(games);
    qDeleteAll(collections);
}

void test_GameDataCache::es2_favorite_playstats_and_fingerprint_survive_cache()
{
    const QString es_dir = QDir(paths::homePath()).filePath(QStringLiteral(".emulationstation"));
    const QString roms_dir = QDir(paths::homePath()).filePath(QStringLiteral("es_roms_cache_test"));
    QVERIFY(QDir().mkpath(es_dir));
    QVERIFY(QDir().mkpath(roms_dir));

    const QString systems_cfg = QDir(es_dir).filePath(QStringLiteral("es_systems.cfg"));
    {
        QFile f(systems_cfg);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        const QString xml = QStringLiteral(
            "<systemList><system>"
            "<name>snes</name><fullname>SNES</fullname>"
            "<path>%1</path><extension>.smc</extension><command>retroarch %ROM%</command>"
            "</system></systemList>").arg(roms_dir);
        f.write(xml.toUtf8());
    }
    const QString gamelist_xml = QDir(roms_dir).filePath(QStringLiteral("gamelist.xml"));
    {
        QFile f(gamelist_xml);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        f.write("<gameList><game><path>./chrono.smc</path><name>Chrono Trigger</name></game></gameList>");
    }

    providers::es2::Es2Provider es2_provider;
    const std::vector<providers::Provider*> provider_list { &es2_provider };

    providers::SearchContext sctx(QStringList {});
    const QString fp_before = GameDataCache::buildFingerprint(sctx, provider_list);

    model::Collection& coll = *sctx.get_or_create_collection(QStringLiteral("SNES"));
    model::Game& game = *sctx.create_game_for(coll);
    game.setTitle(QStringLiteral("Chrono Trigger"));
    model::GameFile* const gf = sctx.game_add_filepath(game, QDir(roms_dir).filePath(QStringLiteral("chrono.smc")));
    QVERIFY(gf != nullptr);

    const QDateTime last_played = QDateTime(QDate(2026, 1, 15), QTime(12, 30, 0), Qt::UTC);
    game.setFavorite(true);
    sctx.mark_cached_favorite(game);
    gf->update_playstats(4, 1800, last_played);
    sctx.record_cached_playstats(*gf, 4, 1800, last_played);

    const auto [collections, games] = sctx.finalize(this->thread());
    GameDataCache::save(sctx, provider_list, collections, games, fp_before);

    // Restoring from cache must preserve ES2 favorite and playstats
    providers::SearchContext restored(QStringList {});
    QVERIFY(GameDataCache::load(restored, provider_list, fp_before));
    const auto [restored_colls, restored_games] = restored.finalize(this->thread());
    QCOMPARE(restored_games.size(), 1);
    QCOMPARE(restored_games.at(0)->isFavorite(), true);
    QCOMPARE(restored_games.at(0)->playCount(), 4);
    QCOMPARE(restored_games.at(0)->playTime(), 1800);
    QCOMPARE(restored_games.at(0)->lastPlayed(), last_played);

    // Modifying ES2 gamelist.xml must invalidate the cache fingerprint
    {
        QFile f(gamelist_xml);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        f.write("<gameList><game><path>./chrono.smc</path><name>Chrono Trigger Updated</name><favorite>true</favorite></game></gameList>");
    }
    const QString fp_after = GameDataCache::buildFingerprint(sctx, provider_list);
    QVERIFY(fp_before != fp_after);

    qDeleteAll(restored_games);
    qDeleteAll(restored_colls);
    qDeleteAll(games);
    qDeleteAll(collections);
    QFile::remove(gamelist_xml);
    QFile::remove(systems_cfg);
}

#ifdef Q_OS_LINUX
void test_GameDataCache::native_gog_registers_gog_uri_for_heroic_favorites()
{
    QTemporaryDir gog_root;
    QVERIFY(gog_root.isValid());

    const QString game_dir = QDir(gog_root.path()).filePath(QStringLiteral("NativeWithId"));
    QVERIFY(QDir().mkpath(game_dir));
    const QString start_sh = QDir(game_dir).filePath(QStringLiteral("start.sh"));
    write_executable_script(start_sh);
    {
        QFile info(QDir(game_dir).filePath(QStringLiteral("goggame-777888.info")));
        QVERIFY(info.open(QIODevice::WriteOnly | QIODevice::Text));
        info.write(R"({"gameId":"777888","rootGameId":"777888","name":"Native GOG URI Game"})");
    }

    providers::SearchContext sctx(QStringList {});
    model::Collection& coll = *sctx.get_or_create_collection(QStringLiteral("GOG"));
    HashMap<QString, std::vector<QString>> opts;
    opts.emplace(QStringLiteral("directories"), std::vector<QString> { gog_root.path() });

    const providers::gog::Gamelist gamelist(QStringLiteral("GOG"));
    const HashMap<QString, model::Game*> found = gamelist.find(opts, coll, sctx);
    QVERIFY(found.find(QStringLiteral("777888")) != found.cend());
    QVERIFY(sctx.game_by_uri(QStringLiteral("gog:777888")) != nullptr);
    QVERIFY(sctx.game_by_filepath(start_sh) != nullptr);
    QCOMPARE(sctx.game_by_uri(QStringLiteral("gog:777888")), sctx.game_by_filepath(start_sh));

    const auto [collections, games] = sctx.finalize(this->thread());
    qDeleteAll(games);
    qDeleteAll(collections);
}
#endif


QTEST_MAIN(test_GameDataCache)
#include "test_GameDataCache.moc"
