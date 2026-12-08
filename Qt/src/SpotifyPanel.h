#pragma once
#include "SpotifySoloist.h"
#include <QDialog>

class QHideEvent;
class QLabel;
class QLineEdit;
class QPushButton;
class QSlider;
class QSpinBox;

class SpotifyPanel : public QDialog {
  public:
    explicit SpotifyPanel(QWidget *parent = nullptr);

  protected:
    void hideEvent(QHideEvent *event) override;

  private:
    void updateControls();
    void updateProgress();
    void updateReadyToPlay();
    void showError(const QString &message);

    SpotifySoloist m_player;
    QTimer m_progress;
    QSpinBox *m_port;
    QPushButton *m_connect, *m_activate, *m_playPause, *m_previous, *m_next, *m_playUri, *m_openSpotify;
    QLabel *m_connectionStatus, *m_error, *m_track, *m_creators, *m_time;
    QLineEdit *m_uri;
    QSlider *m_seek, *m_volume;
};
