// Pegasus Frontend
// Copyright (C) 2017-2019  Mátyás Mustoha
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


#include "PlaytimeStats.h"

#include "Log.h"
#include "Paths.h"
#include "model/gaming/Game.h"
#include "model/gaming/GameFile.h"
#include "providers/SearchContext.h"
#include "utils/PathTools.h"
#include "utils/SqliteDb.h"

#include <QFileInfo>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QtConcurrent/QtConcurrent>


namespace {
const QString SLUG_PREFIX = QStringLiteral("pegasus-slug:");
QString default_db_path()
{
    return paths::writableConfigDir() + QStringLiteral("/stats.db");
}

void print_query_error(const QString& log_tag, const QSqlQuery& query)
{
    const auto error = query.lastError();
    if (error.isValid())
        Log::warning(log_tag, error.text());
}

void on_create_table_fail(const QString& log_tag, QSqlQuery& query)
{
    Log::warning(log_tag, LOGMSG("Failed to create database tables"));
    print_query_error(log_tag, query);
}

bool create_missing_tables(const QString& log_tag, SqliteDb& channel)
{
    if (!channel.hasTable(QStringLiteral("paths"))) {
        QSqlQuery query(channel.db());
        query.prepare(QStringLiteral(
            "CREATE TABLE paths"
              "(" "id INTEGER PRIMARY KEY"
              "," "path TEXT UNIQUE NOT NULL"
            ");"
        ));
        if (!query.exec()) {
            on_create_table_fail(log_tag, query);
            return false;
        }
    }
    if (!channel.hasTable(QStringLiteral("plays"))) {
        QSqlQuery query(channel.db());
        query.prepare(QStringLiteral(
            "CREATE TABLE plays"
              "(" "id INTEGER PRIMARY KEY"
              "," "path_id INTEGER NOT NULL REFERENCES paths(id)"
              "," "start_time INTEGER NOT NULL"
              "," "duration INTEGER NOT NULL"
            ");"
        ));
        if (!query.exec()) {
            on_create_table_fail(log_tag, query);
            return false;
        }
    }

    return true;
}

int get_path_id(QSqlDatabase& db, const QString& log_tag, const QString& game_key, bool insert_on_missing = true)
{
    {
        QSqlQuery query(db);
        query.prepare(QStringLiteral("SELECT id FROM paths WHERE path = ?;"));
        query.addBindValue(game_key);
        if (!query.exec()) {
            print_query_error(log_tag, query);
            return -1;
        }
        if (query.next())
            return query.value(0).toInt();
    }
    // no hit -> insert
    if (insert_on_missing) {
        QSqlQuery query(db);
        query.prepare(QStringLiteral("INSERT INTO paths VALUES(null, ?);"));
        query.addBindValue(game_key);
        if (!query.exec()) {
            print_query_error(log_tag, query);
            return -1;
        }
    }
    if (insert_on_missing) {
        QSqlQuery query(db);
        query.prepare(QStringLiteral("SELECT last_insert_rowid() FROM paths;"));
        if (!query.exec()) {
            print_query_error(log_tag, query);
            return -1;
        }
        if (query.next())
            return query.value(0).toInt();
    }

    return -1;
}

void save_play_entry(QSqlDatabase& db, const QString& log_tag, const int path_id, const QDateTime& start_time, const qint64 duration)
{
    Q_ASSERT(path_id != -1);
    Q_ASSERT(start_time.isValid());
    Q_ASSERT(0 <= duration);

    QSqlQuery query(db);
    query.prepare(QStringLiteral("INSERT INTO plays VALUES(null, ?, ?, ?);"));
    query.addBindValue(path_id);
    query.addBindValue(start_time.toSecsSinceEpoch());
    query.addBindValue(duration);
    if (!query.exec())
        print_query_error(log_tag, query);
}

void migrate_play_entry(QSqlDatabase& db, const QString& log_tag, int old_path_id, int new_path_id)
{
    Q_ASSERT(old_path_id != -1);
    Q_ASSERT(new_path_id != -1);

    // update plays to use new path
    QSqlQuery update_plays_query(db);
    update_plays_query.prepare(QStringLiteral("UPDATE plays SET path_id = ? WHERE path_id = ?;"));
    update_plays_query.addBindValue(new_path_id);
    update_plays_query.addBindValue(old_path_id);
    if (!update_plays_query.exec()) {
        print_query_error(log_tag, update_plays_query);
        return;
    }

    // delete old path
    QSqlQuery delete_path_query(db);
    delete_path_query.prepare(QStringLiteral("DELETE FROM paths WHERE id = ?;"));
    delete_path_query.addBindValue(old_path_id);
    if (!delete_path_query.exec())
        print_query_error(log_tag, delete_path_query);
}

void update_modelgame(model::GameFile* const gamefile, const QDateTime& start_time, const qint64 duration)
{
    Q_ASSERT(gamefile && gamefile->parentGame());
    model::Game* game = gamefile->parentGame();
    if (game->hasSlug()) {
        game->update_playstats(1, duration, start_time.addSecs(duration));
    } else {
        gamefile->update_playstats(1, duration, start_time.addSecs(duration));
    }
}

} // namespace


