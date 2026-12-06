#include "downloader.h"
#include "spotify.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>
#include <QUrlQuery>

YtDlpDownloader::YtDlpDownloader(QObject *parent) : TrackDownloader(parent) {
    m_killTimer.setSingleShot(true);
    connect(&m_killTimer, &QTimer::timeout, this, [this] {
        if (m_process.state() != QProcess::NotRunning)
            m_process.kill();
    });
    connect(&m_process, &QProcess::readyReadStandardOutput, this, &YtDlpDownloader::handleStdout);
    connect(&m_process, &QProcess::readyReadStandardError, this, &YtDlpDownloader::handleStderr);
    connect(&m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            &YtDlpDownloader::handleFinished);
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart && !m_cancelled) {
            m_killTimer.stop();
            emit finished(false, QStringLiteral("yt-dlp"));
        }
    });

    connect(&m_fetchProcess, &QProcess::readyReadStandardOutput, this,
            [this] { m_fetchStdout.append(m_fetchProcess.readAllStandardOutput()); });
    connect(&m_fetchProcess, &QProcess::readyReadStandardError, this, [this] {
        const QString chunk = QString::fromUtf8(m_fetchProcess.readAllStandardError());
        for (const QString &rawLine : chunk.split('\n', Qt::SkipEmptyParts)) {
            const QString line = rawLine.trimmed();
            if (line.startsWith(QStringLiteral("ERROR:")))
                m_fetchError = line.mid(6).trimmed();
            else if (m_fetchError.isEmpty() && !line.isEmpty())
                m_fetchError = line;
        }
    });
    connect(&m_fetchProcess, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            &YtDlpDownloader::handleFetchFinished);
    connect(&m_fetchProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart && !m_fetchCancelled)
            emit playlistFetched(false, {}, QStringLiteral("yt-dlp"));
    });
}

YtDlpDownloader::~YtDlpDownloader() {
    if (m_process.state() != QProcess::NotRunning) {
        m_cancelled = true;
        m_process.kill();
        m_process.waitForFinished(1000);
    }
    if (m_fetchProcess.state() != QProcess::NotRunning) {
        m_fetchCancelled = true;
        m_fetchProcess.kill();
        m_fetchProcess.waitForFinished(1000);
    }
}

QString YtDlpDownloader::missingTool() const {
    if (QStandardPaths::findExecutable(QStringLiteral("yt-dlp")).isEmpty())
        return QStringLiteral("yt-dlp");
    if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty())
        return QStringLiteral("ffmpeg");
    return {};
}

bool YtDlpDownloader::isRunning() const {
    return m_process.state() != QProcess::NotRunning;
}

QStringList YtDlpDownloader::buildArguments(const QString &target, const QString &outputBasePath, const QString &format,
                                            const QString &title, const QString &artist, const QString &album,
                                            int trackNumber) {
    QStringList metaArgs;
    if (!title.isEmpty())
        metaArgs << QStringLiteral("-metadata") << QStringLiteral("title=") + Spotify::quotePostprocessorArg(title);
    if (!artist.isEmpty())
        metaArgs << QStringLiteral("-metadata") << QStringLiteral("artist=") + Spotify::quotePostprocessorArg(artist);
    if (!album.isEmpty())
        metaArgs << QStringLiteral("-metadata") << QStringLiteral("album=") + Spotify::quotePostprocessorArg(album);
    if (trackNumber > 0)
        metaArgs << QStringLiteral("-metadata") << QStringLiteral("track=%1").arg(trackNumber);

    QStringList args{
        QStringLiteral("--newline"),
        QStringLiteral("--progress"),
        QStringLiteral("--no-playlist"),
        QStringLiteral("--no-warnings"),
        QStringLiteral("-f"),
        QStringLiteral("bestaudio/best"),
        QStringLiteral("-x"),
        QStringLiteral("--audio-format"),
        format,
        QStringLiteral("--audio-quality"),
        QStringLiteral("0"),
    };
    if (!metaArgs.isEmpty()) {
        args << QStringLiteral("--postprocessor-args")
             << QStringLiteral("ExtractAudio+ffmpeg_o:") + metaArgs.join(QChar(' '));
    }
    const bool isDirectUrl =
        target.startsWith(QStringLiteral("http://")) || target.startsWith(QStringLiteral("https://"));
    args << QStringLiteral("-o") << outputBasePath + QStringLiteral(".%(ext)s")
         << (isDirectUrl ? target : QStringLiteral("ytsearch1:") + target);
    return args;
}

QStringList YtDlpDownloader::buildFetchArguments(const QString &url) {
    QStringList args{
        QStringLiteral("--yes-playlist"),
        QStringLiteral("--flat-playlist"),
        QStringLiteral("--dump-single-json"),
        QStringLiteral("--no-warnings"),
    };
    // Dynamic YouTube/YouTube Music Radio mixes (list=RD..., excluding finite
    // editorial RDCLAK playlists) paginate indefinitely unless capped.
    const QString listId = QUrlQuery(QUrl(url)).queryItemValue(QStringLiteral("list"));
    if (listId.startsWith(QStringLiteral("RD")) && !listId.startsWith(QStringLiteral("RDCLAK"))) {
        args << QStringLiteral("--playlist-end") << QStringLiteral("50");
    }
    args << url;
    return args;
}

