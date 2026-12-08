#include "SpotifyPanel.h"

#include <QDesktopServices>
#include <QFont>
#include <QFrame>
#include <QGridLayout>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QTextBlock>
#include <QVBoxLayout>
#include <utility>

namespace {
QString formatTime(qint64 ms) {
    const auto seconds = ms / 1000;
    return QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0'));
}

QLabel *plainLabel(QWidget *parent) {
    auto *label = new QLabel(parent);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    return label;
}
}

SpotifyPanel::SpotifyPanel(SpotifyLyrics::Fetch fetchLyrics, QWidget *parent)
    : QDialog(parent), m_lyrics(&m_player, std::move(fetchLyrics)) {
    setWindowTitle(QStringLiteral("Spotify · Rhine Music Database"));
    setModal(false);
    auto *panel = new QVBoxLayout(this);
    panel->setContentsMargins(24, 22, 24, 22);
    panel->setSpacing(12);

    auto *connection = new QGridLayout;
    m_port = new QSpinBox(this);
    m_port->setObjectName("soloistPort");
    m_port->setRange(1, 65535);
    m_port->setValue(9090);
    auto *portLabel = new QLabel(QStringLiteral("本机 &Soloist 端口"), this);
    portLabel->setBuddy(m_port);
    m_connect = new QPushButton(this);
    m_connect->setObjectName("soloistConnect");
    auto *setup = new QPushButton(QStringLiteral("首次配置"), this);
    connection->addWidget(portLabel, 0, 0);
    connection->addWidget(m_port, 0, 1);
    connection->addWidget(m_connect, 0, 2);
    connection->addWidget(setup, 0, 3);
    connection->setColumnStretch(0, 1);
    panel->addLayout(connection);

    m_connectionStatus = plainLabel(this);
    m_connectionStatus->setObjectName("soloistStatus");
    m_error = plainLabel(this);
    m_error->setObjectName("soloistError");
    m_error->setAccessibleName(QStringLiteral("Spotify 操作结果"));
    m_error->hide();
    panel->addWidget(m_connectionStatus);
    panel->addWidget(m_error);

    auto *line = new QFrame(this);
    line->setFrameShape(QFrame::HLine);
    line->setFrameShadow(QFrame::Plain);
    panel->addWidget(line);

    m_track = plainLabel(this);
    m_track->setObjectName("soloistTitle");
    auto trackFont = font();
    if (trackFont.pointSizeF() > 0) {
        trackFont.setPointSizeF(trackFont.pointSizeF() * 1.35);
    }
    trackFont.setWeight(QFont::DemiBold);
    m_track->setFont(trackFont);
    m_creators = plainLabel(this);
    panel->addWidget(m_track);
    panel->addWidget(m_creators);

    m_seek = new QSlider(Qt::Horizontal, this);
    m_seek->setObjectName("soloistSeek");
    m_seek->setAccessibleName(QStringLiteral("Spotify 播放进度（毫秒）"));
    m_seek->setSingleStep(5000);
    m_seek->setPageStep(15000);
    m_time = new QLabel(this);
    m_time->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    auto *seekRow = new QHBoxLayout;
    seekRow->addWidget(m_seek, 1);
    seekRow->addWidget(m_time);
    panel->addLayout(seekRow);

    m_previous = new QPushButton(QStringLiteral("上一首"), this);
    m_playPause = new QPushButton(this);
    m_playPause->setObjectName("soloistPlayPause");
    m_next = new QPushButton(QStringLiteral("下一首"), this);
    m_activate = new QPushButton(QStringLiteral("在本机播放"), this);
    m_openSpotify = new QPushButton(QStringLiteral("在 Spotify 查看"), this);
    auto *transport = new QGridLayout;
    transport->addWidget(m_previous, 0, 0);
    transport->addWidget(m_playPause, 0, 1);
    transport->addWidget(m_next, 0, 2);
    transport->addWidget(m_activate, 1, 0, 1, 2);
    transport->addWidget(m_openSpotify, 1, 2);
    panel->addLayout(transport);

    m_volume = new QSlider(Qt::Horizontal, this);
    m_volume->setAccessibleName(QStringLiteral("Spotify 音量（百分比）"));
    m_volume->setRange(0, 100);
    auto *volumeLabel = new QLabel(QStringLiteral("音量(&V)"), this);
    volumeLabel->setBuddy(m_volume);
    auto *volumeRow = new QHBoxLayout;
    volumeRow->addWidget(volumeLabel);
    volumeRow->addWidget(m_volume, 1);
    panel->addLayout(volumeRow);

    m_uri = new QLineEdit(this);
    m_uri->setObjectName("soloistLink");
    m_uri->setMaxLength(2048);
    m_uri->setClearButtonEnabled(true);
    m_uri->setPlaceholderText(QStringLiteral("粘贴 Spotify 链接"));
    m_uri->setAccessibleName(QStringLiteral("Spotify 歌曲、专辑、歌单或单集链接"));
    m_playUri = new QPushButton(QStringLiteral("播放链接"), this);
    auto *playLinkRow = new QHBoxLayout;
    playLinkRow->addWidget(m_uri, 1);
    playLinkRow->addWidget(m_playUri);
    panel->addLayout(playLinkRow);

    auto *lyricsHeader = new QHBoxLayout;
    m_lyricStatus = plainLabel(this);
    m_lyricStatus->setObjectName("spotifyLyricStatus");
    m_lyricRetry = new QPushButton(QStringLiteral("重试歌词"), this);
    lyricsHeader->addWidget(m_lyricStatus, 1);
    lyricsHeader->addWidget(m_lyricRetry);
    panel->addLayout(lyricsHeader);
    m_lyricText = new QPlainTextEdit(this);
    m_lyricText->setObjectName("spotifyLyricText");
    m_lyricText->setAccessibleName(QStringLiteral("Spotify 歌词"));
    m_lyricText->setReadOnly(true);
    m_lyricText->setMinimumHeight(fontMetrics().lineSpacing() * 7);
    panel->addWidget(m_lyricText, 1);
    connect(m_lyricRetry, &QPushButton::clicked, &m_lyrics, &SpotifyLyrics::retry);
    connect(&m_lyrics, &SpotifyLyrics::documentChanged, this, &SpotifyPanel::updateLyrics);
    connect(&m_lyrics, &SpotifyLyrics::lineChanged, this, &SpotifyPanel::highlightLyric);

    for (auto *button : findChildren<QPushButton *>()) {
        button->setAutoDefault(false);
    }
    connect(setup, &QPushButton::clicked, this, [] {
        QDesktopServices::openUrl(
            QUrl(QStringLiteral("https://developer.spotify.com/documentation/soloist")));
    });
    connect(m_connect, &QPushButton::clicked, this, [this] {
        m_error->hide();
        if (m_player.connection() == SpotifySoloist::Connection::Disconnected) {
            m_player.connectToLocal(quint16(m_port->value()));
        } else {
            m_player.disconnectFromLocal();
        }
    });
    connect(m_activate, &QPushButton::clicked, this, [this] { m_player.command("activate"); });
    connect(m_openSpotify, &QPushButton::clicked, this, [this] {
        if (!m_player.itemLink().isEmpty()) {
            QDesktopServices::openUrl(m_player.itemLink());
        }
    });
    connect(m_playPause, &QPushButton::clicked, this, [this] {
        m_player.command(m_player.status() == "playing" || m_player.status() == "buffering" ? "pause"
                                                                                            : "play");
    });
    connect(m_previous, &QPushButton::clicked, this, [this] { m_player.command("skip_prev"); });
    connect(m_next, &QPushButton::clicked, this, [this] { m_player.command("skip_next"); });
    connect(m_uri, &QLineEdit::textChanged, this, [this] {
        m_error->hide();
        updateReadyToPlay();
    });
    const auto playUri = [this] {
        if (!m_player.active()) {
            return;
        }
        const auto uri = SpotifySoloist::playableUri(m_uri->text());
        if (uri.isEmpty()) {
            showError(QStringLiteral("请粘贴 Spotify 歌曲、专辑、歌单或单集的分享链接。"));
            m_uri->setFocus();
        } else {
            m_player.command("play", {{"uri", uri}});
        }
    };
    connect(m_uri, &QLineEdit::returnPressed, this, playUri);
    connect(m_playUri, &QPushButton::clicked, this, playUri);

    // valueChanged covers both mouse and keyboard; only send once after a drag.
    m_seek->setTracking(false);
    m_volume->setTracking(false);
    connect(m_seek, &QSlider::sliderMoved, this, &SpotifyPanel::updateProgress);
    connect(m_seek, &QSlider::valueChanged, this, [this](int value) {
        if (m_player.can("seek")) {
            m_player.command("seek", {{"position_ms", value}});
        }
    });
    connect(m_volume, &QSlider::valueChanged, this, [this](int value) {
        if (m_player.active() && m_player.volume() >= 0) {
            m_player.command("set_volume", {{"volume", value}});
        }
    });
    connect(&m_player, &SpotifySoloist::changed, this, &SpotifyPanel::updateControls);
    connect(&m_player, &SpotifySoloist::positionChanged, this, &SpotifyPanel::updateProgress);
    connect(&m_player, &SpotifySoloist::error, this, &SpotifyPanel::showError);
    connect(&m_player, &SpotifySoloist::commandAccepted, m_error, &QWidget::hide);
    connect(&m_progress, &QTimer::timeout, this, &SpotifyPanel::updateProgress);
    m_progress.setInterval(250);
    updateLyrics();
    updateControls();
    resize(480, sizeHint().height());
}

