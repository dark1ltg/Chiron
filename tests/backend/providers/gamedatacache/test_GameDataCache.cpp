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

#include "Paths.h"
#include "model/gaming/Assets.h"
#include "model/gaming/Collection.h"
#include "model/gaming/Game.h"
#include "model/gaming/GameFile.h"
#include "providers/GameDataCache.h"
#include "providers/ProviderUtils.h"
#include "providers/SearchContext.h"
#include "providers/gog/GogGamelist.h"
#include "providers/gog/GogMetadata.h"
#include "providers/gog/GogProvider.h"
#include "providers/pegasus_favorites/Favorites.h"
#include "providers/steam/SteamGamelist.h"
#include "providers/steam/SteamMetadata.h"


class test_GameDataCache : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void uri_games_survive_restore();
    void failed_downloads_skip_cache_save();
#ifdef Q_OS_LINUX
    void native_gog_fingerprint_invalidates_on_change();
    void gog_five_line_gameinfo_id_parsed();
#endif
    void steam_manifest_parsing_and_stateflags();
    void steam_metadata_cache_html_mp4_and_negative();
    void gog_metadata_cache_partial_and_html();
};


void test_GameDataCache::initTestCase()
{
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


QTEST_MAIN(test_GameDataCache)
#include "test_GameDataCache.moc"
