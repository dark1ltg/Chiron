// Pegasus Frontend
// Copyright (C) 2018  Mátyás Mustoha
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


#include "ProviderUtils.h"

#include "Log.h"
#include "Paths.h"
#include "utils/CommandTokenizer.h"

#include <QDir>
#include <QFileInfo>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QStringBuilder>
#include <vector>


namespace {
#ifdef Q_OS_LINUX
const QLatin1String STEAM_FLATPAK_PKG("com.valvesoftware.Steam");
#endif // Q_OS_LINUX

#ifdef WITH_JSON_CACHE
QString cached_json_path(const QString& provider_prefix,
                         const QString& provider_dir,
                         const QString& entryname)
{
    Q_ASSERT(!paths::writableCacheDir().isEmpty()); // according to the Qt docs

    const QString cache_path = paths::writableCacheDir() % '/' % provider_dir;

    // NOTE: mkpath() returns true if the dir already exists
    QDir cache_dir(cache_path);
    if (!cache_dir.mkpath(QStringLiteral("."))) {
        Log::warning(provider_prefix,
            LOGMSG("Could not create cache directory `%1`").arg(cache_path));
        return QString();
    }

    return cache_path % QLatin1Char('/') % entryname % QLatin1String(".json");
}
#endif // WITH_JSON_CACHE
} // namespace


