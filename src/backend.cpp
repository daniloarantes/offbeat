#include "backend.h"
#include "portalfolderpicker.h"
#include "spotify.h"
#include "youtube.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QNetworkRequest>
#include <QStandardPaths>
#include <QUrl>

namespace {

constexpr auto kUserAgent =
    "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36";

QString defaultMusicDirectory() {
    const QString home = QDir::homePath();
    QString music = QStandardPaths::writableLocation(QStandardPaths::MusicLocation);
    if (music.isEmpty() || QDir::cleanPath(music) == QDir::cleanPath(home))
        music = home + QStringLiteral("/Music");
    return music;
}

} // namespace

Backend::Backend(QObject *parent, TrackDownloader *downloader, FolderPicker *picker)
    : QObject(parent),
      m_outputDir(defaultMusicDirectory()),
      m_downloader(downloader ? downloader : new YtDlpDownloader(this)),
      m_picker(picker ? picker : new PortalFolderPicker(this)) {
    m_missingTool = m_downloader->missingTool();

    connect(&m_tracks, &TrackModel::countsChanged, this, &Backend::countsChanged);

    connect(m_picker, &FolderPicker::picked, this, [this](const QString &path) { setOutputDir(path); });
    connect(m_picker, &FolderPicker::failed, this, [this](const QString &reason) { setError(reason); });

    connect(m_downloader, &TrackDownloader::progress, this, [this](double fraction, const QString &phase) {
        if (m_activeIndex < 0)
            return;
        m_activeProgress = qBound(0.0, fraction, 1.0);
        m_tracks.setProgress(m_activeIndex, m_activeProgress, phase);
        emit progressChanged();
    });

    connect(m_downloader, &TrackDownloader::finished, this, [this](bool ok, const QString &errorMessage) {
        if (m_activeIndex < 0)
            return;
        const int row = m_activeIndex;
        m_activeIndex = -1;
        m_activeProgress = 0.0;

        if (!m_downloading) {
            // Cancelled while running.
            m_tracks.setStatus(row, QStringLiteral("idle"), 0.0);
            emit progressChanged();
            return;
        }

        if (ok) {
            const QString file = trackOutputBasePath(row) + QChar('.') + m_format;
            m_tracks.setStatus(row, QStringLiteral("done"), 1.0, {}, file);
        } else {
            m_tracks.setStatus(row, QStringLiteral("failed"), 0.0, errorMessage);
        }
        ++m_queueFinished;
        emit progressChanged();
        startNextInQueue();
    });

    connect(m_downloader, &TrackDownloader::playlistFetched, this,
            [this](bool ok, const QByteArray &jsonData, const QString &errorMessage) {
                if (!m_loading)
                    return;
                m_loading = false;
                emit loadingChanged();
                if (!ok) {
                    setError(QStringLiteral("youtube_error"), errorMessage);
                    return;
                }
                loadYouTubeJson(jsonData, m_url);
            });
}

Backend::~Backend() {
    if (m_activeReply) {
        m_activeReply->abort();
        m_activeReply->deleteLater();
    }
    if (m_downloader) {
        m_downloader->cancelFetch();
        if (m_downloader->isRunning())
            m_downloader->cancel();
    }
}

void Backend::setUrl(const QString &url) {
    if (m_url == url)
        return;
    m_url = url;
    emit urlChanged();
}

void Backend::setOutputDir(const QString &dir) {
    const QString trimmed = dir.trimmed();
    if (trimmed.isEmpty() || m_outputDir == trimmed)
        return;
    m_outputDir = trimmed;
    emit outputDirChanged();
}

QString Backend::targetFolder() const {
    if (m_playlistTitle.isEmpty())
        return m_outputDir;
    return QDir(m_outputDir).filePath(Spotify::sanitizeFilename(m_playlistTitle));
}

