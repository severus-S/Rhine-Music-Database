#pragma once
#include "SpotifyLyrics.h"
#include "SpotifySoloist.h"
#include <QDialog>

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSlider;
class QSpinBox;

class SpotifyPanel : public QDialog {
  public:
    explicit SpotifyPanel(SpotifyLyrics::Fetch fetchLyrics = {}, QWidget *parent = nullptr);
    SpotifyLyrics &lyrics() {
        return m_lyrics;
    }

  private:
    void updateControls();
    void updateProgress();
    void updateReadyToPlay();
    void updateLyrics();
    void highlightLyric();
    void showError(const QString &message);

    SpotifySoloist m_player;
    SpotifyLyrics m_lyrics;
    QTimer m_progress;
    QSpinBox *m_port;
    QPushButton *m_connect, *m_activate, *m_playPause, *m_previous, *m_next, *m_playUri, *m_openSpotify;
    QLabel *m_connectionStatus, *m_error, *m_track, *m_creators, *m_time;
    QLineEdit *m_uri;
    QSlider *m_seek, *m_volume;
    QLabel *m_lyricStatus;
    QPushButton *m_lyricRetry;
    QPlainTextEdit *m_lyricText;
};
