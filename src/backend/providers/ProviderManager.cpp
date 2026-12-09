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


#include "ProviderManager.h"

#include "AppSettings.h"
#include "GameDataCache.h"
#include "Log.h"
#include "Provider.h"
#include "SearchContext.h"
#include "model/gaming/Collection.h"
#include "model/gaming/Game.h"

#include <QtConcurrent/QtConcurrent>

using ProviderPtr = providers::Provider*;


namespace {
std::vector<ProviderPtr> enabled_providers()
{
    std::vector<ProviderPtr> out;
    for (const auto& provider : AppSettings::providers()) {
        if (provider->enabled())
            out.emplace_back(provider.get());
    }
    return out;
}
} // namespace


ProviderManager::ProviderManager(QObject* parent)
    : QObject(parent)
{
    for (const auto& provider : AppSettings::providers()) {
        connect(provider.get(), &providers::Provider::progressChanged,
                this, &ProviderManager::onProviderProgressChanged, Qt::DirectConnection);
    }
}

ProviderManager::~ProviderManager()
{
    m_aborted.store(true);
    emit abortRequested();
    m_future.waitForFinished();

    for (model::Game* game : m_found_games) {
        if (game && !game->parent())
            delete game;
    }
    for (model::Collection* coll : m_found_collections) {
        if (coll && !coll->parent())
            delete coll;
    }
}

void ProviderManager::run(const bool force_refresh)
{
    if (m_future.isRunning())
        return;

    m_aborted.store(false);
    for (model::Game* game : m_found_games) {
        if (game && !game->parent())
            delete game;
    }
    for (model::Collection* coll : m_found_collections) {
        if (coll && !coll->parent())
            delete coll;
    }
    m_found_games.clear();
    m_found_collections.clear();

    // Emit synchronously so UI state flips before the worker starts (and before
    // Backend::clearGameData when callers mark the scanner running first).
    emit scanStarted();

    m_future = QtConcurrent::run([this, force_refresh]{
        providers::SearchContext sctx;
        sctx.enable_network();

        QElapsedTimer run_timer;
        run_timer.start();

        const std::vector<ProviderPtr> providers = enabled_providers();
        const QString cache_fingerprint = GameDataCache::buildFingerprint(sctx, providers);

        if (!force_refresh && GameDataCache::load(sctx, providers, cache_fingerprint)) {
            Log::info(LOGMSG("Skipping full scan due to game index cache"));

            for (const ProviderPtr& provider : providers) {
                if (m_aborted.load())
                    return;
                if (provider->flags() & providers::PROVIDER_FLAG_CACHEABLE)
                    continue;

                Log::info(LOGMSG("Running lightweight provider after cache restore: %1")
                    .arg(provider->display_name()));
                provider->run(sctx);
            }

            if (m_aborted.load())
                return;

            QElapsedTimer finalize_timer;
            finalize_timer.start();
            // TODO: C++17
            std::tie(m_found_collections, m_found_games) = sctx.finalize(this);
            Log::info(LOGMSG("Game list cache restore took %1ms").arg(finalize_timer.elapsed()));

            m_current_progress = 1.f;
            m_current_stage = QString();
            emit scanProgressChanged(m_current_progress, m_current_stage);
            emit scanFinished();
            return;
        }
        
        size_t progress_sections = providers.size();
        for (const ProviderPtr provider : providers) {
            if (provider->flags() & providers::PROVIDER_FLAG_HIDE_PROGRESS)
                progress_sections--;
        }

        m_progress_step = 1.f / std::max<size_t>(progress_sections, 1);
        m_current_stage = QString();
        m_current_progress = 0.f;

        for (size_t i = 0; i < providers.size(); i++) {
            if (m_aborted.load()) {
                sctx.abort_downloads();
                return;
            }
            providers::Provider& provider = *providers[i];
            m_current_stage = provider.display_name();
            emit scanProgressChanged(m_current_progress, m_current_stage);

            QElapsedTimer provider_timer;
            provider_timer.start();

            provider.run(sctx);

            Log::info(provider.display_name(), LOGMSG("Finished searching in %1ms")
                .arg(QString::number(provider_timer.restart())));

            const bool has_progress = !(provider.flags() & providers::PROVIDER_FLAG_HIDE_PROGRESS);
            if (has_progress)
                m_current_progress = qMin(1.f, m_current_progress + m_progress_step);
        }
        m_current_progress = 1.f;
        m_current_stage = QString();
        emit scanProgressChanged(m_current_progress, m_current_stage);


        if (sctx.has_pending_downloads()) {
            QElapsedTimer network_timer;
            network_timer.start();

            Log::info(LOGMSG("Waiting for online sources..."));

            QEventLoop loop;
            connect(&sctx, &providers::SearchContext::downloadCompleted,
                    &loop, [&loop, &sctx]{ if (!sctx.has_pending_downloads()) loop.quit(); });
            connect(this, &ProviderManager::abortRequested,
                    &loop, [&loop, &sctx]{ sctx.abort_downloads(); loop.quit(); },
                    Qt::QueuedConnection);
            if (m_aborted.load()) {
                sctx.abort_downloads();
                return;
            }
            if (sctx.has_pending_downloads())
                loop.exec();

            Log::info(LOGMSG("Waiting for online sources took %1ms").arg(network_timer.elapsed()));
        }

        if (m_aborted.load()) {
            sctx.abort_downloads();
            return;
        }

        QElapsedTimer finalize_timer;
        finalize_timer.start();

        // TODO: C++17
        std::tie(m_found_collections, m_found_games) = sctx.finalize(this);

        Log::info(LOGMSG("Game list post-processing took %1ms").arg(finalize_timer.elapsed()));
        GameDataCache::save(sctx, providers, m_found_collections, m_found_games, cache_fingerprint);
        emit scanFinished();
    });
}

void ProviderManager::onProviderProgressChanged(float percent)
{
    if (m_current_stage.isEmpty())
        return;

    const float safe_percent = qBound(0.f, percent, 1.f);
    const float total_progress = qBound(0.f, m_current_progress + m_progress_step * safe_percent, 1.f);
    emit scanProgressChanged(total_progress, m_current_stage);
}


void ProviderManager::onFavoritesChanged(const std::vector<model::Game*>& all_games) const
{
    if (m_future.isRunning())
        return;

    for (const auto& provider : AppSettings::providers())
        provider->onGameFavoriteChanged(all_games);
}

void ProviderManager::onGameLaunched(model::GameFile* const game) const
{
    if (m_future.isRunning())
        return;

    for (const auto& provider : AppSettings::providers())
        provider->onGameLaunched(game);
}

void ProviderManager::onGameFinished(model::GameFile* const game) const
{
    if (m_future.isRunning())
        return;

    for (const auto& provider : AppSettings::providers())
        provider->onGameFinished(game);
}