void SpotifyPanel::showError(const QString &message) {
    m_error->setText(message);
    m_error->show();
}

void SpotifyPanel::updateControls() {
    using Connection = SpotifySoloist::Connection;
    const auto connection = m_player.connection();
    const bool disconnected = connection == Connection::Disconnected;
    const auto device =
        m_player.device().isEmpty() ? QStringLiteral("Rhine Music Database") : m_player.device();
    m_port->setEnabled(disconnected);
    m_connect->setText(disconnected ? QStringLiteral("连接") : QStringLiteral("断开"));
    if (disconnected) {
        m_connectionStatus->setText(
            QStringLiteral("启动 Spotify Soloist，启用 127.0.0.1 上的 WebSocket 后连接。"));
    } else {
        if (connection == Connection::Connecting) {
            m_connectionStatus->setText(QStringLiteral("正在连接本机 Soloist…"));
        } else if (!m_player.loggedIn()) {
            m_connectionStatus->setText(
                QStringLiteral("在 Spotify 的设备列表中选择「%1」完成配对。").arg(device));
        } else if (m_player.active()) {
            m_connectionStatus->setText(QStringLiteral("Spotify Connect 已连接 · %1").arg(device));
        } else {
            m_connectionStatus->setText(
                QStringLiteral("已配对 · %1。点击「在本机播放」切换输出。").arg(device));
        }
    }

    m_track->setText(m_player.title().isEmpty() ? QStringLiteral("暂无播放曲目") : m_player.title());
    m_creators->setText(m_player.creators());
    m_creators->setVisible(!m_player.creators().isEmpty());
    const bool playing = m_player.status() == "playing" || m_player.status() == "buffering";
    m_playPause->setText(playing ? QStringLiteral("暂停") : QStringLiteral("播放"));
    m_playPause->setEnabled(m_player.can(playing ? "pause" : "play"));
    m_previous->setEnabled(m_player.can("skip_prev"));
    m_next->setEnabled(m_player.can("skip_next"));
    m_activate->setEnabled(m_player.loggedIn() && !m_player.active());
    m_openSpotify->setEnabled(!m_player.itemLink().isEmpty());

    const QSignalBlocker seekBlocker(m_seek);
    m_seek->setEnabled(m_player.can("seek") && m_player.durationMs() > 0);
    m_seek->setRange(0, m_player.durationMs());
    const QSignalBlocker volumeBlocker(m_volume);
    m_volume->setEnabled(m_player.active() && m_player.volume() >= 0);
    if (!m_volume->isSliderDown()) {
        m_volume->setValue(qBound(0, m_player.volume(), 100));
    }
    m_uri->setEnabled(m_player.active());
    updateReadyToPlay();
    updateProgress();
    if (playing && m_player.active()) {
        if (!m_progress.isActive()) {
            m_progress.start();
        }
    } else {
        m_progress.stop();
    }
}

