#pragma once
#include <QElapsedTimer>
#include <QJsonObject>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QWebSocket>

class SpotifySoloist : public QObject {
    Q_OBJECT
  public:
    enum class Connection { Disconnected, Connecting, Connected };

    explicit SpotifySoloist(QObject *parent = nullptr);
    void connectToLocal(quint16 port);
    void disconnectFromLocal();
    void command(const QString &name, QJsonObject fields = {});

    static QString playableUri(const QString &text);
    static QUrl trackLink(const QString &uri);
    qint64 positionMs() const;
    bool can(const QString &action) const;

    Connection connection() const {
        return m_connection;
    }
    bool loggedIn() const {
        return m_loggedIn;
    }
    bool active() const {
        return m_active;
    }
    const QString &device() const {
        return m_device;
    }
    const QString &status() const {
        return m_status;
    }
    const QString &title() const {
        return m_title;
    }
    const QString &creators() const {
        return m_creators;
    }
    const QStringList &artistNames() const {
        return m_artistNames;
    }
    const QString &album() const {
        return m_album;
    }
    const QUrl &itemLink() const {
        return m_itemLink;
    }
    int durationMs() const {
        return m_durationMs;
    }
    int volume() const {
        return m_volume;
    }

  signals:
    void changed();
    void positionChanged();
    void error(QString message);
    void commandAccepted();

  private:
    void send(const QString &name, QJsonObject fields = {});
    void receive(const QString &text);
    void resetPlayback();
    void updatePosition(const QJsonObject &position);
    void setConnection(Connection connection);
    void failConnection();

    QWebSocket m_socket;
    QTimer m_handshake;
    QTimer m_refresh;
    Connection m_connection = Connection::Disconnected;
    bool m_loggedIn = false;
    bool m_active = false;
    QString m_device, m_status, m_title, m_creators;
    QStringList m_artistNames;
    QString m_album;
    QUrl m_itemLink;
    QJsonObject m_actions;
    int m_durationMs = 0;
    int m_volume = -1;
    double m_position = 0;
    double m_speed = 0;
    QElapsedTimer m_positionClock;
};
