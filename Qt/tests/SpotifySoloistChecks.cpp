#include "SpotifyPanel.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QHostAddress>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QWebSocketServer>
#include <functional>
#include <memory>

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

    SpotifyPanel panel;
    panel.show();
    auto *port = panel.findChild<QSpinBox *>("soloistPort");
    auto *connection = panel.findChild<QPushButton *>("soloistConnect");
    auto *title = panel.findChild<QLabel *>("soloistTitle");
    auto *status = panel.findChild<QLabel *>("soloistStatus");
    auto *error = panel.findChild<QLabel *>("soloistError");
    auto *playPause = panel.findChild<QPushButton *>("soloistPlayPause");
    auto *seek = panel.findChild<QSlider *>("soloistSeek");
    auto *link = panel.findChild<QLineEdit *>("soloistLink");
    if (!port || !connection || !title || !status || !error || !playPause || !seek || !link) {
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
        "identity":{"name":"A test track"},"playback":{"duration_ms":210000}}},
      "position":{"position_ms":1000,"speed":1.0},"available_actions":{"pause":{},"seek":{}}
    })");
    if (!waitFor(
            [&] { return title->text() == "A test track" && playPause->isEnabled() && seek->isEnabled(); }) ||
        seek->value() < 1000 || seek->maximum() != 210000) {
        qCritical("Spotify snapshot was not reflected in the native panel");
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

    peer->sendTextMessage(R"({"type":"auth_state","logged_in":false,"is_active":true})");
    if (!waitFor([&] {
            return !playPause->isEnabled() && !link->isEnabled() && title->text() != "A test track";
        })) {
        qCritical("Spotify playback data or commands were retained after logout");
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