namespace providers {

#ifdef WITH_JSON_CACHE
void cache_json(const QString& provider_prefix,
                const QString& provider_dir,
                const QString& entryname,
                const QByteArray& bytes)
{
    const QString json_path = cached_json_path(provider_prefix, provider_dir, entryname);
    if (json_path.isEmpty())
        return;

    QSaveFile json_file(json_path);
    if (!json_file.open(QIODevice::WriteOnly)) {
        Log::warning(provider_prefix,
            LOGMSG("Could not create cache file `%1`").arg(json_path));
        return;
    }

    if (json_file.write(bytes) != bytes.length() || !json_file.commit()) {
        Log::warning(provider_prefix,
            LOGMSG("Writing cache file `%1` failed").arg(json_path));
        json_file.cancelWriting();
    }
}

QJsonDocument read_json_from_cache(const QString& provider_prefix,
                                   const QString& provider_dir,
                                   const QString& entryname)
{
    const QString json_path = cached_json_path(provider_prefix, provider_dir, entryname);
    if (json_path.isEmpty())
        return {};

    QFile json_file(json_path);
    if (!json_file.open(QIODevice::ReadOnly))
        return {};

    QJsonParseError parse_result {};
    auto json = QJsonDocument::fromJson(json_file.readAll(), &parse_result);
    if (parse_result.error != QJsonParseError::NoError) {
        Log::warning(provider_prefix, LOGMSG("Could not parse cached file `%1`: %2")
            .arg(json_path, parse_result.errorString()));
        json_file.remove();
        return {};
    }

    return json;
}

void delete_cached_json(const QString& provider_prefix,
                        const QString& provider_dir,
                        const QString& entryname)
{
    const QString json_path = cached_json_path(provider_prefix, provider_dir, entryname);
    if (json_path.isEmpty())
        return;

    QFile::remove(json_path);
}
#endif // WITH_JSON_CACHE


#ifdef Q_OS_LINUX
namespace {
// Flatpak host data always lives under the real OS home, not PEGASUS_HOME/CHIRON_HOME.
QString real_home_path()
{
    const QByteArray home_env = qgetenv("HOME");
    if (!home_env.isEmpty())
        return QString::fromLocal8Bit(home_env);
    return QDir::homePath();
}
} // namespace

QString steam_flatpak_data_dir() {
    return real_home_path()
        % QLatin1String("/.var/app/")
        % STEAM_FLATPAK_PKG
        % QLatin1String("/data/Steam/");
}

bool is_flatpak_app_installed(const QString& app_id)
{
    if (app_id.isEmpty())
        return false;

    // Prefer filesystem detection so Flatpak Steam/Heroic still appear when the
    // `flatpak` CLI is missing from Chiron's PATH (common inside AppImages).
    QStringList flatpak_roots {
        QStringLiteral("/var/lib/flatpak"),
        real_home_path() + QStringLiteral("/.local/share/flatpak"),
    };
    const QString user_dir = qEnvironmentVariable("FLATPAK_USER_DIR");
    if (!user_dir.isEmpty())
        flatpak_roots.prepend(user_dir);

    for (const QString& root : flatpak_roots) {
        const QString app_current = root % QLatin1String("/app/") % app_id % QLatin1String("/current");
        if (QFileInfo::exists(app_current))
            return true;
    }
    return false;
}

QString flatpak_cli_path()
{
    const QString from_path = QStandardPaths::findExecutable(QStringLiteral("flatpak"));
    if (!from_path.isEmpty())
        return from_path;

    // AppImages often ship a stripped PATH; still use the host CLI when present.
    static const QStringList well_known {
        QStringLiteral("/usr/bin/flatpak"),
        QStringLiteral("/usr/local/bin/flatpak"),
        QStringLiteral("/bin/flatpak"),
    };
    for (const QString& candidate : well_known) {
        const QFileInfo fi(candidate);
        if (fi.exists() && fi.isExecutable())
            return candidate;
    }
    return {};
}

bool is_flatpak_cli_available()
{
    return !flatpak_cli_path().isEmpty();
}
#endif // Q_OS_LINUX

QString find_steam_call()
{
#ifdef Q_OS_WIN
    QSettings reg_base(QStringLiteral("HKEY_CURRENT_USER\\Software\\Valve\\Steam"), QSettings::NativeFormat);
    QString reg_value = reg_base.value(QLatin1String("SteamExe")).toString();
    if (!reg_value.isEmpty())
        return ::utils::escape_command(reg_value);
#endif

#ifdef Q_OS_LINUX
    const QString flatpak_data_dir = steam_flatpak_data_dir();
    // Prefer an absolute flatpak path so AppImages with a stripped PATH still launch.
    if (is_flatpak_app_installed(STEAM_FLATPAK_PKG)
        && QFileInfo::exists(flatpak_data_dir + QLatin1String("steamapps"))) {
        const QString flatpak = flatpak_cli_path();
        if (!flatpak.isEmpty())
            return ::utils::escape_command(flatpak) % QLatin1String(" run ") % STEAM_FLATPAK_PKG;
    }
#endif

#ifdef Q_OS_MACOS
    // it should be installed
    return QStringLiteral("open -a Steam --args");
#else
    // it should be in the PATH
    return QStringLiteral("steam");
#endif
}

QString html_to_plain_text(const QString& raw)
{
    if (raw.isEmpty())
        return {};

    QString out = raw;
    out.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    out.replace(QChar('\r'), QChar('\n'));

    // Replace structural HTML tags with readable line breaks before stripping tags.
    static const QRegularExpression rx_br(QStringLiteral(R"(<br\s*/?>)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression rx_li_pair(QStringLiteral(R"(</li>\s*<li\b[^>]*>)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression rx_block_end(QStringLiteral(R"(</(?:p|div|li|h[1-6]|tr|blockquote)>)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression rx_li_start(QStringLiteral(R"(<li\b[^>]*>)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression rx_any_tag(QStringLiteral(R"(<[^>]+>)"));

    out.replace(rx_br, QStringLiteral("\n"));
    out.replace(rx_li_pair, QStringLiteral("\n- "));
    out.replace(rx_li_start, QStringLiteral("\n- "));
    out.replace(rx_block_end, QStringLiteral("\n"));
    out.remove(rx_any_tag);

    // Decode numeric entities first (&#NNN; and &#xHHH;).
    static const QRegularExpression rx_num_entity(QStringLiteral(R"(&#(x[0-9a-fA-F]+|\d+);)"));
    QRegularExpressionMatchIterator it = rx_num_entity.globalMatch(out);
    struct Replacement { int start; int len; QString text; };
    std::vector<Replacement> replacements;
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        const QString code_str = m.captured(1);
        bool ok = false;
        const uint code = code_str.startsWith(QChar('x'), Qt::CaseInsensitive)
            ? code_str.mid(1).toUInt(&ok, 16)
            : code_str.toUInt(&ok, 10);
        if (ok && code > 0 && code <= 0x10FFFF) {
            const uint ucs4 = code;
            replacements.push_back({ m.capturedStart(), m.capturedLength(), QString::fromUcs4(&ucs4, 1) });
        }
    }
    for (auto rit = replacements.rbegin(); rit != replacements.rend(); ++rit)
        out.replace(rit->start, rit->len, rit->text);

    // Decode common named entities (&amp; last so double-encoded entities decode once cleanly).
    out.replace(QLatin1String("&nbsp;"), QLatin1String(" "), Qt::CaseInsensitive);
    out.replace(QLatin1String("&quot;"), QLatin1String("\""), Qt::CaseInsensitive);
    out.replace(QLatin1String("&apos;"), QLatin1String("'"), Qt::CaseInsensitive);
    out.replace(QLatin1String("&lt;"), QLatin1String("<"), Qt::CaseInsensitive);
    out.replace(QLatin1String("&gt;"), QLatin1String(">"), Qt::CaseInsensitive);
    out.replace(QLatin1String("&mdash;"), QStringLiteral("\u2014"), Qt::CaseInsensitive);
    out.replace(QLatin1String("&ndash;"), QStringLiteral("\u2013"), Qt::CaseInsensitive);
    out.replace(QLatin1String("&hellip;"), QStringLiteral("\u2026"), Qt::CaseInsensitive);
    out.replace(QLatin1String("&trade;"), QStringLiteral("\u2122"), Qt::CaseInsensitive);
    out.replace(QLatin1String("&reg;"), QStringLiteral("\u00AE"), Qt::CaseInsensitive);
    out.replace(QLatin1String("&copy;"), QStringLiteral("\u00A9"), Qt::CaseInsensitive);
    out.replace(QLatin1String("&amp;"), QLatin1String("&"), Qt::CaseInsensitive);

    // Collapse runs of horizontal spaces and excess blank lines.
    static const QRegularExpression rx_hspaces(QStringLiteral(R"([ \t]{2,})"));
    static const QRegularExpression rx_line_spaces(QStringLiteral(R"([ \t]*\n[ \t]*)"));
    static const QRegularExpression rx_many_newlines(QStringLiteral(R"(\n{3,})"));
    out.replace(rx_hspaces, QStringLiteral(" "));
    out.replace(rx_line_spaces, QStringLiteral("\n"));
    out.replace(rx_many_newlines, QStringLiteral("\n\n"));

    return out.trimmed();
}

bool is_transient_network_error(const QNetworkReply* reply)
{
    if (!reply || reply->error() == QNetworkReply::NoError)
        return false;

    const int http_status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (reply->error() == QNetworkReply::ContentNotFoundError
        || reply->error() == QNetworkReply::ContentGoneError
        || http_status == 404
        || http_status == 410) {
        return false;
    }
    return true;
}

QString expand_home_path(const QString& raw)
{
    const QString trimmed = raw.trimmed();
    if (trimmed == QLatin1String("~"))
        return paths::homePath();
    if (trimmed.startsWith(QLatin1String("~/")))
        return paths::homePath() + trimmed.mid(1);
    return trimmed;
}

} // namespace providers
