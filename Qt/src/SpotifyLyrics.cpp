#include "SpotifyLyrics.h"
#include "LyricTimeline.h"
#include "SpotifySoloist.h"
#include <QJsonArray>
#include <QPointer>
#include <utility>

SpotifyLyrics::SpotifyLyrics(SpotifySoloist *player, Fetch fetch)
    : m_player(player), m_fetch(std::move(fetch)) {
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(300);
    connect(&m_debounce, &QTimer::timeout, this, &SpotifyLyrics::fetchTrack);
    connect(player, &SpotifySoloist::changed, this, &SpotifyLyrics::refreshTrack);
}

void SpotifyLyrics::refreshTrack() {
    const bool active = m_player->active() && !m_player->itemLink().isEmpty();
    const bool engagementChanged = std::exchange(m_engaged, active) != active;
    const QUrl track = active && m_player->itemLink().path().startsWith("/track/") &&
                               !m_player->title().isEmpty() && !m_player->artistNames().isEmpty() &&
                               m_player->durationMs() > 0
                           ? m_player->itemLink()
                           : QUrl();
    if (track == m_track) {
        sync();
        if (engagementChanged) {
            emit lineChanged();
        }
        return;
    }
    ++m_generation;
    m_track = track;
    m_debounce.stop();
    if (m_track.isEmpty() || !m_fetch) {
        m_status = Status::Idle;
    } else if (const auto *cached = m_cache.object(m_track.toString())) {
        setDocument(*cached);
        return;
    } else {
        m_status = Status::Loading;
        m_debounce.start();
    }
    m_document = {};
    m_index = -1;
    emit documentChanged();
    emit lineChanged();
}

void SpotifyLyrics::retry() {
    if (m_track.isEmpty() || (m_status != Status::Error && m_status != Status::RateLimited)) {
        return;
    }
    m_status = Status::Loading;
    emit documentChanged();
    fetchTrack();
}

void SpotifyLyrics::fetchTrack() {
    if (m_status != Status::Loading || m_requestPending) {
        return;
    }
    m_requestPending = true;
    const auto generation = m_generation;
    const auto key = m_track.toString();
    m_fetch({{"title", m_player->title()},
             {"album", m_player->album()},
             {"artists", QJsonArray::fromStringList(m_player->artistNames())},
             {"durationMs", m_player->durationMs()}},
            [self = QPointer<SpotifyLyrics>(this), generation, key](const QJsonObject &result) {
                if (!self) {
                    return;
                }
                self->m_requestPending = false;
                if (self->m_generation != generation) {
                    if (!self->m_debounce.isActive()) {
                        self->fetchTrack();
                    }
                    return;
                }
                const auto code = result["code"].toInt();
                if (code != 200) {
                    self->m_status = code == 429 ? Status::RateLimited : Status::Error;
                    emit self->documentChanged();
                    return;
                }
                const auto document = result["value"].toObject();
                self->m_cache.insert(key, new QJsonObject(document));
                self->setDocument(document);
            });
}

void SpotifyLyrics::setDocument(const QJsonObject &document) {
    m_document = document;
    if (document["timing"].toString() == "line" && !document["lines"].toArray().isEmpty()) {
        m_status = Status::Timed;
    } else if (!document["plainText"].toString().trimmed().isEmpty()) {
        m_status = Status::Plain;
    } else {
        m_status = document["instrumental"].toBool() ? Status::Instrumental : Status::Missing;
    }
    m_index = LyricTimeline::activeLineIndex(m_document, double(m_player->positionMs()));
    emit documentChanged();
    emit lineChanged();
}

void SpotifyLyrics::sync() {
    const auto line = LyricTimeline::activeLineIndex(m_document, double(m_player->positionMs()));
    if (m_index != line) {
        m_index = line;
        emit lineChanged();
    }
}