void Backend::setFormat(const QString &format) {
    static const QStringList allowed{
        QStringLiteral("opus"),
        QStringLiteral("flac"),
        QStringLiteral("m4a"),
        QStringLiteral("mp3"),
    };
    const QString lower = format.trimmed().toLower();
    if (!allowed.contains(lower) || m_format == lower)
        return;
    m_format = lower;
    emit formatChanged();
}

double Backend::overallProgress() const {
    if (m_queueTotal <= 0)
        return 0.0;
    const double current = m_activeIndex >= 0 ? m_activeProgress : 0.0;
    return qBound(0.0, (static_cast<double>(m_queueFinished) + current) / static_cast<double>(m_queueTotal), 1.0);
}

void Backend::setError(const QString &key, const QString &detail) {
    if (m_errorKey == key && m_errorDetail == detail)
        return;
    m_errorKey = key;
    m_errorDetail = detail;
    emit errorChanged();
}

void Backend::clearError() {
    setError({});
}

void Backend::loadUrl(const QString &input) {
    const QString trimmed = input.trimmed();
    setUrl(trimmed);
    clearError();

    if (trimmed.isEmpty()) {
        setError(QStringLiteral("invalid_url"));
        return;
    }

    const Spotify::ParsedUrl parsedSpotify = Spotify::parseUrl(trimmed);
    const bool isYouTube = !parsedSpotify.valid() && YouTube::isYouTubeUrl(trimmed);
    if (!parsedSpotify.valid() && !isYouTube) {
        setError(QStringLiteral("invalid_url"));
        return;
    }

    if (m_downloading)
        cancelDownload();

    if (m_activeReply) {
        m_activeReply->abort();
        m_activeReply->deleteLater();
        m_activeReply = nullptr;
    }
    m_downloader->cancelFetch();

    if (isYouTube) {
        m_missingTool = m_downloader->missingTool();
        emit missingToolChanged();
        if (m_missingTool == QStringLiteral("yt-dlp")) {
            setError(QStringLiteral("missing_tool"), m_missingTool);
            return;
        }
        m_loading = true;
        emit loadingChanged();
        if (!m_downloader->fetchPlaylist(YouTube::normalizeUrl(trimmed))) {
            m_loading = false;
            emit loadingChanged();
            setError(QStringLiteral("missing_tool"), QStringLiteral("yt-dlp"));
        }
        return;
    }

    m_loading = true;
    emit loadingChanged();

    if (parsedSpotify.isShortLink) {
        resolveShortLink(QUrl::fromUserInput(trimmed));
    } else {
        fetchEmbedPage(Spotify::embedUrlFor(parsedSpotify));
    }
}

void Backend::resolveShortLink(const QUrl &shortUrl) {
    QNetworkRequest request(shortUrl);
    request.setHeader(QNetworkRequest::UserAgentHeader, QString::fromLatin1(kUserAgent));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(15000);

    QNetworkReply *reply = m_network.get(request);
    m_activeReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        if (m_activeReply != reply)
            return;
        m_activeReply = nullptr;

        if (reply->error() != QNetworkReply::NoError) {
            m_loading = false;
            emit loadingChanged();
            setError(QStringLiteral("network_error"), reply->errorString());
            return;
        }

        const Spotify::ParsedUrl resolved = Spotify::parseUrl(reply->url().toString());
        if (!resolved.valid() || resolved.isShortLink) {
            m_loading = false;
            emit loadingChanged();
            setError(QStringLiteral("invalid_url"));
            return;
        }
        fetchEmbedPage(Spotify::embedUrlFor(resolved));
    });
}

void Backend::fetchEmbedPage(const QUrl &embedUrl) {
    QNetworkRequest request(embedUrl);
    request.setHeader(QNetworkRequest::UserAgentHeader, QString::fromLatin1(kUserAgent));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(15000);

    QNetworkReply *reply = m_network.get(request);
    m_activeReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        if (m_activeReply != reply)
            return;
        m_activeReply = nullptr;

        m_loading = false;
        emit loadingChanged();

        if (reply->error() != QNetworkReply::NoError) {
            setError(QStringLiteral("network_error"), reply->errorString());
            return;
        }

        loadEmbedHtml(reply->readAll(), m_url);
    });
}

