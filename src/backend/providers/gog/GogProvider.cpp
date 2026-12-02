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


#include "GogProvider.h"

#include "Log.h"
#include "GogGamelist.h"
#include "GogMetadata.h"
#include "providers/SearchContext.h"

#include <QSslSocket>


namespace {
HashMap<QString, providers::gog::Metadata::CacheStatus> fill_metadata_from_cache(
    HashMap<QString, model::Game*>& gogid_game_map,
    const providers::gog::Metadata& metahelper)
{
    HashMap<QString, providers::gog::Metadata::CacheStatus> pending_status;
    std::vector<QString> found_gogids;
    found_gogids.reserve(gogid_game_map.size());

    for (const auto& entry : gogid_game_map) {
        const QString& gogid = entry.first;
        model::Game& game = *entry.second;

        const auto status = metahelper.fill_from_cache(gogid, game);
        if (status.complete())
            found_gogids.emplace_back(gogid);
        else
            pending_status.emplace(gogid, status);
    }

    for (const QString& gogid : found_gogids)
        gogid_game_map.erase(gogid);

    return pending_status;
}

void fill_metadata_from_network(
    const HashMap<QString, model::Game*>& gogid_game_map,
    const HashMap<QString, providers::gog::Metadata::CacheStatus>& pending_status,
    const providers::gog::Metadata& metahelper,
    providers::SearchContext& sctx)
{
    if (gogid_game_map.empty())
        return;

    if (!sctx.has_network())
        return;

    for (const auto& entry : gogid_game_map) {
        const QString& gogid = entry.first;
        model::Game* const game = entry.second;
        const auto it = pending_status.find(gogid);
        const auto status = (it != pending_status.cend())
            ? it->second
            : providers::gog::Metadata::CacheStatus {};
        metahelper.fill_from_network(gogid, *game, sctx, status);
    }
}
} // namespace


namespace providers {
namespace gog {

GogProvider::GogProvider(QObject* parent)
    : Provider(QLatin1String("gog"), QStringLiteral("GOG"), PROVIDER_FLAG_CACHEABLE, parent)
{}

Provider& GogProvider::run(SearchContext& sctx)
{
    model::Collection& collection = *sctx.get_or_create_collection(QStringLiteral("GOG"));

    HashMap<QString, model::Game*> gogid_game_map = Gamelist(display_name()).find(options(), collection, sctx);
    if (gogid_game_map.empty())
        return *this;

    const Metadata metahelper(display_name());
    const auto pending_status = fill_metadata_from_cache(gogid_game_map, metahelper);
    fill_metadata_from_network(gogid_game_map, pending_status, metahelper, sctx);

    return *this;
}

} // namespace gog
} // namespace providers
