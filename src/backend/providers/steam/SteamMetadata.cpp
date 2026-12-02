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


#include "SteamMetadata.h"

#include "Log.h"
#include "model/gaming/Assets.h"
#include "model/gaming/Game.h"
#include "providers/ProviderUtils.h"
#include "providers/SearchContext.h"
#include "utils/CommandTokenizer.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QNetworkReply>
#include <QPointer>
#include <QStringBuilder>


namespace {
enum class ApplyResult {
    Invalid,
    NotFound,
    Applied,
};

ApplyResult apply_json(const QString& appid, model::Game& game, const QJsonDocument& json)
{
    using QL1 = QLatin1String;


    if (json.isNull())
        return ApplyResult::Invalid;

    const auto json_root = json.object();
    if (json_root.isEmpty())
        return ApplyResult::Invalid;

    const auto app_entry = (!appid.isEmpty() && json_root.contains(appid))
        ? json_root[appid].toObject()
        : json_root.begin().value().toObject();
    if (app_entry.isEmpty())
        return ApplyResult::Invalid;

    if (!app_entry.contains(QL1("success")))
        return ApplyResult::Invalid;

    const bool app_success = app_entry[QL1("success")].toBool();
    if (!app_success)
        return ApplyResult::NotFound;

    const auto app_data = app_entry[QL1("data")].toObject();
    if (app_data.isEmpty())
        return ApplyResult::Invalid;

    // now the actual field reading

    model::Assets& assets = game.assetsMut(); // FIXME: update signals

    const QString title = app_data[QL1("name")].toString();
    if (!title.isEmpty())
        game.setTitle(title);

    game.setSummary(providers::html_to_plain_text(app_data[QL1("short_description")].toString()))
        .setDescription(providers::html_to_plain_text(app_data[QL1("about_the_game")].toString()));

    const auto reldate_obj = app_data[QL1("release_date")].toObject();
    if (!reldate_obj.isEmpty()) {
        const QString date_str = reldate_obj[QL1("date")].toString().trimmed();

        QDate release_date = QLocale::c().toDate(date_str, QStringLiteral("d MMM, yyyy"));
        if (!release_date.isValid())
            release_date = QLocale::c().toDate(date_str, QStringLiteral("MMM d, yyyy"));
        if (release_date.isValid())
            game.setReleaseDate(release_date);
    }

    const QString header_image = app_data[QL1("header_image")].toString();
    if (!header_image.isEmpty()) {
        assets
            .add_uri(AssetType::LOGO, header_image)
            .add_uri(AssetType::UI_STEAMGRID, header_image)
            .add_uri(AssetType::BOX_FRONT, header_image);
    }

    const QJsonArray developer_arr = app_data[QL1("developers")].toArray();
    for (const auto& arr_entry : developer_arr) {
        const QString developer = arr_entry.toString();
        if (!developer.isEmpty())
            game.developerList().append(developer);
    }

    const QJsonArray publisher_arr = app_data[QL1("publishers")].toArray();
    for (const auto& arr_entry : publisher_arr) {
        const QString publisher = arr_entry.toString();
        if (!publisher.isEmpty())
            game.publisherList().append(publisher);
    }

    const auto metacritic_obj = app_data[QL1("metacritic")].toObject();
    if (!metacritic_obj.isEmpty()) {
        const double score = metacritic_obj[QL1("score")].toDouble(-1.0);
        if (score >= 0.0)
            game.setRating(static_cast<float>(score / 100.0));
    }

    const auto genre_arr = app_data[QL1("genres")].toArray();
    for (const auto& arr_entry : genre_arr) {
        const auto genre_obj = arr_entry.toObject();
        if (genre_obj.isEmpty())
            continue;

        const QString genre = genre_obj[QL1("description")].toString();
        if (!genre.isEmpty())
            game.genreList().append(genre);
    }

    const auto category_arr = app_data[QL1("categories")].toArray();
    for (const auto& arr_entry : category_arr) {
        const auto cat_obj = arr_entry.toObject();
        if (cat_obj.isEmpty())
            continue;

        const QString category = cat_obj[QL1("description")].toString();
        if (!category.isEmpty())
            game.tagList().append(category);
    }

    const QString background_image = app_data[QL1("background")].toString();
    if (!background_image.isEmpty())
        assets.add_uri(AssetType::BACKGROUND, background_image);

    const auto screenshots_arr = app_data[QL1("screenshots")].toArray();
    for (const auto& arr_entry : screenshots_arr) {
        const auto screenshot_obj = arr_entry.toObject();
        if (screenshot_obj.isEmpty())
            continue;

        const QString thumb_path = screenshot_obj[QL1("path_thumbnail")].toString();
        if (!thumb_path.isEmpty())
            assets.add_uri(AssetType::SCREENSHOT, thumb_path);
    }

    const auto movies_arr = app_data[QL1("movies")].toArray();
    for (const auto& arr_entry : movies_arr) {
        const auto movie_obj = arr_entry.toObject();
        if (movie_obj.isEmpty())
            continue;

        const auto webm_obj = movie_obj[QL1("webm")].toObject();
        const auto mp4_obj = movie_obj[QL1("mp4")].toObject();
        QString video_path = webm_obj[QL1("480")].toString();
        if (video_path.isEmpty())
            video_path = mp4_obj[QL1("480")].toString();
        if (video_path.isEmpty())
            video_path = webm_obj[QL1("max")].toString();
        if (video_path.isEmpty())
            video_path = mp4_obj[QL1("max")].toString();
        if (!video_path.isEmpty())
            assets.add_uri(AssetType::VIDEO, video_path);
    }

    return ApplyResult::Applied;
}
} // namespace


