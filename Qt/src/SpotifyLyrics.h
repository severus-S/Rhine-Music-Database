#pragma once
#include <QCache>
#include <QJsonObject>
#include <QObject>
#include <QTimer>
#include <QUrl>
#include <functional>

class SpotifySoloist;

class SpotifyLyrics : public QObject {
    Q_OBJECT
  public:
    enum class Status { Idle, Loading, Timed, Plain, Missing, Instrumental, Error, RateLimited };
    using Reply = std::function<void(QJsonObject)>;
    using Fetch = std::function<void(QJsonObject, Reply)>;

    SpotifyLyrics(SpotifySoloist *player, Fetch fetch);
    void sync();
    void retry();
    bool engaged() const {
        return m_engaged;
    }
    Status status() const {
        return m_status;
    }
    const QJsonObject &document() const {
        return m_document;
    }
    int index() const {
        return m_index;
    }

  signals:
    void documentChanged();
    void lineChanged();

  private:
    void refreshTrack();
    void fetchTrack();
    void setDocument(const QJsonObject &document);

    SpotifySoloist *m_player;
    Fetch m_fetch;
    QTimer m_debounce;
    QCache<QString, QJsonObject> m_cache{32};
    QUrl m_track;
    QJsonObject m_document;
    Status m_status = Status::Idle;
    quint64 m_generation = 0;
    int m_index = -1;
    bool m_engaged = false;
    bool m_requestPending = false;
};
