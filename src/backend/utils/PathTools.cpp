// Pegasus Frontend
// Copyright (C) 2017-2021  Mátyás Mustoha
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


#include "PathTools.h"

#include <QDir>
#include <QFileInfo>
#include <QSet>


namespace {
void visit_dir_tree_impl(
    const QString& dir_path,
    const QDir::Filters entry_filters,
    const std::function<bool(const QFileInfo&)>& on_entry,
    QSet<QString>& active_ancestors,
    const int depth)
{
    constexpr int MAX_DEPTH = 64;
    if (depth > MAX_DEPTH)
        return;

    const QFileInfo root_fi(dir_path);
    if (!root_fi.exists() || !root_fi.isDir())
        return;

    const QString canonical = root_fi.canonicalFilePath();
    const QString key = canonical.isEmpty() ? QDir::cleanPath(root_fi.absoluteFilePath()) : canonical;
    if (active_ancestors.contains(key))
        return;

    active_ancestors.insert(key);

    const QDir::Filters query_filters = entry_filters | QDir::Dirs | QDir::NoDotAndDotDot;
    const QFileInfoList entries = QDir(dir_path).entryInfoList(query_filters);
    const bool want_dir = entry_filters.testFlag(QDir::Dirs);
    const bool want_file = entry_filters.testFlag(QDir::Files);

    for (const QFileInfo& fi : entries) {
        const bool is_dir = fi.isDir();
        bool should_recurse = is_dir;

        if (is_dir && want_dir)
            should_recurse = on_entry(fi);
        else if (!is_dir && fi.isFile() && want_file)
            on_entry(fi);

        if (should_recurse)
            visit_dir_tree_impl(fi.filePath(), entry_filters, on_entry, active_ancestors, depth + 1);
    }

    active_ancestors.remove(key);
}
} // namespace


QString clean_abs_path(const QFileInfo& finfo) {
    return QDir::cleanPath(finfo.absoluteFilePath());
}

QString clean_abs_dir(const QFileInfo& finfo) {
    return QDir::cleanPath(finfo.absolutePath());
}

QString pretty_path(const QFileInfo& finfo) {
    return pretty_path(finfo.absoluteFilePath());
}

QString pretty_dir(const QFileInfo& finfo) {
    return pretty_path(finfo.absolutePath());
}

QString pretty_path(const QString& path) {
    return QDir::toNativeSeparators(QDir::cleanPath(path));
}

void visit_dir_tree_safe(
    const QString& root_dir,
    const QDir::Filters entry_filters,
    const std::function<bool(const QFileInfo&)>& on_entry)
{
    QSet<QString> active_ancestors;
    visit_dir_tree_impl(root_dir, entry_filters, on_entry, active_ancestors, 0);
}
