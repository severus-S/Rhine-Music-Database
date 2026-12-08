#include "SpotifySoloist.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkProxy>
#include <QRegularExpression>
#include <QStringList>
#include <algorithm>
#include <limits>
#include <utility>

namespace {
QString entityName(const QJsonObject &entity) {
    return entity.value("decorations").toObject().value("identity").toObject().value("name").toString();
}

const QRegularExpression &spotifyUriPattern() {
    static const QRegularExpression pattern(
        QStringLiteral("\\Aspotify:(track|album|playlist|episode):([a-zA-Z0-9]{22})\\z"));
    return pattern;
}
}

SpotifySoloist::SpotifySoloist(QObject *parent) : QObject(parent) {
    m_socket.setProxy(QNetworkProxy::NoProxy);
    m_socket.setMaxAllowedIncomingMessageSize(1024 * 1024);
    m_handshake.setSingleShot(true);
    m_handshake.setInterval(5000);
    m_refresh.setSingleShot(true);
    m_refresh.setInterval(80);
    connect(&m_handshake, &QTimer::timeout, this, &SpotifySoloist::failConnection);
    connect(&m_refresh, &QTimer::timeout, this, [this] {
        if (m_loggedIn) {
            send("get_state");
        }
    });
    connect(&m_socket, &QWebSocket::textMessageReceived, this, &SpotifySoloist::receive);
    connect(&m_socket, &QWebSocket::errorOccurred, this, &SpotifySoloist::failConnection);
    connect(&m_socket, &QWebSocket::disconnected, this, &SpotifySoloist::failConnection);
}

void SpotifySoloist::connectToLocal(quint16 port) {
    disconnectFromLocal();
    QUrl endpoint;
    endpoint.setScheme("ws");
    endpoint.setHost("127.0.0.1");
    endpoint.setPort(port);
    endpoint.setPath("/");
    setConnection(Connection::Connecting);
    m_handshake.start();
    m_socket.open(endpoint);
}

void SpotifySoloist::disconnectFromLocal() {
    m_handshake.stop();
    m_refresh.stop();
    setConnection(Connection::Disconnected);
    m_socket.abort();
}

void SpotifySoloist::setConnection(Connection connection) {
    if (connection == m_connection) {
        return;
    }
    m_connection = connection;
    if (connection == Connection::Disconnected) {
        m_loggedIn = false;
        m_device.clear();
        resetPlayback();
    }
    emit changed();
}

void SpotifySoloist::failConnection() {
    if (m_connection == Connection::Disconnected) {
        return;
    }
    disconnectFromLocal();
    emit error(QStringLiteral("无法连接本机 Soloist。请检查程序是否在运行，以及端口是否一致。"));
}

QString SpotifySoloist::playableUri(const QString &text) {
    const auto input = text.trimmed();
    if (spotifyUriPattern().match(input).hasMatch()) {
        return input;
    }
    const QUrl url(input, QUrl::StrictMode);
    if (!url.isValid() || url.scheme() != "https" || url.host() != "open.spotify.com" ||
        !url.userInfo().isEmpty() || url.port() != -1) {
        return {};
    }
    static const QRegularExpression path(
        QStringLiteral("\\A/(?:intl-[a-zA-Z-]+/)?(track|album|playlist|episode)/([a-zA-Z0-9]{22})/?\\z"));
    const auto match = path.match(url.path(QUrl::FullyEncoded));
    return match.hasMatch() ? QStringLiteral("spotify:%1:%2").arg(match.captured(1), match.captured(2))
                            : QString();
}

QUrl SpotifySoloist::trackLink(const QString &uri) {
    const auto match = spotifyUriPattern().match(uri);
    if (!match.hasMatch()) {
        return {};
    }
    return QUrl(QStringLiteral("https://open.spotify.com/%1/%2").arg(match.captured(1), match.captured(2)));
}

void SpotifySoloist::command(const QString &name, QJsonObject fields) {
    if (m_loggedIn) {
        send(name, std::move(fields));
    }
}

void SpotifySoloist::send(const QString &name, QJsonObject fields) {
    if (m_socket.state() != QAbstractSocket::ConnectedState) {
        return;
    }
    fields.insert("type", "command");
    fields.insert("command", name);
    m_socket.sendTextMessage(QString::fromUtf8(QJsonDocument(fields).toJson(QJsonDocument::Compact)));
}

