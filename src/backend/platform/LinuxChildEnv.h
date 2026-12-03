// Pegasus Frontend
// Copyright (C) 2017-2026  Mátyás Mustoha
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

#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

namespace platform {

QProcessEnvironment sanitized_linux_child_environment(
    const QProcessEnvironment& source,
    const QString& command = QString(),
    const QStringList& args = {});

QProcessEnvironment sanitized_linux_child_environment(
    const QString& command = QString(),
    const QStringList& args = {});

} // namespace platform
