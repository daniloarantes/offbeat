#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "downloader.h"
#include "folderpicker.h"
#include "spotify.h"
#include "theme.h"
#include "translator.h"
#include "youtube.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

// The window's item with this objectName. What a Repeater, ListView or Loader
// makes isn't a QObject child of the window, so findChild never finds it; walk
// the items instead. Popups aren't items: find those with findChild.
QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

// A hyprctl that answers with response.json beside it and counts its calls.
QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// Every text the sources hand to qsTr() or tr(), and whether a call passes it
// a count. It walks the code a token at a time, so a string never hides a
// comment or the other way round, C++'s adjacent literals join, and QML's
// single quotes count. A text that isn't a literal can't be in a catalog.
QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                // The arguments after the text, to the call's closing parenthesis.
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

QByteArray samplePlaylistHtml(const QString &coverUrl = QStringLiteral("https://example.invalid/cover.jpg")) {
    // Uses \u00a0 in artist subtitle to mirror real Spotify embed output.
    const QString visual = coverUrl.isEmpty()
                               ? QStringLiteral("{}")
                               : QStringLiteral("{\"image\":[{\"url\":\"%1\",\"maxWidth\":640}]}").arg(coverUrl);
    return QStringLiteral(
               "<!doctype html><html><body>"
               "<script id=\"__NEXT_DATA__\" type=\"application/json\">"
               "{\"props\":{\"pageProps\":{\"state\":{\"data\":{\"entity\":{"
               "\"type\":\"playlist\","
               "\"id\":\"37i9dQZF1EIYnX1H0s7VDv\","
               "\"title\":\"Road Trip Mix\","
               "\"subtitle\":\"Spotify\","
               "\"visualIdentity\":%1,"
               "\"trackList\":["
               "{\"title\":\"Fields Of Gold\",\"subtitle\":\"Sting\",\"duration\":222120,\"uri\":\"spotify:track:1\"},"
               "{\"title\":\"All For Love\",\"subtitle\":\"Rod Stewart,\u00a0Bryan Adams,\u00a0Sting\",\"duration\":287493,\"uri\":\"spotify:track:2\"},"
               "{\"title\":\"Ordinary World\",\"subtitle\":\"Duran Duran\",\"duration\":340200,\"uri\":\"spotify:track:3\"}"
               "]}}}}}}"
               "</script></body></html>")
        .arg(visual)
        .toUtf8();
}

class FakeDownloader : public TrackDownloader {
public:
    QString toolMissing;
    bool running = false;
    QStringList startedQueries;
    QStringList startedFormats;
    QString lastOutputBase;
    QString lastFetchUrl;

    QString missingTool() const override { return toolMissing; }
    bool isRunning() const override { return running; }

    bool start(const QString &query, const QString &outputBasePath, const QString &format, const QString &,
               const QString &, const QString &, int) override {
        running = true;
        startedQueries << query;
        startedFormats << format;
        lastOutputBase = outputBasePath;
        return true;
    }

    void cancel() override {
        running = false;
        emit finished(false, QStringLiteral("cancelled"));
    }

    bool fetchPlaylist(const QString &url) override {
        lastFetchUrl = url;
        return true;
    }

    void cancelFetch() override {}

    void emitProgress(double fraction, const QString &phase) { emit progress(fraction, phase); }

    void finishCurrent(bool ok, const QString &error = {}) {
        running = false;
        emit finished(ok, error);
    }

    void finishFetch(bool ok, const QByteArray &json, const QString &error = {}) {
        emit playlistFetched(ok, json, error);
    }
};

class FakeFolderPicker : public FolderPicker {
public:
    QString lastTitle;
    QString lastCurrent;
    QString nextPick;

    void pickFolder(const QString &title, const QString &currentFolder) override {
        lastTitle = title;
        lastCurrent = currentFolder;
        if (!nextPick.isEmpty())
            emit picked(nextPick);
    }
};

} // namespace

class MixtapeTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void spotifyUrlParsing() {
        const auto playlist = Spotify::parseUrl(
            "https://open.spotify.com/playlist/37i9dQZF1EIYnX1H0s7VDv?si=p8Vh8r-aTDa-D0ERcdrc9w");
        QVERIFY(playlist.valid());
        QCOMPARE(playlist.type, QString("playlist"));
        QCOMPARE(playlist.id, QString("37i9dQZF1EIYnX1H0s7VDv"));
        QCOMPARE(Spotify::embedUrlFor(playlist).toString(),
                 QString("https://open.spotify.com/embed/playlist/37i9dQZF1EIYnX1H0s7VDv"));

