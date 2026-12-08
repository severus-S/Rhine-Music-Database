#include "SpotifyPanel.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QWebSocketServer>
#include <functional>
#include <memory>
#include <utility>

namespace {
bool waitFor(const std::function<bool()> &ready) {
    QElapsedTimer deadline;
    deadline.start();
    while (!ready() && deadline.elapsed() < 3000) {
        QEventLoop eventLoop;
        QTimer::singleShot(10, &eventLoop, &QEventLoop::quit);
        eventLoop.exec();
    }
    return ready();
}
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    const auto uri = QStringLiteral("spotify:track:6rqhFgbbKwnb9MLmUQDhG6");
    if (SpotifySoloist::playableUri(
            " https://open.spotify.com/intl-zh/track/6rqhFgbbKwnb9MLmUQDhG6?si=share ") != uri ||
        SpotifySoloist::playableUri(uri) != uri ||
        !SpotifySoloist::playableUri("https://open.spotify.com.example.org/track/6rqhFgbbKwnb9MLmUQDhG6")
             .isEmpty() ||
        !SpotifySoloist::playableUri("spotify:artist:6rqhFgbbKwnb9MLmUQDhG6").isEmpty()) {
        qCritical("Spotify link validation failed");
        return 1;
    }

    QWebSocketServer server(QStringLiteral("Soloist test"), QWebSocketServer::NonSecureMode);
    if (!server.listen(QHostAddress::LocalHost)) {
        qCritical("Cannot start the local Soloist fixture");
        return 1;
    }

    QList<QJsonObject> lyricRequests;
    SpotifyLyrics::Reply replyLyrics;
    SpotifyPanel panel([&](QJsonObject track, SpotifyLyrics::Reply callback) {
        lyricRequests.append(track);
        replyLyrics = std::move(callback);
    });
    panel.show();
    auto *port = panel.findChild<QSpinBox *>("soloistPort");
    auto *connection = panel.findChild<QPushButton *>("soloistConnect");
    auto *title = panel.findChild<QLabel *>("soloistTitle");
    auto *status = panel.findChild<QLabel *>("soloistStatus");
    auto *error = panel.findChild<QLabel *>("soloistError");
    auto *playPause = panel.findChild<QPushButton *>("soloistPlayPause");
    auto *seek = panel.findChild<QSlider *>("soloistSeek");
    auto *link = panel.findChild<QLineEdit *>("soloistLink");
    auto *lyricText = panel.findChild<QPlainTextEdit *>("spotifyLyricText");
    if (!port || !connection || !title || !status || !error || !playPause || !seek || !link || !lyricText) {
        qCritical("Missing Spotify panel controls");
        return 1;
    }
    port->setValue(server.serverPort());
    connection->click();
    if (!waitFor([&] { return server.hasPendingConnections(); })) {
        qCritical("Spotify panel did not connect over loopback");
        return 1;
    }

    std::unique_ptr<QWebSocket> peer(server.nextPendingConnection());
    QList<QJsonObject> commands;
    QObject::connect(peer.get(), &QWebSocket::textMessageReceived, &panel, [&](const QString &message) {
        commands.append(QJsonDocument::fromJson(message.toUtf8()).object());
    });
    auto sent = [&](const QJsonObject &command) {
        for (const auto &message : commands) {
            auto expected = command;
            expected.insert("type", "command");
            if (message == expected) {
                return true;
            }
        }
        return false;
    };

