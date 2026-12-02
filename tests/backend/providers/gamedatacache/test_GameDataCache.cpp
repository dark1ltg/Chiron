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

#include "model/gaming/Collection.h"
#include "model/gaming/Game.h"
#include "model/gaming/GameFile.h"
#include "providers/GameDataCache.h"
#include "providers/SearchContext.h"
#include "providers/pegasus_favorites/Favorites.h"


class test_GameDataCache : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void uri_games_survive_restore();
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


QTEST_MAIN(test_GameDataCache)
#include "test_GameDataCache.moc"