void Backend::applyPlaylistInfo(const Spotify::PlaylistInfo &info) {
    clearError();
    m_playlistTitle = info.title;
    m_playlistSubtitle = info.subtitle;
    m_coverUrl = info.coverUrl;
    m_tracks.setTracks(info.tracks);
    m_queue.clear();
    m_queueTotal = 0;
    m_queueFinished = 0;
    m_activeIndex = -1;
    m_activeProgress = 0.0;

    emit playlistChanged();
    emit outputDirChanged();
    emit progressChanged();
}

bool Backend::loadEmbedHtml(const QByteArray &html, const QString &sourceUrl) {
    if (!sourceUrl.isEmpty())
        setUrl(sourceUrl);

    Spotify::PlaylistInfo info;
    QString error;
    if (!Spotify::parseEmbedHtml(html, &info, &error)) {
        setError(error);
        return false;
    }

    applyPlaylistInfo(info);
    return true;
}

bool Backend::loadYouTubeJson(const QByteArray &json, const QString &sourceUrl) {
    if (!sourceUrl.isEmpty())
        setUrl(sourceUrl);

    Spotify::PlaylistInfo info;
    QString error;
    if (!YouTube::parseFlatPlaylistJson(json, &info, &error)) {
        setError(error);
        return false;
    }

    applyPlaylistInfo(info);
    return true;
}

bool Backend::loadLocalFile(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        setError(QStringLiteral("parse_failed"));
        return false;
    }
    const QByteArray data = file.readAll();
    if (data.trimmed().startsWith('{')) {
        return loadYouTubeJson(data);
    }
    Spotify::PlaylistInfo preview;
    QString displayUrl;
    if (Spotify::parseEmbedHtml(data, &preview) && !preview.type.isEmpty() && !preview.id.isEmpty())
        displayUrl = QStringLiteral("https://open.spotify.com/%1/%2").arg(preview.type, preview.id);
    return loadEmbedHtml(data, displayUrl);
}

QString Backend::trackOutputBasePath(int row) const {
    const TrackItem &track = m_tracks.at(row);
    const int width = m_tracks.rowCount() >= 100 ? 3 : 2;
    const QString prefix = QStringLiteral("%1").arg(track.number, width, 10, QChar('0'));
    // Avoid duplicating "Artist - Artist - Title" for YouTube titles that already include the artist.
    const bool titleIncludesArtist =
        !track.artist.isEmpty()
        && track.title.startsWith(track.artist + QStringLiteral(" - "), Qt::CaseInsensitive);
    const QString label =
        (track.artist.isEmpty() || titleIncludesArtist) ? track.title : (track.artist + QStringLiteral(" - ") + track.title);
    const QString fileBase = prefix + QStringLiteral(" - ") + Spotify::sanitizeFilename(label);
    return QDir(targetFolder()).filePath(fileBase);
}

void Backend::startDownload() {
    if (m_downloading || m_tracks.rowCount() == 0)
        return;

    m_missingTool = m_downloader->missingTool();
    emit missingToolChanged();
    if (!m_missingTool.isEmpty()) {
        setError(QStringLiteral("missing_tool"), m_missingTool);
        return;
    }

    QList<int> rows;
    for (int i = 0; i < m_tracks.rowCount(); ++i) {
        if (m_tracks.at(i).selected)
            rows << i;
    }
    if (rows.isEmpty())
        return;

    startQueue(rows);
}

void Backend::retryFailed() {
    if (m_downloading)
        return;

    m_missingTool = m_downloader->missingTool();
    emit missingToolChanged();
    if (!m_missingTool.isEmpty()) {
        setError(QStringLiteral("missing_tool"), m_missingTool);
        return;
    }

    QList<int> rows;
    for (int i = 0; i < m_tracks.rowCount(); ++i) {
        if (m_tracks.at(i).status == QStringLiteral("failed"))
            rows << i;
    }
    if (rows.isEmpty())
        return;

    startQueue(rows);
}

