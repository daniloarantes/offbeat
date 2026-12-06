#pragma once

#include "downloader.h"
#include "folderpicker.h"
#include "trackmodel.h"

#include <QEventLoopLocker>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QPointer>
#include <QQueue>
#include <QString>
#include <memory>

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString url READ url WRITE setUrl NOTIFY urlChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(bool downloading READ downloading NOTIFY downloadingChanged)
    Q_PROPERTY(QString playlistTitle READ playlistTitle NOTIFY playlistChanged)
    Q_PROPERTY(QString playlistSubtitle READ playlistSubtitle NOTIFY playlistChanged)
    Q_PROPERTY(QString coverUrl READ coverUrl NOTIFY playlistChanged)
    Q_PROPERTY(int trackCount READ trackCount NOTIFY countsChanged)
    Q_PROPERTY(int selectedCount READ selectedCount NOTIFY countsChanged)
    Q_PROPERTY(int completedCount READ completedCount NOTIFY countsChanged)
    Q_PROPERTY(int failedCount READ failedCount NOTIFY countsChanged)
    Q_PROPERTY(int queueTotal READ queueTotal NOTIFY progressChanged)
    Q_PROPERTY(int queueFinished READ queueFinished NOTIFY progressChanged)
    Q_PROPERTY(int activeIndex READ activeIndex NOTIFY progressChanged)
    Q_PROPERTY(double overallProgress READ overallProgress NOTIFY progressChanged)
    Q_PROPERTY(QString outputDir READ outputDir WRITE setOutputDir NOTIFY outputDirChanged)
    Q_PROPERTY(QString targetFolder READ targetFolder NOTIFY outputDirChanged)
    Q_PROPERTY(QString format READ format WRITE setFormat NOTIFY formatChanged)
    Q_PROPERTY(QString errorKey READ errorKey NOTIFY errorChanged)
    Q_PROPERTY(QString errorDetail READ errorDetail NOTIFY errorChanged)
    Q_PROPERTY(QString missingTool READ missingTool NOTIFY missingToolChanged)
    Q_PROPERTY(TrackModel *tracks READ tracks CONSTANT)

public:
    explicit Backend(QObject *parent = nullptr, TrackDownloader *downloader = nullptr, FolderPicker *picker = nullptr);
    ~Backend() override;

    QString url() const { return m_url; }
    void setUrl(const QString &url);

    bool loading() const { return m_loading; }
    bool downloading() const { return m_downloading; }
    QString playlistTitle() const { return m_playlistTitle; }
    QString playlistSubtitle() const { return m_playlistSubtitle; }
    QString coverUrl() const { return m_coverUrl; }

    int trackCount() const { return m_tracks.rowCount(); }
    int selectedCount() const { return m_tracks.selectedCount(); }
    int completedCount() const { return m_tracks.completedCount(); }
    int failedCount() const { return m_tracks.failedCount(); }
    int queueTotal() const { return m_queueTotal; }
    int queueFinished() const { return m_queueFinished; }
    int activeIndex() const { return m_activeIndex; }
    double overallProgress() const;

    QString outputDir() const { return m_outputDir; }
    void setOutputDir(const QString &dir);
    QString targetFolder() const;

    QString format() const { return m_format; }
    void setFormat(const QString &format);

    QString errorKey() const { return m_errorKey; }
    QString errorDetail() const { return m_errorDetail; }
    QString missingTool() const { return m_missingTool; }

    TrackModel *tracks() { return &m_tracks; }

    // Loads playlist metadata from a Spotify, YouTube, or YouTube Music share URL.
    Q_INVOKABLE void loadUrl(const QString &input);
    // Loads playlist metadata from an already-fetched Spotify embed HTML buffer.
    bool loadEmbedHtml(const QByteArray &html, const QString &sourceUrl = {});
    // Loads playlist metadata from yt-dlp --flat-playlist --dump-single-json output.
    bool loadYouTubeJson(const QByteArray &json, const QString &sourceUrl = {});
    // Loads a local embed HTML or yt-dlp JSON file (useful for offline testing and screenshots).
    bool loadLocalFile(const QString &path);

    Q_INVOKABLE void startDownload();
    Q_INVOKABLE void retryFailed();
    Q_INVOKABLE void cancelDownload();
    Q_INVOKABLE void toggleDownload();

    Q_INVOKABLE void toggleTrack(int index);
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void selectNone();
    Q_INVOKABLE void toggleSelectAll();

    Q_INVOKABLE void chooseOutputDir();
    Q_INVOKABLE void openOutputDir();
    Q_INVOKABLE void clearError();

    QString trackOutputBasePath(int row) const;

signals:
    void urlChanged();
    void loadingChanged();
    void downloadingChanged();
    void playlistChanged();
    void countsChanged();
    void progressChanged();
    void outputDirChanged();
    void formatChanged();
    void errorChanged();
    void missingToolChanged();

private:
    void setError(const QString &key, const QString &detail = {});
    void applyPlaylistInfo(const Spotify::PlaylistInfo &info);
    void fetchEmbedPage(const QUrl &embedUrl);
    void resolveShortLink(const QUrl &shortUrl);
    void startQueue(const QList<int> &rows);
    void startNextInQueue();
    void finishQueue();

    QString m_url;
    bool m_loading = false;
    bool m_downloading = false;
    QString m_playlistTitle;
    QString m_playlistSubtitle;
    QString m_coverUrl;
    QString m_outputDir;
    QString m_format = QStringLiteral("opus");
    QString m_errorKey;
    QString m_errorDetail;
    QString m_missingTool;

    TrackModel m_tracks;
    QNetworkAccessManager m_network;
    QPointer<QNetworkReply> m_activeReply;

    TrackDownloader *m_downloader = nullptr;
    FolderPicker *m_picker = nullptr;

    QQueue<int> m_queue;
    int m_queueTotal = 0;
    int m_queueFinished = 0;
    int m_activeIndex = -1;
    double m_activeProgress = 0.0;
    // Holds the event loop alive while downloads are running so closing the
    // window never truncates an active track unless the user cancels.
    std::unique_ptr<QEventLoopLocker> m_locker;
};
