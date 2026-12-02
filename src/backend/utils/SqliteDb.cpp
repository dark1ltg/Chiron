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


#include "SqliteDb.h"

#include <QStringList>

#include <atomic>


namespace {
// Qt SQL connections must not be shared between threads, and the playtime
// writer can run while a scan reads other databases, so every handle gets
// its own connection instead of `qt_sql_default_connection`.
QString unique_connection_name()
{
    static std::atomic<quint64> counter { 0 };
    return QStringLiteral("pegasus_sqlite_") + QString::number(++counter);
}
} // namespace


SqliteDb::SqliteDb(const QString& db_path)
    : m_db(QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), unique_connection_name()))
{
    m_db.setDatabaseName(db_path);
}

SqliteDb::SqliteDb(SqliteDb&& other) noexcept
    : m_db(other.m_db)
{
    other.m_db = QSqlDatabase();
}

SqliteDb& SqliteDb::operator=(SqliteDb&& other) noexcept
{
    if (this == &other)
        return *this;

    const QString old_connection = m_db.connectionName();
    if (!old_connection.isEmpty()) {
        if (m_db.isOpen())
            m_db.rollback();
        m_db = QSqlDatabase();
        QSqlDatabase::removeDatabase(old_connection);
    }

    m_db = other.m_db;
    other.m_db = QSqlDatabase();
    return *this;
}

SqliteDb::~SqliteDb()
{
    const QString connection = m_db.connectionName();
    if (connection.isEmpty())
        return;

    if (m_db.isOpen())
        m_db.rollback();

    m_db = QSqlDatabase();
    QSqlDatabase::removeDatabase(connection);
}

bool SqliteDb::hasTable(const QString& table_name)
{
    return m_db.tables().contains(table_name);
}
