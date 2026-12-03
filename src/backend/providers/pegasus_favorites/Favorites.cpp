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


#include "Favorites.h"

#include "AppSettings.h"
#include "Log.h"
#include "Paths.h"
#include "model/gaming/Game.h"
#include "model/gaming/GameFile.h"
#include "providers/SearchContext.h"
#include "utils/PathTools.h"

#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSet>
#include <QTextStream>
#include <QtConcurrent/QtConcurrent>


namespace {
QString default_db_path()
{
    return paths::writableConfigDir() + QStringLiteral("/favorites.txt");
}
} // namespace


namespace providers {
namespace favorites {

Favorites::Favorites(QObject* parent)
    : Favorites(default_db_path(), parent)
{}

Favorites::Favorites(QString db_path, QObject* parent)
    : Provider(QLatin1String("pegasus_favorites"), QStringLiteral("Pegasus Favorites"), PROVIDER_FLAG_INTERNAL | PROVIDER_FLAG_HIDE_PROGRESS, parent)
    , m_db_path(std::move(db_path))
{}

Favorites::~Favorites()
{
    m_future.waitForFinished();
}

Provider& Favorites::run(SearchContext& sctx)
{
    if (!QFileInfo::exists(m_db_path)) {
        const QMutexLocker lock(&m_task_guard);
        m_preserved_entries.clear();
        return *this;
    }

    QFile db_file(m_db_path);
    if (!db_file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        Log::error(display_name(), LOGMSG("Could not open `%1` for reading, favorites not loaded").arg(m_db_path));
        return *this;
    }

    const QDir base_dir = QFileInfo(m_db_path).dir();

    QTextStream db_stream(&db_file);
    db_stream.setCodec("UTF-8");

    QStringList lines;
    QStringList unmatched_entries;
    QSet<QString> seen_uris;
    QSet<QString> seen_unmatched;
    bool migrated = false;

    QString line;
    while (db_stream.readLineInto(&line)) {
        const QString trimmed = line.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith('#')) {
            lines.append(line);
            continue;
        }

        model::Game* game_ptr = sctx.game_by_uri(trimmed);
        if (game_ptr) {
            game_ptr->setFavorite(true);
            if (!seen_uris.contains(trimmed)) {
                seen_uris.insert(trimmed);
                lines.append(line);
            }
            continue;
        }

        const QString path = ::clean_abs_path(QFileInfo(base_dir, trimmed));
        model::GameFile* const file_ptr = sctx.gamefile_by_filepath(path);
        if (file_ptr && file_ptr->parentGame()) {
            file_ptr->parentGame()->setFavorite(true);
            if (file_ptr->hasUri()) {
                const QString uri = file_ptr->uri();
                if (!seen_uris.contains(uri)) {
                    seen_uris.insert(uri);
                    lines.append(uri);
                }
                migrated = true;
                continue;
            }
            lines.append(line);
            continue;
        }

        if (!seen_unmatched.contains(trimmed)) {
            seen_unmatched.insert(trimmed);
            unmatched_entries.append(trimmed);
        }
        lines.append(line);
    }
    db_file.close();

    {
        const QMutexLocker lock(&m_task_guard);
        m_preserved_entries = std::move(unmatched_entries);
    }

    if (migrated && !m_db_path.startsWith(QLatin1String(":/"))) {
        QSaveFile save_file(m_db_path);
        if (save_file.open(QIODevice::WriteOnly | QIODevice::Text)) {
            QTextStream save_stream(&save_file);
            save_stream.setCodec("UTF-8");
            for (const QString& out_line : qAsConst(lines))
                save_stream << out_line << '\n';
            save_stream.flush();
            if (save_stream.status() == QTextStream::Ok)
                save_file.commit();
        }
    }

    return *this;
}

void Favorites::onGameFavoriteChanged(const std::vector<model::Game*>& game_list)
{
    const QMutexLocker lock(&m_task_guard);
    const QDir config_dir(paths::writableConfigDir());

    m_pending_task.clear();
    m_pending_task << QStringLiteral("# List of favorites, one path per line");
    QSet<QString> written_entries;
    for (const model::Game* const game : game_list) {
        if (!game || !game->isFavorite() || !game->filesModel())
            continue;
        for (const model::GameFile* const file : game->filesModel()->entries()) {
            if (!file)
                continue;
            QString written_path;
            if (file->hasUri()) {
                written_path = file->uri();
            } else if (!file->fileinfo().exists()) {
                written_path = file->path();
            } else {
                const QString full_path = ::clean_abs_path(file->fileinfo());
                written_path = AppSettings::general.portable
                     ? config_dir.relativeFilePath(full_path)
                     : full_path;
            }
            if (Q_LIKELY(!written_path.isEmpty()) && !written_entries.contains(written_path)) {
                written_entries.insert(written_path);
                m_pending_task << written_path;
            }
        }
    }

    for (const QString& preserved : qAsConst(m_preserved_entries)) {
        if (!preserved.isEmpty() && !written_entries.contains(preserved)) {
            written_entries.insert(preserved);
            m_pending_task << preserved;
        }
    }

    if (m_active_task.isEmpty())
        start_processing();
}

void Favorites::start_processing()
{
    m_future.waitForFinished();

    m_active_task = m_pending_task;
    m_pending_task.clear();

    m_future = QtConcurrent::run([this]{
        emit startedWriting();

        while (true) {
            // QSaveFile keeps the previous list intact if writing fails midway
            QSaveFile db_file(m_db_path);
            bool written = db_file.open(QIODevice::WriteOnly | QIODevice::Text);
            if (written) {
                QTextStream db_stream(&db_file);
                db_stream.setCodec("UTF-8");

                for (const QString& fav : qAsConst(m_active_task))
                    db_stream << fav << '\n';

                db_stream.flush();
                written = db_stream.status() == QTextStream::Ok && db_file.commit();
            }
            if (!written) {
                Log::error(display_name(), LOGMSG("Could not write `%1`, favorites are not saved")
                    .arg(m_db_path));
            }

            QMutexLocker lock(&m_task_guard);
            m_active_task.clear();
            if (m_pending_task.isEmpty())
                break;

            m_active_task = m_pending_task;
            m_pending_task.clear();
        }

        emit finishedWriting();
    });
}

} // namespace favorites
} // namespace providers