void Backend::startQueue(const QList<int> &rows) {
    clearError();
    const QString folder = targetFolder();
    if (!QDir().mkpath(folder)) {
        setError(QStringLiteral("folder_error"), folder);
        return;
    }

    m_queue.clear();
    for (int row : rows) {
        m_tracks.setStatus(row, QStringLiteral("queued"), 0.0, {});
        m_queue.enqueue(row);
    }

    m_queueTotal = static_cast<int>(rows.size());
    m_queueFinished = 0;
    m_activeIndex = -1;
    m_activeProgress = 0.0;
    m_downloading = true;
    m_locker = std::make_unique<QEventLoopLocker>();
    emit downloadingChanged();
    emit progressChanged();

    startNextInQueue();
}

void Backend::startNextInQueue() {
    while (!m_queue.isEmpty()) {
        const int row = m_queue.dequeue();
        const QString basePath = trackOutputBasePath(row);
        const QString finalFile = basePath + QChar('.') + m_format;

        if (const QFileInfo existing(finalFile); existing.exists() && existing.size() > 0) {
            m_tracks.setStatus(row, QStringLiteral("skipped"), 1.0, {}, finalFile);
            ++m_queueFinished;
            emit progressChanged();
            continue;
        }

        const TrackItem &track = m_tracks.at(row);
        const QString target = !track.sourceUrl.isEmpty()
                                   ? track.sourceUrl
                                   : (track.artist.isEmpty()
                                          ? (track.title + QStringLiteral(" audio"))
                                          : (track.artist + QStringLiteral(" - ") + track.title + QStringLiteral(" audio")));

        m_activeIndex = row;
        m_activeProgress = 0.0;
        m_tracks.setStatus(row, QStringLiteral("downloading"), 0.0, {});
        emit progressChanged();

        if (!m_downloader->start(target, basePath, m_format, track.title, track.artist, m_playlistTitle,
                                 track.number)) {
            m_tracks.setStatus(row, QStringLiteral("failed"), 0.0, QStringLiteral("yt-dlp"));
            m_activeIndex = -1;
            ++m_queueFinished;
            emit progressChanged();
            continue;
        }
        return;
    }

    finishQueue();
}

void Backend::finishQueue() {
    m_downloading = false;
    m_activeIndex = -1;
    m_activeProgress = 0.0;
    m_locker.reset();
    emit downloadingChanged();
    emit progressChanged();
}

void Backend::cancelDownload() {
    if (!m_downloading)
        return;
    m_downloading = false;
    m_queue.clear();
    if (m_downloader->isRunning())
        m_downloader->cancel();
    m_activeIndex = -1;
    m_activeProgress = 0.0;
    m_tracks.resetQueuedToIdle();
    m_locker.reset();
    emit downloadingChanged();
    emit progressChanged();
}

void Backend::toggleDownload() {
    if (m_downloading)
        cancelDownload();
    else
        startDownload();
}

void Backend::toggleTrack(int index) {
    if (m_downloading)
        return;
    m_tracks.toggleSelected(index);
}

void Backend::selectAll() {
    if (m_downloading)
        return;
    m_tracks.setAllSelected(true);
}

void Backend::selectNone() {
    if (m_downloading)
        return;
    m_tracks.setAllSelected(false);
}

void Backend::toggleSelectAll() {
    if (m_downloading)
        return;
    if (selectedCount() == trackCount())
        selectNone();
    else
        selectAll();
}

void Backend::chooseOutputDir() {
    if (m_downloading)
        return;
    m_picker->pickFolder(tr("Choose download folder"), m_outputDir);
}

void Backend::openOutputDir() {
    const QString folder = targetFolder();
    QDir().mkpath(folder);
    QDesktopServices::openUrl(QUrl::fromLocalFile(folder));
}
