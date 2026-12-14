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


#include "SearchContext.h"

#include "AppSettings.h"
#include "Log.h"
#include "model/gaming/Collection.h"
#include "model/gaming/Game.h"
#include "model/gaming/GameFile.h"
#include "utils/DiskCachedNAM.h"
#include "utils/PathTools.h"
#include "utils/StdHelpers.h"

#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSslSocket>
#include <QThread>


namespace {
QStringList read_game_dirs()
{
    QStringList game_dirs;

    AppSettings::parse_gamedirs([&game_dirs](const QString& line){
        const QFileInfo finfo(line);
        if (finfo.isDir())
            game_dirs.append(::clean_abs_path(finfo));
    });

    game_dirs.removeDuplicates();
    return game_dirs;
}
} // namespace


namespace providers {
SearchContext::SearchContext(QObject* parent)
    : SearchContext(read_game_dirs(), parent)
{}

SearchContext::SearchContext(QStringList game_dirs, QObject* parent)
    : QObject(parent)
    , m_root_game_dirs(std::move(game_dirs))
    , m_pending_downloads(0)
    , m_failed_downloads(0)
{}

SearchContext::~SearchContext()
{
    abort_downloads();
    if (!m_finalized) {
        std::vector<model::Game*> owned_games;
        for (model::Game* g : m_parentless_games)
            owned_games.emplace_back(g);
        for (const auto& pair : m_collection_games) {
            for (model::Game* g : pair.second)
                owned_games.emplace_back(g);
        }
        for (const auto& pair : m_game_entries)
            owned_games.emplace_back(pair.first);
        VEC_REMOVE_DUPLICATES(owned_games);
        for (model::Game* g : owned_games)
            delete g;

        for (const auto& pair : m_collections)
            delete pair.second;
    }
}

SearchContext& SearchContext::pegasus_add_game_dir(QString path)
{
    m_pegasus_game_dirs.append(std::move(path));
    m_pegasus_game_dirs.removeDuplicates();  // TODO: optimize?
    return *this;
}

model::Collection* SearchContext::get_or_create_collection(const QString& name)
{
    const auto it = m_collections.find(name);
    if (it != m_collections.cend())
        return it->second;

    auto* const new_ptr = new model::Collection(name);
    m_collections.emplace(name, new_ptr);
    return new_ptr;
}

model::Game* SearchContext::create_game_for(model::Collection& collection)
{
    auto* const game_ptr = new model::Game();
    (*game_ptr)
        .setLaunchCmd(collection.commonLaunchCmd())
        .setLaunchWorkdir(collection.commonLaunchWorkdir())
        .setLaunchCmdBasedir(collection.commonLaunchCmdBasedir());

    m_collection_games[&collection].emplace_back(game_ptr);
    return game_ptr;
}

model::Game* SearchContext::create_game()
{
    auto* const game_ptr = new model::Game();
    m_parentless_games.emplace_back(game_ptr);
    return game_ptr;
}

std::vector<model::Game*> SearchContext::games_by_slug(const QString& slug) const
{
    std::vector<model::Game*> found_games;
    for (const auto& pair : m_game_entries) {
        if (pair.first->slug() == slug) 
            found_games.emplace_back(pair.first);
    }
    return found_games;
}

model::Game* SearchContext::game_by_filepath(const QString& can_path) const
{
    model::GameFile* const entry_ptr = gamefile_by_filepath(can_path);
    return entry_ptr
        ? entry_ptr->parentGame()
        : nullptr;
}

model::Game* SearchContext::game_by_uri(const QString& uri) const
{
    model::GameFile* const entry_ptr = gamefile_by_uri(uri);
    return entry_ptr
        ? entry_ptr->parentGame()
        : nullptr;
}

model::GameFile* SearchContext::gamefile_by_filepath(const QString& can_path) const
{
    const auto it = m_filepath_to_gamefile.find(can_path);
    return it != m_filepath_to_gamefile.cend()
        ? it->second
        : nullptr;
}

model::GameFile* SearchContext::gamefile_by_uri(const QString& uri) const
{
    const auto it = m_uri_to_gamefile.find(uri);
    return it != m_uri_to_gamefile.cend()
        ? it->second
        : nullptr;
}

model::GameFile* SearchContext::game_add_filepath(model::Game& game, QString can_path)
{
    model::GameFile* const registered_ptr = gamefile_by_filepath(can_path);
    if (registered_ptr)
        return registered_ptr;

    auto* const entry_ptr = new model::GameFile(can_path, game);
    m_game_entries[&game].emplace_back(entry_ptr);
    m_filepath_to_gamefile.emplace(can_path, entry_ptr);

    if (game.title().isEmpty()) {
        game.setTitle(entry_ptr->name())
            .setSortBy(entry_ptr->name());
    }

    return entry_ptr;
}

model::GameFile* SearchContext::game_add_uri(model::Game& game, QString uri)
{
    model::GameFile* const registered_ptr = gamefile_by_uri(uri);
    if (registered_ptr)
        return registered_ptr;

    auto* const entry_ptr = new model::GameFile(uri, game);
    entry_ptr->setUri(uri);
    m_game_entries[&game].emplace_back(entry_ptr);
    m_uri_to_gamefile.emplace(uri, entry_ptr);
    m_filepath_to_gamefile.emplace(::clean_abs_path(entry_ptr->fileinfo()), entry_ptr); // backwards compatibility with old relative path database
    return entry_ptr;
}

void SearchContext::game_add_filepath_alias(model::GameFile& entry, QString can_path)
{
    if (can_path.isEmpty())
        return;
    m_filepath_to_gamefile.emplace(std::move(can_path), &entry);
}

void SearchContext::game_add_uri_alias(model::GameFile& entry, QString uri)
{
    if (uri.isEmpty() || uri == entry.uri())
        return;
    m_uri_to_gamefile.emplace(std::move(uri), &entry);
}

SearchContext& SearchContext::game_add_to(model::Game& game, model::Collection& collection)
{
    m_collection_games[&collection].emplace_back(&game);
    VEC_REMOVE_VALUE(m_parentless_games, &game);

    if (game.launchCmd().isEmpty())
        game.setLaunchCmd(collection.commonLaunchCmd());
    if (game.launchWorkdir().isEmpty())
        game.setLaunchWorkdir(collection.commonLaunchWorkdir());
    if (game.launchCmdBasedir().isEmpty())
        game.setLaunchCmdBasedir(collection.commonLaunchCmdBasedir());

    return *this;
}

void SearchContext::mark_cached_favorite(const model::Game& game)
{
    m_cached_favorites.insert(&game);
}

bool SearchContext::is_cached_favorite(const model::Game& game) const
{
    return m_cached_favorites.count(&game) != 0;
}

void SearchContext::record_cached_playstats(
    const model::GameFile& file,
    int play_count,
    qint64 play_time,
    const QDateTime& last_played)
{
    CachedPlayStats& stats = m_cached_playstats[&file];
    stats.play_count += play_count;
    stats.play_time += play_time;
    if (last_played.isValid() && (!stats.last_played.isValid() || last_played > stats.last_played))
        stats.last_played = last_played;
}

const SearchContext::CachedPlayStats* SearchContext::cached_playstats_for(const model::GameFile* file) const
{
    if (!file)
        return nullptr;
    const auto it = m_cached_playstats.find(file);
    return it != m_cached_playstats.cend() ? &it->second : nullptr;
}

void SearchContext::finalize_cleanup_games()
{
    // remove parentless games and purge any references to their GameFile children before deleting
    std::unordered_set<const model::Game*> deleted_games;
    for (model::Game* const game_ptr : m_parentless_games) {
        Log::warning(LOGMSG("The game '%1' does not belong to any collections, ignored").arg(game_ptr->title()));
        deleted_games.insert(game_ptr);
        m_game_entries.erase(game_ptr);
        m_cached_favorites.erase(game_ptr);
    }

    if (!deleted_games.empty()) {
        auto erase_map = [&deleted_games](HashMap<QString, model::GameFile*>& map) {
            for (auto it = map.begin(); it != map.end();) {
                if (it->second && deleted_games.count(it->second->parentGame()) != 0)
                    it = map.erase(it);
                else
                    ++it;
            }
        };
        erase_map(m_filepath_to_gamefile);
        erase_map(m_uri_to_gamefile);
        for (auto it = m_cached_playstats.begin(); it != m_cached_playstats.end();) {
            if (it->first && deleted_games.count(it->first->parentGame()) != 0)
                it = m_cached_playstats.erase(it);
            else
                ++it;
        }
    }

    for (model::Game* const game_ptr : m_parentless_games)
        delete game_ptr;
    m_parentless_games.clear();

    // Remove and delete entryless games
    std::vector<model::Game*> entryless_games;
    for (auto& pair : m_collection_games) {
        std::vector<model::Game*>& game_list = pair.second;
        for (model::Game* const ptr : game_list) {
            if (m_game_entries.count(ptr) == 0)
                entryless_games.emplace_back(ptr);
        }
        VEC_REMOVE_IF(game_list, [this](model::Game* const ptr){ return m_game_entries.count(ptr) == 0; });
    }
    VEC_REMOVE_DUPLICATES(entryless_games);
    for (model::Game* const game_ptr : entryless_games) {
        m_cached_favorites.erase(game_ptr);
        delete game_ptr;
    }

    // Remove empty game lists
    std::vector<model::Collection*> empty_list_keys;
    empty_list_keys.reserve(m_collection_games.size());
    for (auto& pair : m_collection_games) {
        if (pair.second.empty())
            empty_list_keys.push_back(pair.first);
    }
    for (model::Collection* const key : empty_list_keys)
        m_collection_games.erase(key);
}

void SearchContext::finalize_cleanup_collections()
{
    std::vector<model::Collection*> deleted_collections;

    // Find gameless collections
    for (const auto& pair : m_collections) {
        model::Collection* const coll_ptr = pair.second;

        const auto game_list_it = m_collection_games.find(coll_ptr);
        if (game_list_it != m_collection_games.cend())
            continue;

        Log::warning(LOGMSG("The collection '%1' has no valid games, ignored").arg(pair.first));
        deleted_collections.emplace_back(coll_ptr);
    }

    // Remove invalid collections
    for (model::Collection* const coll_ptr : deleted_collections) {
        m_collections.erase(coll_ptr->name());
        delete coll_ptr;
    }
}

void SearchContext::finalize_apply_lists()
{
    // Apply game entries
    for (auto& pair : m_game_entries) {
        Q_ASSERT(!pair.second.empty());
        pair.first->setFiles(std::move(pair.second));
    }

    // Apply collections to games
    HashMap<model::Game*, std::vector<model::Collection*>> game_collections;
    for (const auto& pair : m_collection_games) {
        for (model::Game* const game_ptr : pair.second)
            game_collections[game_ptr].emplace_back(pair.first);
    }
    for (auto& pair : game_collections) {
        VEC_REMOVE_DUPLICATES(pair.second);
        pair.first->setCollections(std::move(pair.second));
    }

    // Apply games to collections
    for (auto& pair : m_collection_games) {
        VEC_REMOVE_DUPLICATES(pair.second);
        pair.first->setGames(std::move(pair.second));
    }
}

std::pair<std::vector<model::Collection*>, std::vector<model::Game*>> SearchContext::finalize(QObject* const parent)
{
    // TODO: C++17

    finalize_cleanup_games();
    finalize_cleanup_collections();
    finalize_apply_lists();


    std::vector<model::Game*> games;
    games.reserve(m_game_entries.size());

    for (const auto& pair : m_game_entries) {
        model::Game& game = *pair.first;

        game.developerList().removeDuplicates();
        game.publisherList().removeDuplicates();
        game.genreList().removeDuplicates();
        game.tagList().removeDuplicates();

        games.emplace_back(pair.first);
    }
    if (parent) {
        const bool same_thread = parent->thread() == QThread::currentThread();
        for (model::Game* game : games) {
            game->moveToThread(parent->thread());
            if (same_thread)
                game->setParent(parent);
        }
    }


    std::vector<model::Collection*> collections;
    collections.reserve(m_collections.size());
    for (auto& pair : m_collections)
        collections.emplace_back(pair.second);

    if (parent) {
        const bool same_thread = parent->thread() == QThread::currentThread();
        for (model::Collection* coll : collections) {
            coll->moveToThread(parent->thread());
            if (same_thread)
                coll->setParent(parent);
        }
    }


    std::sort(collections.begin(), collections.end(), model::sort_collections);
    std::sort(games.begin(), games.end(), model::sort_games);
    m_finalized = true;

    return std::make_pair(std::move(collections), std::move(games));
}


SearchContext& SearchContext::enable_network()
{
    Q_ASSERT(!m_netman);

    if (!QSslSocket::supportsSsl()) {
        Log::warning(LOGMSG("Secure connection (SSL) support not available, downloading metadata is not possible"));
        return *this;
    }

    // Use a separate cache subdir from the GUI QML engine to avoid cross-thread
    // QNetworkDiskCache races on the same files.
    m_netman = utils::create_disc_cached_nam(this, QLatin1String("netcache-scan"));
    return *this;
}

bool SearchContext::has_network() const
{
    return !!m_netman;
}

bool SearchContext::has_pending_downloads() const
{
    return m_pending_downloads > 0;
}

void SearchContext::mark_download_failed()
{
    m_failed_downloads++;
}

bool SearchContext::has_failed_downloads() const
{
    return m_failed_downloads.load() > 0;
}

size_t SearchContext::failed_download_count() const
{
    return m_failed_downloads.load();
}

void SearchContext::abort_downloads()
{
    m_aborted = true;
    if (!m_download_queue.empty()) {
        const size_t dropped = m_download_queue.size();
        m_download_queue.clear();
        m_pending_downloads -= dropped;
    }
    const auto replies = std::move(m_active_replies);
    m_active_replies.clear();
    for (const QPointer<QNetworkReply>& reply : replies) {
        if (reply && !reply->isFinished())
            reply->abort();
    }
}

void SearchContext::pump_download_queue()
{
    static constexpr size_t MAX_CONCURRENT_DOWNLOADS = 4;

    if (m_aborted || !m_netman)
        return;

    while (m_inflight_downloads < MAX_CONCURRENT_DOWNLOADS && !m_download_queue.empty()) {
        QueuedDownload next = std::move(m_download_queue.front());
        m_download_queue.pop_front();

        QNetworkRequest request(next.url);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
#if (QT_VERSION >= QT_VERSION_CHECK(5, 15, 0))
        request.setTransferTimeout(10000);
#endif

        m_inflight_downloads++;
        QNetworkReply* const reply = m_netman->get(request);
        m_active_replies.emplace_back(reply);

        auto callback = std::move(next.callback);
        QObject::connect(reply, &QNetworkReply::finished,
            this, [this, reply, callback]{
                if (m_inflight_downloads > 0)
                    m_inflight_downloads--;
                if (!m_aborted)
                    callback(reply);
                reply->deleteLater();
                m_pending_downloads--;
                emit downloadCompleted();
                pump_download_queue();
            });
    }
}

SearchContext& SearchContext::schedule_download(
    const QUrl& url,
    const std::function<void(QNetworkReply* const)>& on_finish_callback)
{
    Q_ASSERT(m_netman);
    Q_ASSERT(url.isValid());
    if (m_aborted)
        return *this;

    m_pending_downloads++;
    m_download_queue.push_back({ url, on_finish_callback });
    emit downloadScheduled();
    pump_download_queue();

    return *this;
}
} // namespace providers