        const auto intlAlbum = Spotify::parseUrl("https://open.spotify.com/intl-pt/album/4aawyAB9vmqN3uQ7FjRGTy");
        QVERIFY(intlAlbum.valid());
        QCOMPARE(intlAlbum.type, QString("album"));
        QCOMPARE(intlAlbum.id, QString("4aawyAB9vmqN3uQ7FjRGTy"));

        const auto uriTrack = Spotify::parseUrl("spotify:track:0I1DJdLt9BKOb7GWmWxCjo");
        QVERIFY(uriTrack.valid());
        QCOMPARE(uriTrack.type, QString("track"));
        QCOMPARE(uriTrack.id, QString("0I1DJdLt9BKOb7GWmWxCjo"));

        const auto shortLink = Spotify::parseUrl("https://spotify.link/abc123XYZ");
        QVERIFY(shortLink.valid());
        QVERIFY(shortLink.isShortLink);

        QVERIFY(!Spotify::parseUrl("https://example.com/playlist/123").valid());
        QVERIFY(!Spotify::parseUrl("not a url").valid());
    }

    void spotifyEmbedParsing() {
        Spotify::PlaylistInfo info;
        QString error;
        QVERIFY(Spotify::parseEmbedHtml(samplePlaylistHtml(), &info, &error));
        QCOMPARE(info.title, QString("Road Trip Mix"));
        QCOMPARE(info.subtitle, QString("Spotify"));
        QCOMPARE(info.coverUrl, QString("https://example.invalid/cover.jpg"));
        QCOMPARE(info.tracks.size(), 3);
        QCOMPARE(info.tracks[1].artist, QString("Rod Stewart, Bryan Adams, Sting"));
        QCOMPARE(Spotify::formatDuration(info.tracks[0].durationMs), QString("3:42"));
        QCOMPARE(Spotify::formatDuration(3661000), QString("1:01:01"));

        // Single track entity without a trackList array.
        const QByteArray singleTrackHtml(
            "<script id=\"__NEXT_DATA__\" type=\"application/json\">"
            "{\"props\":{\"pageProps\":{\"state\":{\"data\":{\"entity\":{"
            "\"type\":\"track\",\"id\":\"abc\",\"title\":\"Fragile\","
            "\"artists\":[{\"name\":\"Sting\"}],\"duration\":236306}}}}}}"
            "</script>");
        Spotify::PlaylistInfo single;
        QVERIFY(Spotify::parseEmbedHtml(singleTrackHtml, &single, &error));
        QCOMPARE(single.tracks.size(), 1);
        QCOMPARE(single.tracks[0].title, QString("Fragile"));
        QCOMPARE(single.tracks[0].artist, QString("Sting"));

        // Malformed HTML fails with parse_failed.
        Spotify::PlaylistInfo bad;
        QVERIFY(!Spotify::parseEmbedHtml("<html>no data</html>", &bad, &error));
        QCOMPARE(error, QString("parse_failed"));
    }

    void filenameSanitizationAndArguments() {
        QCOMPARE(Spotify::sanitizeFilename("AC/DC: Back * In <Black>?"), QString("AC DC Back In Black"));
        QCOMPARE(Spotify::sanitizeFilename("..."), QString("Untitled"));
        QCOMPARE(Spotify::quotePostprocessorArg("Don't Stop"), QString("'Don'\\''t Stop'"));

        const QStringList args = YtDlpDownloader::buildArguments(
            "Sting - Fields Of Gold audio", "/tmp/01 - Sting - Fields Of Gold", "opus", "Fields Of Gold", "Sting",
            "Sting Mix", 1);
        QVERIFY(args.contains("bestaudio/best"));
        QVERIFY(args.contains("opus"));
        QVERIFY(args.contains("ytsearch1:Sting - Fields Of Gold audio"));

        // Direct YouTube URLs are passed straight to yt-dlp without ytsearch1:.
        const QStringList directArgs = YtDlpDownloader::buildArguments(
            "https://music.youtube.com/watch?v=KLVq0IAzh1A", "/tmp/01 - Sting - Fields Of Gold", "opus",
            "Fields Of Gold", "Sting", "Sting Mix", 1);
        QVERIFY(directArgs.contains("https://music.youtube.com/watch?v=KLVq0IAzh1A"));
        QVERIFY(!directArgs.contains("ytsearch1:https://music.youtube.com/watch?v=KLVq0IAzh1A"));

        // Infinite YouTube Radio mixes are capped, while regular playlists fetch all items.
        const QStringList mixArgs =
            YtDlpDownloader::buildFetchArguments("https://music.youtube.com/watch?v=KLVq0IAzh1A&list=RDKLVq0IAzh1A");
        QVERIFY(mixArgs.contains("--playlist-end"));
        const QStringList plArgs =
            YtDlpDownloader::buildFetchArguments("https://music.youtube.com/playlist?list=PLMC9KNkIncKtPzgY-5rmhvj7fax8fdxoj");
        QVERIFY(!plArgs.contains("--playlist-end"));
    }

    void youtubeUrlParsing() {
        QVERIFY(YouTube::isYouTubeUrl("https://www.youtube.com/playlist?list=PLMC9KNkIncKtPzgY-5rmhvj7fax8fdxoj"));
        QVERIFY(YouTube::isYouTubeUrl("https://music.youtube.com/playlist?list=PLMC9KNkIncKtPzgY-5rmhvj7fax8fdxoj"));
        QVERIFY(YouTube::isYouTubeUrl("https://music.youtube.com/watch?v=KLVq0IAzh1A&list=RDKLVq0IAzh1A"));
        QVERIFY(YouTube::isYouTubeUrl("https://www.youtube.com/watch?v=KLVq0IAzh1A"));
        QVERIFY(YouTube::isYouTubeUrl("https://m.youtube.com/playlist?list=OLAK5uy_abc123"));
        QVERIFY(YouTube::isYouTubeUrl("https://youtu.be/KLVq0IAzh1A"));
        QVERIFY(YouTube::isYouTubeUrl("https://music.youtube.com/browse/MPREb_12345"));

        QVERIFY(!YouTube::isYouTubeUrl("https://www.youtube.com/"));
        QVERIFY(!YouTube::isYouTubeUrl("https://music.youtube.com/"));
        QVERIFY(!YouTube::isYouTubeUrl("https://example.com/playlist?list=PL123"));
    }

    void youtubeFlatPlaylistParsing() {
        const QByteArray playlistJson(
            "{"
            "\"_type\":\"playlist\","
            "\"id\":\"PL123\","
            "\"title\":\"Acoustic Essentials\","
            "\"uploader\":\"by Demo Channel\","
            "\"webpage_url\":\"https://music.youtube.com/playlist?list=PL123\","
            "\"thumbnails\":[{\"url\":\"https://example.invalid/small.jpg\",\"width\":120},"
            "{\"url\":\"https://example.invalid/large.jpg\",\"width\":640}],"
            "\"entries\":["
            "{\"id\":\"vid1\",\"title\":\"Fields Of Gold\",\"channel\":\"Sting - Topic\",\"duration\":222,\"url\":\"https://music.youtube.com/watch?v=vid1\"},"
            "{\"id\":\"vid2\",\"title\":\"[Deleted video]\",\"url\":\"https://www.youtube.com/watch?v=vid2\"},"
            "{\"id\":\"vid3\",\"title\":\"Sting - Fragile\",\"uploader\":\"Sting\",\"duration\":236.4,\"url\":\"vid3\"}"
            "]}");
        Spotify::PlaylistInfo info;
        QString error;
        QVERIFY(YouTube::parseFlatPlaylistJson(playlistJson, &info, &error));
        QCOMPARE(info.title, QString("Acoustic Essentials"));
        QCOMPARE(info.subtitle, QString("Demo Channel"));
        QCOMPARE(info.coverUrl, QString("https://example.invalid/large.jpg"));
        QCOMPARE(info.tracks.size(), 2);
        QCOMPARE(info.tracks[0].artist, QString("Sting"));
        QCOMPARE(info.tracks[0].sourceUrl, QString("https://music.youtube.com/watch?v=vid1"));
        QCOMPARE(info.tracks[0].durationMs, 222000);
        QCOMPARE(info.tracks[1].sourceUrl, QString("https://www.youtube.com/watch?v=vid3"));
        QCOMPARE(info.tracks[1].durationMs, 236400);

        // Single track JSON without entries.
        const QByteArray singleJson(
            "{\"_type\":\"video\",\"id\":\"KLVq0IAzh1A\",\"title\":\"Fields Of Gold\","
            "\"channel\":\"Sting - Topic\",\"duration\":218,\"webpage_url\":\"https://music.youtube.com/watch?v=KLVq0IAzh1A\"}");
        Spotify::PlaylistInfo single;
        QVERIFY(YouTube::parseFlatPlaylistJson(singleJson, &single, &error));
        QCOMPARE(single.tracks.size(), 1);
        QCOMPARE(single.tracks[0].sourceUrl, QString("https://music.youtube.com/watch?v=KLVq0IAzh1A"));

        Spotify::PlaylistInfo bad;
        QVERIFY(!YouTube::parseFlatPlaylistJson("not json", &bad, &error));
        QCOMPARE(error, QString("parse_failed"));
    }

    void backendYouTubeLifecycle() {
        QTemporaryDir musicDir;
        auto *downloader = new FakeDownloader;
        auto *picker = new FakeFolderPicker;
        Backend backend(nullptr, downloader, picker);
        downloader->setParent(&backend);
        picker->setParent(&backend);
        backend.setOutputDir(musicDir.path());

        backend.loadUrl("https://music.youtube.com/playlist?list=PL123");
        QVERIFY(backend.loading());
        QCOMPARE(downloader->lastFetchUrl, QString("https://music.youtube.com/playlist?list=PL123"));

        const QByteArray json(
            "{\"_type\":\"playlist\",\"id\":\"PL123\",\"title\":\"YT Mix\","
            "\"entries\":["
            "{\"id\":\"abc\",\"title\":\"Sting - Fields Of Gold\",\"channel\":\"Sting\",\"duration\":218,\"url\":\"https://music.youtube.com/watch?v=abc\"}"
            "]}");
        downloader->finishFetch(true, json);
        QVERIFY(!backend.loading());
        QCOMPARE(backend.playlistTitle(), QString("YT Mix"));
        QCOMPARE(backend.trackCount(), 1);
        // Title already starts with "Sting - ", so filename should not duplicate the artist.
        QVERIFY(backend.trackOutputBasePath(0).endsWith("/01 - Sting - Fields Of Gold"));

        backend.startDownload();
        QVERIFY(backend.downloading());
        QCOMPARE(downloader->startedQueries.size(), 1);
        QCOMPARE(downloader->startedQueries.first(), QString("https://music.youtube.com/watch?v=abc"));
        downloader->finishCurrent(true);
        QVERIFY(!backend.downloading());
        QCOMPARE(backend.completedCount(), 1);
    }

    void backendDownloadLifecycle() {
        QTemporaryDir musicDir;
        auto *downloader = new FakeDownloader;
        auto *picker = new FakeFolderPicker;
        Backend backend(nullptr, downloader, picker);
        downloader->setParent(&backend);
        picker->setParent(&backend);

        picker->nextPick = musicDir.path();
        backend.chooseOutputDir();
        QCOMPARE(backend.outputDir(), musicDir.path());

        QVERIFY(backend.loadEmbedHtml(samplePlaylistHtml()));
        QCOMPARE(backend.playlistTitle(), QString("Road Trip Mix"));
        QCOMPARE(backend.trackCount(), 3);
        QCOMPARE(backend.selectedCount(), 3);
        QCOMPARE(backend.targetFolder(), QDir(musicDir.path()).filePath("Road Trip Mix"));

        // Pre-create track 1 so it is skipped without calling yt-dlp.
        QVERIFY(QDir().mkpath(backend.targetFolder()));
        QVERIFY(write(backend.trackOutputBasePath(0) + ".opus", "already-downloaded"));

        backend.setFormat("opus");
        backend.startDownload();
        QVERIFY(backend.downloading());
        QCOMPARE(backend.tracks()->at(0).status, QString("skipped"));
        QCOMPARE(backend.activeIndex(), 1);
        QCOMPARE(downloader->startedQueries.size(), 1);

        downloader->emitProgress(0.5, "downloading");
        QCOMPARE(backend.tracks()->at(1).progress, 0.5);
        QVERIFY(backend.overallProgress() > 0.45 && backend.overallProgress() < 0.55);

        // Track 2 fails; track 3 starts automatically.
        downloader->finishCurrent(false, "network timeout");
        QCOMPARE(backend.tracks()->at(1).status, QString("failed"));
        QCOMPARE(backend.failedCount(), 1);
        QCOMPARE(backend.activeIndex(), 2);

        // Track 3 succeeds; queue finishes.
        downloader->finishCurrent(true);
        QVERIFY(!backend.downloading());
        QCOMPARE(backend.completedCount(), 2);
        QCOMPARE(backend.failedCount(), 1);

        // Retry only the failed track.
        backend.retryFailed();
        QVERIFY(backend.downloading());
        QCOMPARE(backend.activeIndex(), 1);
        downloader->finishCurrent(true);
        QVERIFY(!backend.downloading());
        QCOMPARE(backend.completedCount(), 3);
        QCOMPARE(backend.failedCount(), 0);

        // Missing tool stops a download with an explicit error.
        downloader->toolMissing = QStringLiteral("yt-dlp");
        backend.startDownload();
        QVERIFY(!backend.downloading());
        QCOMPARE(backend.errorKey(), QString("missing_tool"));
        QCOMPARE(backend.errorDetail(), QString("yt-dlp"));
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        // The fake Hyprland lives outside the theme directory, whose changes
        // the Theme also follows.
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        // Once on start, and once more when the event socket connects.
        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        // Events arrive in pieces; only a whole configreloaded line counts.
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        // Before the first pick there is no ~/.config/omarchy to watch.
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        // An untranslated counted string falls back to English, with English rules.
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        // en.json is what translators work from: every text the sources
        // translate is in it, as itself or, when counted, as its English
        // plural forms, and nothing else is.
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        // A catalog may lack a string (it shows in English meanwhile), but what
        // it has translates something in en.json, with the same placeholders,
        // and a counted string has every form its language uses.
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            // Some languages reach a form only at a million ("many" in French).
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    // A form other than "other" may say its number in words.
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void windowLoadsAndAnswersTheKeyboard() {
        // A temp language, theme, and music folder so the test never depends on the desktop's.
        QTemporaryDir dir, musicDir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        auto *downloader = new FakeDownloader;
        auto *picker = new FakeFolderPicker;
        Backend backend(nullptr, downloader, picker);
        downloader->setParent(&backend);
        picker->setParent(&backend);
        backend.setOutputDir(musicDir.path());

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        // Load a playlist and check header, summary, and accent button contrast.
        QVERIFY(backend.loadEmbedHtml(samplePlaylistHtml(QString())));
        auto *title = item(window->contentItem(), "playlistTitle");
        QVERIFY(title);
        QCOMPARE(title->property("text").toString(), QString("Road Trip Mix"));
        auto *summary = item(window->contentItem(), "trackSummary");
        QVERIFY(summary);
        QCOMPARE(summary->property("text").toString(), QString("3 tracks"));

        auto *downloadButton = item(window->contentItem(), "downloadButton");
        QVERIFY(downloadButton);
        QCOMPARE(downloadButton->property("contentItem").value<QQuickItem *>()->property("color").value<QColor>(),
                 theme.accentForeground());

        // Single-key shortcuts select none/all, toggle tracks, and start/cancel download.
        QTest::keyClick(window, Qt::Key_A);
        QCOMPARE(backend.selectedCount(), 0);
        QTest::keyClick(window, Qt::Key_A);
        QCOMPARE(backend.selectedCount(), 3);
        QTest::keyClick(window, Qt::Key_X);
        QCOMPARE(backend.selectedCount(), 2);

        QTest::keyClick(window, Qt::Key_Space);
        QVERIFY(backend.downloading());
        QTest::keyClick(window, Qt::Key_Space);
        QVERIFY(!backend.downloading());

        // Help popup opens on ? and closes on Escape.
        auto *help = window->findChild<QObject *>("help");
        QVERIFY(help);
        QTest::keyClick(window, '?');
        QTRY_VERIFY(help->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        // While typing in the URL field, bare shortcuts like '?' stay disabled.
        auto *urlField = item(window->contentItem(), "urlField");
        QVERIFY(urlField);
        urlField->forceActiveFocus();
        QTRY_VERIFY(urlField->hasActiveFocus());
        QTest::keyClick(window, '?');
        QTest::qWait(50);
        QVERIFY(!help->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!urlField->hasActiveFocus());

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(MixtapeTests)
#include "mixtape_tests.moc"
