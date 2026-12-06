#pragma once

#include "spotify.h"

#include <QByteArray>
#include <QString>

namespace YouTube {

// Returns true for YouTube and YouTube Music playlist, album, mix, or video URLs.
bool isYouTubeUrl(const QString &input);

// Normalizes user input into a canonical https URL suitable for yt-dlp.
QString normalizeUrl(const QString &input);

// Parses the JSON produced by `yt-dlp --yes-playlist --flat-playlist --dump-single-json`.
bool parseFlatPlaylistJson(const QByteArray &json, Spotify::PlaylistInfo *out, QString *errorKey = nullptr);

} // namespace YouTube
