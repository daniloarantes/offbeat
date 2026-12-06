#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QUrl>

namespace Spotify {

struct TrackInfo {
    QString title;
    QString artist;
    int durationMs = 0;
    QString uri;
    QString sourceUrl; // Set for direct YouTube/YouTube Music links; empty for Spotify search.
};

struct PlaylistInfo {
    QString type; // "playlist", "album", or "track"
    QString id;
    QString title;
    QString subtitle;
    QString coverUrl;
    QList<TrackInfo> tracks;
};

struct ParsedUrl {
    QString type; // "playlist", "album", or "track"
    QString id;
    bool isShortLink = false;

    bool valid() const { return isShortLink || (!type.isEmpty() && !id.isEmpty()); }
};

// Parses open.spotify.com URLs (including /intl-xx/ and /embed/ prefixes),
// spotify: URIs, and short links like spotify.link.
ParsedUrl parseUrl(const QString &input);

// Returns the public Spotify embed URL for a parsed playlist, album, or track.
QUrl embedUrlFor(const ParsedUrl &parsed);

// Extracts playlist/album/track metadata and trackList from a Spotify embed HTML page.
bool parseEmbedHtml(const QByteArray &html, PlaylistInfo *out, QString *errorKey = nullptr);

// Produces a filesystem-safe filename component (no path separators or reserved characters).
QString sanitizeFilename(const QString &name);

// Formats milliseconds as m:ss or h:mm:ss.
QString formatDuration(int durationMs);

// Shell-quotes a value safely for yt-dlp's shlex-parsed --postprocessor-args.
QString quotePostprocessorArg(const QString &value);

} // namespace Spotify
