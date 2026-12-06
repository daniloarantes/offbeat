#include "youtube.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUrl>
#include <QUrlQuery>
#include <cmath>

namespace YouTube {

namespace {

QString cleanText(const QString &text) {
    QString cleaned = text;
    cleaned.replace(QChar(0x00A0), QChar(' '));
    cleaned.replace(QRegularExpression("\\s+"), " ");
    return cleaned.trimmed();
}

QString cleanArtist(const QString &raw) {
    QString artist = cleanText(raw);
    if (artist.endsWith(QStringLiteral(" - Topic"), Qt::CaseInsensitive))
        artist.chop(8);
    if (artist.startsWith(QStringLiteral("by "), Qt::CaseInsensitive))
        artist = artist.mid(3).trimmed();
    return artist.trimmed();
}

bool isUnavailableTitle(const QString &title) {
    const QString lower = title.trimmed().toLower();
    return lower.isEmpty() || lower == QStringLiteral("[deleted video]") || lower == QStringLiteral("[private video]")
           || lower == QStringLiteral("[unavailable video]");
}

QString pickThumbnail(const QJsonObject &obj) {
    const QJsonArray thumbs = obj.value(QStringLiteral("thumbnails")).toArray();
    QString bestUrl;
    int bestWidth = -1;
    for (const QJsonValue &val : thumbs) {
        const QJsonObject thumb = val.toObject();
        const QString url = thumb.value(QStringLiteral("url")).toString();
        const int width = thumb.value(QStringLiteral("width")).toInt(0);
        if (!url.isEmpty() && width >= bestWidth) {
            bestWidth = width;
            bestUrl = url;
        }
    }
    if (!bestUrl.isEmpty())
        return bestUrl;
    return obj.value(QStringLiteral("thumbnail")).toString();
}

QString extractEntryArtist(const QJsonObject &entry) {
    for (const char *key : {"artist", "creator", "channel", "uploader"}) {
        const QString value = cleanArtist(entry.value(QLatin1String(key)).toString());
        if (!value.isEmpty())
            return value;
    }
    return {};
}

QString extractEntryUrl(const QJsonObject &entry) {
    const QString url = entry.value(QStringLiteral("url")).toString().trimmed();
    if (url.startsWith(QStringLiteral("http://")) || url.startsWith(QStringLiteral("https://")))
        return url;
    const QString webpage = entry.value(QStringLiteral("webpage_url")).toString().trimmed();
    if (webpage.startsWith(QStringLiteral("http://")) || webpage.startsWith(QStringLiteral("https://")))
        return webpage;
    const QString id = entry.value(QStringLiteral("id")).toString().trimmed();
    if (!id.isEmpty())
        return QStringLiteral("https://www.youtube.com/watch?v=%1").arg(id);
    if (!url.isEmpty())
        return QStringLiteral("https://www.youtube.com/watch?v=%1").arg(url);
    return {};
}

int extractDurationMs(const QJsonObject &entry) {
    const QJsonValue val = entry.value(QStringLiteral("duration"));
    if (val.isDouble()) {
        const double seconds = val.toDouble(0.0);
        return seconds > 0.0 ? static_cast<int>(std::llround(seconds * 1000.0)) : 0;
    }
    return 0;
}

} // namespace

bool isYouTubeUrl(const QString &input) {
    const QString trimmed = input.trimmed();
    if (trimmed.isEmpty())
        return false;

    const QUrl url = QUrl::fromUserInput(trimmed);
    if (!url.isValid())
        return false;

    const QString host = url.host().toLower();
    const QString path = url.path();
    const QUrlQuery query(url);

    if (host == QStringLiteral("youtu.be") || host == QStringLiteral("www.youtu.be")) {
        return path.size() > 1 || query.hasQueryItem(QStringLiteral("list"));
    }

    if (host != QStringLiteral("youtube.com") && host != QStringLiteral("www.youtube.com")
        && host != QStringLiteral("m.youtube.com") && host != QStringLiteral("music.youtube.com")) {
        return false;
    }

    if (query.hasQueryItem(QStringLiteral("list")) && !query.queryItemValue(QStringLiteral("list")).isEmpty())
        return true;
    if (path == QStringLiteral("/watch") && !query.queryItemValue(QStringLiteral("v")).isEmpty())
        return true;
    if (path.startsWith(QStringLiteral("/shorts/")) && path.size() > 8)
        return true;
    if (path.startsWith(QStringLiteral("/browse/")) && path.size() > 8)
        return true;

    return false;
}

QString normalizeUrl(const QString &input) {
    const QUrl url = QUrl::fromUserInput(input.trimmed());
    return url.isValid() ? url.toString() : input.trimmed();
}

bool parseFlatPlaylistJson(const QByteArray &json, Spotify::PlaylistInfo *out, QString *errorKey) {
    if (!out)
        return false;

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (errorKey)
            *errorKey = QStringLiteral("parse_failed");
        return false;
    }

    const QJsonObject root = doc.object();
    Spotify::PlaylistInfo info;
    info.id = root.value(QStringLiteral("id")).toString();
    info.title = cleanText(root.value(QStringLiteral("title")).toString());
    info.subtitle = extractEntryArtist(root);
    info.coverUrl = pickThumbnail(root);

    const QString extractor = root.value(QStringLiteral("extractor_key")).toString().toLower();
    const bool isMusic = root.value(QStringLiteral("webpage_url")).toString().contains(QStringLiteral("music.youtube.com"))
                         || extractor.contains(QStringLiteral("music"));
    if (info.subtitle.isEmpty())
        info.subtitle = isMusic ? QStringLiteral("YouTube Music") : QStringLiteral("YouTube");

    const QJsonArray entries = root.value(QStringLiteral("entries")).toArray();
    if (!entries.isEmpty()) {
        info.type = QStringLiteral("youtube_playlist");
        info.tracks.reserve(entries.size());
        for (const QJsonValue &val : entries) {
            if (!val.isObject())
                continue;
            const QJsonObject entry = val.toObject();
            const QString title = cleanText(entry.value(QStringLiteral("title")).toString());
            if (isUnavailableTitle(title))
                continue;
            const QString sourceUrl = extractEntryUrl(entry);
            if (sourceUrl.isEmpty())
                continue;

            Spotify::TrackInfo track;
            track.title = title;
            track.artist = extractEntryArtist(entry);
            track.durationMs = extractDurationMs(entry);
            track.uri = entry.value(QStringLiteral("id")).toString();
            track.sourceUrl = sourceUrl;
            info.tracks.append(track);

            if (info.coverUrl.isEmpty())
                info.coverUrl = pickThumbnail(entry);
        }
    } else {
        const QString title = cleanText(root.value(QStringLiteral("title")).toString());
        const QString sourceUrl = extractEntryUrl(root);
        if (!isUnavailableTitle(title) && !sourceUrl.isEmpty()) {
            info.type = QStringLiteral("youtube_track");
            Spotify::TrackInfo track;
            track.title = title;
            track.artist = extractEntryArtist(root);
            track.durationMs = extractDurationMs(root);
            track.uri = info.id;
            track.sourceUrl = sourceUrl;
            info.tracks.append(track);
        }
    }

    if (info.tracks.isEmpty()) {
        if (errorKey)
            *errorKey = QStringLiteral("empty_playlist");
        return false;
    }

    if (info.title.isEmpty())
        info.title = info.tracks.constFirst().title;

    *out = info;
    return true;
}

} // namespace YouTube
