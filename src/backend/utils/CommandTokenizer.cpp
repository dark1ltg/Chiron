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


#include "CommandTokenizer.h"

#include <QStringBuilder>
#include <algorithm>


namespace utils {
QStringList tokenize_command(const QString& str)
{
    QStringList results;
    QString current;
    bool in_token = false;
    QChar quote_char;

    for (int i = 0; i < str.length(); ++i) {
        const QChar ch = str.at(i);

        if (!quote_char.isNull()) {
            if (ch == quote_char) {
                quote_char = QChar();
            } else {
                current.append(ch);
            }
            continue;
        }

        if (ch.isSpace()) {
            if (in_token) {
                results.append(std::move(current));
                current.clear();
                in_token = false;
            }
            continue;
        }

        if (ch == QChar('\'') || ch == QChar('"')) {
            quote_char = ch;
            in_token = true;
            continue;
        }

        current.append(ch);
        in_token = true;
    }

    if (in_token)
        results.append(std::move(current));

    return results;
}

QString escape_command(const QString& str)
{
    constexpr QChar SINGLE_QUOTE = '\'';
    constexpr QChar DOUBLE_QUOTE = '"';

    const bool needs_quoting = std::any_of(str.cbegin(), str.cend(), [](const QChar c) {
        return c.isSpace() || c == SINGLE_QUOTE || c == DOUBLE_QUOTE;
    });
    if (!needs_quoting)
        return str;

    if (!str.contains(SINGLE_QUOTE))
        return SINGLE_QUOTE % str % SINGLE_QUOTE;

    if (!str.contains(DOUBLE_QUOTE))
        return DOUBLE_QUOTE % str % DOUBLE_QUOTE;

    // Contains both single and double quotes: use POSIX single-quote concatenation
    // ('...' with embedded ' emitted as '"'"') so no backslash escaping is needed.
    QString out;
    out.reserve(str.length() + 8);
    out.append(SINGLE_QUOTE);
    for (const QChar c : str) {
        if (c == SINGLE_QUOTE)
            out.append(QLatin1String("'\"'\"'"));
        else
            out.append(c);
    }
    out.append(SINGLE_QUOTE);
    return out;
}
} // namespace utils