    peer->sendTextMessage(
        R"({"type":"auth_state","logged_in":false,"is_active":false,"device_name":"Test Soloist"})");
    if (!waitFor([&] { return status->text().contains("Test Soloist"); }) || playPause->isEnabled()) {
        qCritical("Unauthenticated Soloist appears ready to play");
        return 1;
    }
    peer->sendTextMessage(
        R"({"type":"auth_state","logged_in":true,"is_active":true,"device_name":"Test Soloist"})");
    if (!waitFor([&] { return sent({{"command", "get_state"}}); })) {
        qCritical("Spotify panel did not request a playback snapshot after authentication");
        return 1;
    }
    peer->sendTextMessage(R"({
      "type":"playback_state","status":"playing","is_active":true,"volume":65,
      "item":{"uri":"spotify:track:6rqhFgbbKwnb9MLmUQDhG6","decorations":{
        "identity":{"name":"A test track"},"playback":{"duration_ms":210000},
        "parent":{"entity":{"decorations":{"identity":{"name":"Test album"}}}},
        "creators":[{"entity":{"decorations":{"identity":{"name":"Test artist"}}}}]}},
      "position":{"position_ms":1000,"speed":1.0},"available_actions":{"pause":{},"seek":{}}
    })");
    if (!waitFor(
            [&] { return title->text() == "A test track" && playPause->isEnabled() && seek->isEnabled(); }) ||
        seek->value() < 1000 || seek->maximum() != 210000) {
        qCritical("Spotify snapshot was not reflected in the native panel");
        return 1;
    }
    if (!waitFor([&] { return bool(replyLyrics); }) ||
        lyricRequests.takeFirst() != QJsonObject{{"title", "A test track"},
                                                 {"album", "Test album"},
                                                 {"artists", QJsonArray{"Test artist"}},
                                                 {"durationMs", 210000}}) {
        qCritical("Spotify provided incorrect metadata to the lyrics service");
        return 1;
    }
    replyLyrics(
        QJsonDocument::fromJson(R"({"code":200,"value":{"source":"lrclib","timing":"line","offsetMs":0,
      "lines":[{"startMs":200,"text":"first lyric"},{"startMs":16000,"text":"second lyric"}]}})")
            .object());
    if (!lyricText->isVisible() || lyricText->toPlainText() != "first lyric\nsecond lyric" ||
        panel.lyrics().index() != 0 || lyricText->extraSelections().size() != 1) {
        qCritical("Synchronized lyrics were not displayed in the Spotify panel");
        return 1;
    }
    playPause->click();
    seek->setValue(25000);
    link->setText("https://open.spotify.com/track/6rqhFgbbKwnb9MLmUQDhG6?si=share");
    emit link->returnPressed();
    if (!waitFor([&] {
            return sent({{"command", "pause"}}) && sent({{"command", "seek"}, {"position_ms", 25000}}) &&
                   sent({{"command", "play"}, {"uri", uri}});
        })) {
        qCritical("Spotify controls did not dispatch the expected Soloist commands");
        return 1;
    }

    panel.hide();
    peer->sendTextMessage(R"({"type":"position_sync","position":{"position_ms":17000,"speed":1.0}})");
    if (!waitFor([&] { return panel.lyrics().index() == 1; }) || !panel.lyrics().engaged()) {
        qCritical("Spotify lyrics stopped synchronizing while the panel was closed");
        return 1;
    }
    panel.show();
    peer->sendTextMessage(R"({"type":"auth_state","logged_in":false,"is_active":true})");
    if (!waitFor([&] {
            return !playPause->isEnabled() && !link->isEnabled() && title->text() != "A test track";
        })) {
        qCritical("Spotify playback data or commands were retained after logout");
        return 1;
    }
    if (lyricText->isVisible() || !lyricText->toPlainText().isEmpty() || panel.lyrics().index() != -1) {
        qCritical("Spotify lyrics were retained after logout");
        return 1;
    }
    peer->close();
    if (!waitFor([&] { return port->isEnabled() && error->isVisible(); })) {
        qCritical("Spotify panel did not recover from a closed connection");
        return 1;
    }
    connection->click();
    if (!waitFor([&] { return server.hasPendingConnections(); })) {
        qCritical("Spotify panel could not reconnect after a disconnect");
        return 1;
    }
    peer.reset(server.nextPendingConnection());
    peer->sendTextMessage(
        R"({"type":"auth_state","logged_in":false,"is_active":false,"device_name":"Reconnected Soloist"})");
    if (!waitFor([&] { return status->text().contains("Reconnected Soloist"); }) || error->isVisible()) {
        qCritical("Spotify panel retained the disconnect state after reconnecting");
        return 1;
    }
    return 0;
}