bool SpotifySoloist::can(const QString &action) const {
    return m_loggedIn && m_active && m_actions.contains(action);
}

qint64 SpotifySoloist::positionMs() const {
    const auto elapsed = m_positionClock.isValid() ? m_positionClock.elapsed() : 0;
    const double end = m_durationMs > 0 ? m_durationMs : std::numeric_limits<int>::max();
    return qint64(std::clamp(m_position + elapsed * m_speed, 0., end));
}

void SpotifySoloist::updatePosition(const QJsonObject &position) {
    m_speed = m_status == "playing" ? std::clamp(position.value("speed").toDouble(), 0., 4.) : 0.;
    const auto timestamp = position.value("timestamp_ms").toInteger();
    const auto delay =
        timestamp > 0 ? std::clamp(QDateTime::currentMSecsSinceEpoch() - timestamp, qint64(0), qint64(5000))
                      : 0;
    m_position = position.value("position_ms").toDouble() + delay * m_speed;
    m_positionClock.start();
}

void SpotifySoloist::resetPlayback() {
    m_active = false;
    m_status.clear();
    m_title.clear();
    m_creators.clear();
    m_artistNames.clear();
    m_album.clear();
    m_itemLink.clear();
    m_actions = {};
    m_durationMs = 0;
    m_volume = -1;
    m_position = 0;
    m_speed = 0;
    m_positionClock.invalidate();
}

void SpotifySoloist::receive(const QString &text) {
    const auto message = QJsonDocument::fromJson(text.toUtf8()).object();
    const auto type = message.value("type").toString();
    if (type == "auth_state" && message.value("logged_in").isBool()) {
        m_handshake.stop();
        m_loggedIn = message.value("logged_in").toBool();
        m_device = message.value("device_name").toString();
        if (!m_loggedIn) {
            m_refresh.stop();
            resetPlayback();
        }
        m_active = m_loggedIn && message.value("is_active").toBool();
        if (m_connection != Connection::Connected) {
            setConnection(Connection::Connected);
        } else {
            emit changed();
        }
        if (m_loggedIn) {
            m_refresh.start();
        }
        return;
    }
    if (!m_loggedIn) {
        return;
    }
    if (type == "playback_state") {
        const auto item = message.value("item").toObject();
        const auto decorations = item.value("decorations").toObject();
        const auto identity = decorations.value("identity").toObject();
        QStringList creators;
        for (const auto &creator : decorations.value("creators").toArray()) {
            const auto name = entityName(creator.toObject().value("entity").toObject());
            if (!name.isEmpty()) {
                creators.append(name);
            }
        }
        m_title = identity.value("name").toString();
        m_creators = creators.join(QStringLiteral(" · "));
        m_artistNames = std::move(creators);
        m_album = entityName(decorations.value("parent").toObject().value("entity").toObject());
        m_itemLink = trackLink(item.value("uri").toString());
        m_status = message.value("status").toString();
        m_active = message.value("is_active").toBool();
        m_durationMs = std::max(0, decorations.value("playback").toObject().value("duration_ms").toInt());
        m_volume = message.value("volume").toInt(-1);
        m_actions = message.value("available_actions").toObject();
        updatePosition(message.value("position").toObject());
    } else if (type == "position_sync") {
        updatePosition(message.value("position").toObject());
        emit positionChanged();
        return;
    } else if (type == "volume_changed") {
        m_volume = message.value("volume").toInt(-1);
    } else if (type == "playback_changed" || type == "track_changed" || type == "device_changed" ||
               type == "command_result") {
        // Soloist publishes action availability in snapshots. Coalesce bursts of updates into one request.
        if (!m_refresh.isActive()) {
            m_refresh.start();
        }
        if (type == "device_changed") {
            m_active = message.value("is_active").toBool();
            m_device = message.value("device_name").toString(m_device);
        } else if (type == "command_result") {
            emit commandAccepted();
        }
    } else if (type == "error") {
        emit error(QStringLiteral("Soloist 未执行此操作。请确认设备已在 Spotify 中连接。"));
        return;
    } else {
        return;
    }
    emit changed();
}
