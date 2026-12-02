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


#pragma once

#include "providers/Provider.h"

#include <QDateTime>
#include <QFuture>
#include <QMutex>


namespace providers {
namespace playtime {

class PlaytimeStats : public Provider {
    Q_OBJECT

public:
    explicit PlaytimeStats(QString db_path, QObject* parent = nullptr);
    explicit PlaytimeStats(QObject* parent = nullptr);
    ~PlaytimeStats() override;

    Provider& run(SearchContext&) final;

    void onGameLaunched(model::GameFile* const) final;
    void onGameFinished(model::GameFile* const) final;

signals:
    void startedWriting();
    void finishedWriting();

private:
    const QString m_db_path;

    QDateTime m_last_launch_time;

    struct QueueEntry {
        const QString path;
        const QDateTime launch_time;
        const qint64 duration;

        QueueEntry(QString path, QDateTime launch_time, qint64 duration)
            : path(std::move(path))
            , launch_time(std::move(launch_time))
            , duration(duration)
        {}
    };
    std::vector<QueueEntry> m_pending_tasks;
    std::vector<QueueEntry> m_active_tasks;

    struct MigrationQueueEntry {
        const QString old_path;
        const QString new_uri;

        MigrationQueueEntry(QString old_path, QString new_uri)
            : old_path(std::move(old_path))
            , new_uri(std::move(new_uri))
        {}
    };
    std::vector<MigrationQueueEntry> m_pending_migrations;
    std::vector<MigrationQueueEntry> m_active_migrations;

    QMutex m_queue_guard;
    QFuture<void> m_future;

    void start_processing();
};

} // namespace playtime
} // namespace providers