bool YtDlpDownloader::start(const QString &target, const QString &outputBasePath, const QString &format,
                            const QString &title, const QString &artist, const QString &album, int trackNumber) {
    if (isRunning())
        return false;

    const QString executable = QStandardPaths::findExecutable(QStringLiteral("yt-dlp"));
    if (executable.isEmpty())
        return false;

    m_cancelled = false;
    m_stdoutBuffer.clear();
    m_lastError.clear();
    m_outputBasePath = outputBasePath;

    const QStringList args = buildArguments(target, outputBasePath, format, title, artist, album, trackNumber);
    m_process.start(executable, args);
    return true;
}

void YtDlpDownloader::cancel() {
    if (!isRunning())
        return;
    m_cancelled = true;
    m_process.terminate();
    m_killTimer.start(2000);
}

bool YtDlpDownloader::fetchPlaylist(const QString &url) {
    cancelFetch();
    const QString executable = QStandardPaths::findExecutable(QStringLiteral("yt-dlp"));
    if (executable.isEmpty())
        return false;

    m_fetchCancelled = false;
    m_fetchStdout.clear();
    m_fetchError.clear();
    m_fetchProcess.start(executable, buildFetchArguments(url));
    return true;
}

void YtDlpDownloader::cancelFetch() {
    if (m_fetchProcess.state() == QProcess::NotRunning)
        return;
    m_fetchCancelled = true;
    m_fetchProcess.kill();
    m_fetchProcess.waitForFinished(1000);
}

void YtDlpDownloader::handleFetchFinished(int exitCode, QProcess::ExitStatus exitStatus) {
    m_fetchStdout.append(m_fetchProcess.readAllStandardOutput());
    if (m_fetchCancelled)
        return;
    if (exitStatus == QProcess::NormalExit && exitCode == 0 && !m_fetchStdout.trimmed().isEmpty()) {
        emit playlistFetched(true, m_fetchStdout, {});
    } else {
        emit playlistFetched(false, {}, m_fetchError);
    }
}

void YtDlpDownloader::handleStdout() {
    m_stdoutBuffer.append(m_process.readAllStandardOutput());
    static const QRegularExpression progressRe(QStringLiteral("\\[download\\]\\s+(\\d+(?:\\.\\d+)?)%"));

    int newline = -1;
    while ((newline = m_stdoutBuffer.indexOf('\n')) >= 0) {
        const QString line = QString::fromUtf8(m_stdoutBuffer.left(newline)).trimmed();
        m_stdoutBuffer.remove(0, newline + 1);
        if (line.isEmpty())
            continue;
        if (const auto match = progressRe.match(line); match.hasMatch()) {
            const double pct = qBound(0.0, match.captured(1).toDouble() / 100.0, 1.0);
            emit progress(pct, QStringLiteral("downloading"));
        } else if (line.startsWith(QStringLiteral("[ExtractAudio]"))) {
            emit progress(1.0, QStringLiteral("converting"));
        }
    }
}

void YtDlpDownloader::handleStderr() {
    const QString chunk = QString::fromUtf8(m_process.readAllStandardError());
    for (const QString &rawLine : chunk.split('\n', Qt::SkipEmptyParts)) {
        const QString line = rawLine.trimmed();
        if (line.startsWith(QStringLiteral("ERROR:"))) {
            m_lastError = line.mid(6).trimmed();
        } else if (m_lastError.isEmpty() && !line.isEmpty()) {
            m_lastError = line;
        }
    }
}

void YtDlpDownloader::handleFinished(int exitCode, QProcess::ExitStatus exitStatus) {
    m_killTimer.stop();
    handleStdout();
    handleStderr();

    if (m_cancelled) {
        cleanupPartials();
        emit finished(false, QStringLiteral("cancelled"));
        return;
    }
    if (exitStatus == QProcess::NormalExit && exitCode == 0) {
        emit finished(true, {});
    } else {
        cleanupPartials();
        emit finished(false, m_lastError);
    }
}

void YtDlpDownloader::cleanupPartials() {
    if (m_outputBasePath.isEmpty())
        return;
    const QFileInfo info(m_outputBasePath);
    const QDir dir = info.dir();
    const QString prefix = info.fileName() + QChar('.');
    for (const QFileInfo &entry : dir.entryInfoList(QDir::Files)) {
        const QString name = entry.fileName();
        if (name.startsWith(prefix) && (name.endsWith(QStringLiteral(".part")) || name.endsWith(QStringLiteral(".ytdl"))
                                        || name.endsWith(QStringLiteral(".webm")) || name.endsWith(QStringLiteral(".temp")))) {
            QFile::remove(entry.filePath());
        }
    }
}