namespace providers {
namespace steam {

Metadata::Metadata(QString log_tag)
    : m_log_tag(std::move(log_tag))
    , m_json_cache_dir(QStringLiteral("steam"))
{}

bool Metadata::fill_from_cache(const QString& appid, model::Game& game) const
{
    const auto json = providers::read_json_from_cache(m_log_tag, m_json_cache_dir, appid);
    const ApplyResult result = apply_json(appid, game, json);
    if (result == ApplyResult::Invalid) {
        if (!json.isNull())
            providers::delete_cached_json(m_log_tag, m_json_cache_dir, appid);
        return false;
    }

    return true;
}

void Metadata::fill_from_network(const QString& appid, model::Game& game, SearchContext& sctx) const
{
    const QString url_str = QStringLiteral("https://store.steampowered.com/api/appdetails/?appids=") + appid;
    const QUrl url(url_str, QUrl::StrictMode);
    Q_ASSERT(url.isValid());
    if (Q_UNLIKELY(!url.isValid()))
        return;

    model::Game* const game_ptr = &game;
    QPointer<SearchContext> sctx_ptr(&sctx);
    QString log_tag = m_log_tag;
    QString json_cache_dir = m_json_cache_dir;
    sctx.schedule_download(url, [appid, game_ptr, sctx_ptr, log_tag, json_cache_dir](QNetworkReply* const reply){
        if (reply->error()) {
            Log::warning(log_tag, LOGMSG("Downloading metadata for `%1` failed: %2")
                .arg(game_ptr->title(), reply->errorString()));
            if (sctx_ptr && providers::is_transient_network_error(reply))
                sctx_ptr->mark_download_failed();
            return;
        }

        const QByteArray raw_data = reply->readAll();
        const QJsonDocument json = QJsonDocument::fromJson(raw_data);
        if (json.isNull()) {
            Log::warning(log_tag, LOGMSG(
                   "Failed to parse the response of the server for game '%1', "
                   "either it's no longer available from the Steam Store or the Steam API has changed"
               ).arg(game_ptr->title()));
            if (sctx_ptr)
                sctx_ptr->mark_download_failed();
            return;
        }

        const ApplyResult result = apply_json(appid, *game_ptr, json);
        if (result != ApplyResult::Invalid)
            providers::cache_json(log_tag, json_cache_dir, appid, json.toJson(QJsonDocument::Compact));
        else if (sctx_ptr)
            sctx_ptr->mark_download_failed();
    });
}

} // namespace steam
} // namespace providers
