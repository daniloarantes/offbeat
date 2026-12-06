#include "spotify.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

namespace Spotify {

namespace {

QString cleanText(const QString &text) {
    QString cleaned = text;
    // Spotify embed subtitles separate artists with non-breaking spaces.
    cleaned.replace(QChar(0x00A0), QChar(' '));
    cleaned.replace(QRegularExpression("\\s+"), " ");
    return cleaned.trimmed();
}

QString pickCoverUrl(const QJsonObject &entity) {
    const QJsonArray visualImages = entity.value("visualIdentity").toObject().value("image").toArray();
    QString bestUrl;
    int bestWidth = -1;
    for (const QJsonValue &val : visualImages) {
        const QJsonObject img = val.toObject();
        const QString url = img.value("url").toString();
        const int width = img.value("maxWidth").toInt(0);
        if (!url.isEmpty() && width > bestWidth) {
            bestWidth = width;
            bestUrl = url;
        }
    }
    if (!bestUrl.isEmpty())
        return bestUrl;

    const QJsonArray sources = entity.value("coverArt").toObject().value("sources").toArray();
    for (const QJsonValue &val : sources) {
        const QString url = val.toObject().value("url").toString();
        if (!url.isEmpty())
            return url;
    }
    return {};
}

} // namespace

ParsedUrl parseUrl(const QString &input) {
    const QString trimmed = input.trimmed();
    if (trimmed.isEmpty())
        return {};

    // Handle spotify:playlist:<id>, spotify:album:<id>, spotify:track:<id>
    static const QRegularExpression uriRe(
        "^spotify:(playlist|album|track):([A-Za-z0-9]+)$", QRegularExpression::CaseInsensitiveOption);
    if (const auto match = uriRe.match(trimmed); match.hasMatch()) {
        return {match.captured(1).toLower(), match.captured(2), false};
    }

    QUrl url = QUrl::fromUserInput(trimmed);
    if (!url.isValid())
        return {};

    const QString host = url.host().toLower();
    if (host == "spotify.link" || host == "spoti.fi" || host == "spotify.app.link") {
        return {{}, {}, true};
    }

    if (host != "open.spotify.com" && host != "play.spotify.com")
        return {};

    // Strip optional /intl-xx/ and /embed/ path prefixes before matching the entity.
    static const QRegularExpression pathRe(
        "^/(?:intl-[a-z0-9-]+/)?(?:embed/)?(playlist|album|track)/([A-Za-z0-9]+)(?:/.*)?$",
        QRegularExpression::CaseInsensitiveOption);
    if (const auto match = pathRe.match(url.path()); match.hasMatch()) {
        return {match.captured(1).toLower(), match.captured(2), false};
    }

    return {};
}

QUrl embedUrlFor(const ParsedUrl &parsed) {
    if (parsed.type.isEmpty() || parsed.id.isEmpty())
        return {};
    return QUrl(QStringLiteral("https://open.spotify.com/embed/%1/%2").arg(parsed.type, parsed.id));
}

bool parseEmbedHtml(const QByteArray &html, PlaylistInfo *out, QString *errorKey) {
    if (!out)
        return false;

    const QString text = QString::fromUtf8(html);
    static const QRegularExpression nextDataRe(
        "<script[^>]*id=\"__NEXT_DATA__\"[^>]*>(.*?)</script>",
        QRegularExpression::DotMatchesEverythingOption);
    const auto match = nextDataRe.match(text);
    if (!match.hasMatch()) {
        if (errorKey)
            *errorKey = QStringLiteral("parse_failed");
        return false;
    }

    QJsonParseError jsonError;
    const QJsonDocument doc = QJsonDocument::fromJson(match.captured(1).toUtf8(), &jsonError);
    if (jsonError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (errorKey)
            *errorKey = QStringLiteral("parse_failed");
        return false;
    }

    const QJsonObject entity = doc.object()
                                   .value("props")
                                   .toObject()
                                   .value("pageProps")
                                   .toObject()
                                   .value("state")
                                   .toObject()
                                   .value("data")
                                   .toObject()
                                   .value("entity")
                                   .toObject();
    if (entity.isEmpty()) {
        if (errorKey)
            *errorKey = QStringLiteral("not_found");
        return false;
    }

    PlaylistInfo info;
    info.type = entity.value("type").toString().toLower();
    info.id = entity.value("id").toString();
    info.title = cleanText(entity.value("title").toString());
    if (info.title.isEmpty())
        info.title = cleanText(entity.value("name").toString());
    info.subtitle = cleanText(entity.value("subtitle").toString());
    if (info.subtitle.isEmpty()) {
        const QJsonArray artists = entity.value("artists").toArray();
        QStringList names;
        for (const QJsonValue &val : artists) {
            const QString n = cleanText(val.toObject().value("name").toString());
            if (!n.isEmpty())
                names << n;
        }
        info.subtitle = names.join(", ");
    }
    info.coverUrl = pickCoverUrl(entity);

    const QJsonArray trackList = entity.value("trackList").toArray();
    if (!trackList.isEmpty()) {
        info.tracks.reserve(trackList.size());
        for (const QJsonValue &val : trackList) {
            const QJsonObject item = val.toObject();
            const QString title = cleanText(item.value("title").toString());
            if (title.isEmpty())
                continue;
            TrackInfo track;
            track.title = title;
            track.artist = cleanText(item.value("subtitle").toString());
            track.durationMs = item.value("duration").toInt(0);
            track.uri = item.value("uri").toString();
            info.tracks.append(track);
        }
    } else if (info.type == "track" && !info.title.isEmpty()) {
        TrackInfo track;
        track.title = info.title;
        track.artist = info.subtitle;
        track.durationMs = entity.value("duration").toInt(0);
        track.uri = entity.value("uri").toString();
        info.tracks.append(track);
    }

    if (info.tracks.isEmpty()) {
        if (errorKey)
            *errorKey = QStringLiteral("empty_playlist");
        return false;
    }

    *out = info;
    return true;
}

QString sanitizeFilename(const QString &name) {
    QString result = cleanText(name);
    static const QRegularExpression forbidden("[\\\\/:*?\"<>|\\x00-\\x1f]");
    result.replace(forbidden, " ");
    result.replace(QRegularExpression("\\s+"), " ");
    while (result.startsWith('.'))
        result.remove(0, 1);
    while (result.endsWith('.') || result.endsWith(' '))
        result.chop(1);
    result = result.trimmed();
    if (result.size() > 140)
        result = result.left(140).trimmed();
    return result.isEmpty() ? QStringLiteral("Untitled") : result;
}

QString formatDuration(int durationMs) {
    if (durationMs <= 0)
        return QStringLiteral("0:00");
    const int totalSeconds = (durationMs + 500) / 1000;
    const int hours = totalSeconds / 3600;
    const int minutes = (totalSeconds % 3600) / 60;
    const int seconds = totalSeconds % 60;
    if (hours > 0) {
        return QStringLiteral("%1:%2:%3")
            .arg(hours)
            .arg(minutes, 2, 10, QChar('0'))
            .arg(seconds, 2, 10, QChar('0'));
    }
    return QStringLiteral("%1:%2").arg(minutes).arg(seconds, 2, 10, QChar('0'));
}

QString quotePostprocessorArg(const QString &value) {
    QString escaped = value;
    escaped.replace('\'', "'\\''");
    return QChar('\'') + escaped + QChar('\'');
}

} // namespace Spotify