void SpotifyPanel::updateReadyToPlay() {
    m_playUri->setEnabled(m_player.active() && !m_uri->text().trimmed().isEmpty());
}

void SpotifyPanel::updateProgress() {
    m_lyrics.sync();
    const QSignalBlocker blocker(m_seek);
    if (!m_seek->isSliderDown()) {
        m_seek->setValue(int(m_player.positionMs()));
    }
    const auto time = m_player.durationMs() > 0
                          ? QStringLiteral("%1 / %2").arg(formatTime(m_seek->sliderPosition()),
                                                          formatTime(m_player.durationMs()))
                          : QStringLiteral("— / —");
    if (m_time->text() != time) {
        m_time->setText(time);
    }
}

void SpotifyPanel::updateLyrics() {
    using Status = SpotifyLyrics::Status;
    const auto status = m_lyrics.status();
    m_lyricRetry->setVisible(status == Status::Error || status == Status::RateLimited);
    m_lyricText->setVisible(status == Status::Timed || status == Status::Plain);
    QString text;
    switch (status) {
    case Status::Idle:
        m_lyricStatus->setText(QStringLiteral("播放 Spotify 歌曲后显示歌词。"));
        break;
    case Status::Loading:
        m_lyricStatus->setText(QStringLiteral("正在查找歌词…"));
        break;
    case Status::Timed: {
        m_lyricStatus->setText(QStringLiteral("同步歌词 · LRCLIB"));
        QStringList lines;
        for (const auto &line : m_lyrics.document()["lines"].toArray()) {
            auto row = line.toObject()["text"].toString();
            row.replace(QLatin1Char('\n'), QLatin1Char(' '));
            row.replace(QChar::ParagraphSeparator, QLatin1Char(' '));
            lines.append(row);
        }
        text = lines.join(QLatin1Char('\n'));
        break;
    }
    case Status::Plain:
        m_lyricStatus->setText(QStringLiteral("纯文本歌词 · LRCLIB"));
        text = m_lyrics.document()["plainText"].toString();
        break;
    case Status::Missing:
        m_lyricStatus->setText(QStringLiteral("没有找到与当前版本匹配的歌词。"));
        break;
    case Status::Instrumental:
        m_lyricStatus->setText(QStringLiteral("这首曲目是纯音乐。"));
        break;
    case Status::Error:
        m_lyricStatus->setText(QStringLiteral("暂时无法从 LRCLIB 读取歌词。"));
        break;
    case Status::RateLimited:
        m_lyricStatus->setText(QStringLiteral("歌词请求过于频繁。请稍后重试。"));
        break;
    }
    m_lyricText->setPlainText(text);
    highlightLyric();
}

void SpotifyPanel::highlightLyric() {
    const auto block = m_lyricText->document()->findBlockByNumber(m_lyrics.index());
    if (!block.isValid()) {
        m_lyricText->setExtraSelections({});
        return;
    }
    QTextEdit::ExtraSelection line;
    line.cursor = QTextCursor(block);
    line.format.setProperty(QTextFormat::FullWidthSelection, true);
    line.format.setBackground(m_lyricText->palette().highlight());
    line.format.setForeground(m_lyricText->palette().highlightedText());
    m_lyricText->setExtraSelections({line});
    m_lyricText->setTextCursor(line.cursor);
    m_lyricText->centerCursor();
}