namespace providers {
namespace playtime {

PlaytimeStats::PlaytimeStats(QObject* parent)
    : PlaytimeStats(default_db_path(), parent)
{}

PlaytimeStats::PlaytimeStats(QString db_path, QObject* parent)
    : Provider(QLatin1String("pegasus_playtime"), QStringLiteral("Pegasus Playtime"), PROVIDER_FLAG_INTERNAL | PROVIDER_FLAG_HIDE_PROGRESS, parent)
    , m_db_path(std::move(db_path))
{}

PlaytimeStats::~PlaytimeStats()
{
    m_future.waitForFinished();
}

Provider& PlaytimeStats::run(SearchContext& sctx)
{
    if (!QFileInfo::exists(m_db_path))
        return *this;

    struct Stats {
        int playcount { 0 };
        qint64 playtime { 0 };
        QDateTime last_played;
    };
    HashMap<model::Game*, Stats> stat_map_game;
    HashMap<model::GameFile*, Stats> stat_map_gamefile;

    bool has_pending_migrations = false;
    {
        SqliteDb channel(m_db_path);
        if (!channel.open()) {
            Log::error(display_name(), LOGMSG("Could not open `%1`, play times will not be loaded")
                .arg(m_db_path));
            return *this;
        }
        // No entries yet
        if (!channel.hasTable(QStringLiteral("paths")) || !channel.hasTable(QStringLiteral("plays")))
            return *this;

        QSqlQuery query(channel.db());
        query.prepare(QStringLiteral(
            "SELECT paths.path, plays.start_time, plays.duration"
            " FROM plays"
            " INNER JOIN paths ON plays.path_id=paths.id;"
        ));
        if (!query.exec()) {
            print_query_error(display_name(), query);
            return *this;
        }

        QMutexLocker lock(&m_queue_guard);

        while (query.next()) {
            const QString path = query.value(0).toString();
            const qint64 start_epoch = query.value(1).toLongLong();
            const qint64 duration = query.value(2).toLongLong();

            const auto update_stats = [&](Stats& stats) {
                const qint64 safe_duration = std::max<qint64>(0, duration);
                const QDateTime played_at = QDateTime::fromSecsSinceEpoch(start_epoch + safe_duration);
                if (!stats.last_played.isValid() || played_at > stats.last_played)
                    stats.last_played = played_at;
                stats.playtime += safe_duration;
                stats.playcount++;
            };

            if (path.startsWith(SLUG_PREFIX)) {
                std::vector<model::Game*> games = sctx.games_by_slug(path.mid(SLUG_PREFIX.length()));
                for (model::Game* game_ptr : games)
                    update_stats(stat_map_game[game_ptr]);
            } else {
                model::GameFile* game_ptr = sctx.gamefile_by_uri(path);
                if (!game_ptr) {
                    game_ptr = sctx.gamefile_by_filepath(path);
                    // schedule a data migration if path is being used for a URI game
                    if (game_ptr && game_ptr->hasUri())
                        m_pending_migrations.emplace_back(path, game_ptr->uri());
                }
                if (game_ptr)
                    update_stats(stat_map_gamefile[game_ptr]);
            }
        }

        has_pending_migrations = !m_pending_migrations.empty();
    }

    // trigger update only once
    // TODO: C++17
    for (const auto& pair : stat_map_game) {
        model::Game* const game = pair.first;
        const Stats& stats = pair.second;
        game->update_playstats(stats.playcount, stats.playtime, stats.last_played);
    }
    for (const auto& pair : stat_map_gamefile) {
        model::GameFile* const gamefile = pair.first;
        const Stats& stats = pair.second;
        gamefile->update_playstats(stats.playcount, stats.playtime, stats.last_played);
    }

    // process any migrations after the read-only DB connection above is closed
    if (has_pending_migrations) {
        QMutexLocker lock(&m_queue_guard);
        if (!m_pending_migrations.empty() && m_active_tasks.empty() && m_active_migrations.empty())
            start_processing();
    }

    return *this;
}

void PlaytimeStats::onGameLaunched(model::GameFile* const gamefile)
{
    Q_ASSERT(gamefile);
    m_last_launch_time = QDateTime::currentDateTimeUtc();
}

void PlaytimeStats::onGameFinished(model::GameFile* const gamefile)
{
    if (!gamefile || !m_last_launch_time.isValid())
        return;

    const QDateTime launch_time = m_last_launch_time;
    m_last_launch_time = QDateTime();

    const auto now = QDateTime::currentDateTimeUtc();
    const auto duration = std::max<qint64>(0, launch_time.secsTo(now));

    update_modelgame(gamefile, launch_time, duration);

    const model::Game* const game = gamefile->parentGame();
    // file path as default
    QString path = ::clean_abs_path(gamefile->fileinfo());
    // game slug overrides everything
    if (game && game->hasSlug())
        path = SLUG_PREFIX + game->slug();
    // otherwise use URI if provided
    else if (gamefile->hasUri())
        path = gamefile->uri();

    QMutexLocker lock(&m_queue_guard);

    m_pending_tasks.emplace_back(
        std::move(path),
        launch_time,
        duration
    );

    if (m_active_tasks.empty() && m_active_migrations.empty())
        start_processing();
}

void PlaytimeStats::start_processing()
{
    Q_ASSERT(m_active_tasks.empty() && m_active_migrations.empty());

    m_future.waitForFinished();

    m_active_tasks.swap(m_pending_tasks);
    m_active_migrations.swap(m_pending_migrations);

    m_future = QtConcurrent::run([this]{
        emit startedWriting();

        while (true) {
            bool db_ok = false;
            {
                SqliteDb channel(m_db_path);
                if (!channel.open()) {
                    Log::warning(display_name(), LOGMSG("Could not open or create `%1`, play time will not be saved")
                        .arg(m_db_path));
                } else {
                    channel.startTransaction();

                    if (!create_missing_tables(display_name(), channel)) {
                        channel.rollback();
                    } else {
                        for (const QueueEntry& entry : m_active_tasks) {
                            const int path_id = get_path_id(channel.db(), display_name(), entry.path);
                            if (path_id >= 0)
                                save_play_entry(channel.db(), display_name(), path_id, entry.launch_time, entry.duration);
                        }

                        for (const MigrationQueueEntry& entry : m_active_migrations) {
                            if (entry.new_uri.isEmpty())
                                continue;

                            const int old_path_id = get_path_id(channel.db(), display_name(), entry.old_path, false);
                            // no path ID to migrate
                            if (old_path_id == -1)
                                continue;

                            const int new_path_id = get_path_id(channel.db(), display_name(), entry.new_uri);
                            if (new_path_id >= 0) {
                                Log::info(LOGMSG("Migrating playtime stats for '%1'.").arg(entry.new_uri));
                                migrate_play_entry(channel.db(), display_name(), old_path_id, new_path_id);
                            }
                        }

                        db_ok = channel.commit();
                        if (!db_ok) {
                            channel.rollback();
                            Log::warning(display_name(), LOGMSG("Could not commit play time changes to `%1`").arg(m_db_path));
                        }
                    }
                }
            }

            // pick up new tasks (or re-queue failed ones for the next attempt)
            QMutexLocker lock(&m_queue_guard);
            if (!db_ok) {
                std::vector<QueueEntry> requeued_tasks;
                requeued_tasks.reserve(m_active_tasks.size() + m_pending_tasks.size());
                for (auto& entry : m_active_tasks)
                    requeued_tasks.emplace_back(std::move(entry));
                for (auto& entry : m_pending_tasks)
                    requeued_tasks.emplace_back(std::move(entry));
                m_pending_tasks.swap(requeued_tasks);

                std::vector<MigrationQueueEntry> requeued_migrations;
                requeued_migrations.reserve(m_active_migrations.size() + m_pending_migrations.size());
                for (auto& entry : m_active_migrations)
                    requeued_migrations.emplace_back(std::move(entry));
                for (auto& entry : m_pending_migrations)
                    requeued_migrations.emplace_back(std::move(entry));
                m_pending_migrations.swap(requeued_migrations);

                m_active_tasks.clear();
                m_active_migrations.clear();
                break;
            }
            m_active_tasks.clear();
            m_active_migrations.clear();
            m_active_tasks.swap(m_pending_tasks);
            m_active_migrations.swap(m_pending_migrations);
            if (m_active_tasks.empty() && m_active_migrations.empty())
                break;
        }

        emit finishedWriting();
    });
}

} // namespace playtime
} // namespace providers
