#pragma once
#include <QMenu>
#include <QObject>
#include <QSystemTrayIcon>
#include <memory>

class QAction;
class Engine;
class QWindow;
class SpotifyPanel;
#if defined(Q_OS_MACOS) || defined(Q_OS_WIN)
class DesktopLyricsController;
class DesktopLyricsSettings;
#endif
#ifdef Q_OS_MACOS
class MacMenuBarController;
#endif

/** 管理桌面驻留入口 */
class DesktopTray : public QObject {
  public:
    explicit DesktopTray(QWindow *window, Engine *engine, QObject *parent = nullptr);
    ~DesktopTray() override;
#if defined(Q_OS_MACOS) || defined(Q_OS_WIN)
    void attachDesktopLyrics(DesktopLyricsSettings *settings, DesktopLyricsController *controller);
#endif

  protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

  private:
    bool residentAvailable() const;
    void restoreWindow();
    void quitApplication();
    void openSpotifyPanel();
    QWindow *m_window;
    Engine *m_engine;
    QMenu m_menu;
#if defined(Q_OS_WIN) || defined(Q_OS_LINUX)
    QSystemTrayIcon m_icon;
#endif
#ifdef Q_OS_MACOS
    MacMenuBarController *m_menuBar = nullptr;
#endif
    QAction *m_quit = nullptr;
    std::unique_ptr<SpotifyPanel> m_spotify;
#if defined(Q_OS_MACOS) || defined(Q_OS_WIN)
    DesktopLyricsController *m_desktopLyricsController = nullptr;
    QAction *m_desktopLyrics = nullptr;
    QAction *m_desktopLyricsLocked = nullptr;
#endif
    bool m_quitting = false;
};
