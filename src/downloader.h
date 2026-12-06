#pragma once

#include <QObject>
#include <QProcess>
#include <QString>
#include <QTimer>

// Abstract audio downloader so Backend runs yt-dlp in production and tests can
// inject a deterministic fake without spawning external processes or network I/O.
class TrackDownloader : public QObject {
    Q_OBJECT

public:
    explicit TrackDownloader(QObject *parent = nullptr) : QObject(parent) {}
    ~TrackDownloader() override = default;

    virtual QString missingTool() const = 0;
    virtual bool isRunning() const = 0;
    virtual bool start(const QString &query, const QString &outputBasePath, const QString &format,
                       const QString &title, const QString &artist, const QString &album, int trackNumber) = 0;
    virtual void cancel() = 0;

signals:
    // phase is "downloading" or "converting"; fraction is in [0.0, 1.0].
    void progress(double fraction, const QString &phase);
    void finished(bool ok, const QString &errorMessage);
};

class YtDlpDownloader : public TrackDownloader {
    Q_OBJECT

public:
    explicit YtDlpDownloader(QObject *parent = nullptr);
    ~YtDlpDownloader() override;

    QString missingTool() const override;
    bool isRunning() const override;
    bool start(const QString &query, const QString &outputBasePath, const QString &format,
               const QString &title, const QString &artist, const QString &album, int trackNumber) override;
    void cancel() override;

    static QStringList buildArguments(const QString &query, const QString &outputBasePath, const QString &format,
                                      const QString &title, const QString &artist, const QString &album,
                                      int trackNumber);

private:
    void handleStdout();
    void handleStderr();
    void handleFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void cleanupPartials();

    QProcess m_process;
    QTimer m_killTimer;
    QByteArray m_stdoutBuffer;
    QString m_lastError;
    QString m_outputBasePath;
    bool m_cancelled = false;
};
