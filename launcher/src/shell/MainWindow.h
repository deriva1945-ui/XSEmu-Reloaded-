#pragma once

#include "Page.h"
#include "core/Game.h"

#include <QWidget>

class FirstLaunchPage;
class FloatingBar;
class GameDetailsPage;
class GameSettingsPage;
class InGameView;
class PauseMenu;
class TvMode;
class LibraryPage;
class QStackedWidget;
class Services;
class SettingsPage;
class Sidebar;
class TitleBar;
class WarmupPage;
class RunnersPage;
class ModsPage;
class SavesPage;

// The frameless main window. Three modes share it: setup (first launch, no sidebar), the shell
// (title bar, sidebar and the page router) and in-game (the game bar and the host the game window
// docks into, without the launcher chrome). In-game stays up after a crash, a GPU device removal or a
// failed boot to show the exit screen; a deliberate stop or the title ending returns to the library.
class MainWindow : public QWidget {
    Q_OBJECT
public:
    explicit MainWindow(Services& services, QWidget* parent = nullptr);

    void showPage(Page page);
    void showGameDetails(const Game& game);
    void showGameSettings(const Game& game);
    void play(const Game& game);
    void enterInGame();
    void leaveInGame(); // pauses a running game: it waits under Now playing
    void toggleFullScreen();
    void addGameFolder();
    // XSEmu Reloaded: TV mode, the library's covers over the whole screen for a gamepad
    void openTvMode();
    void closeTvMode();
    TvMode* tvMode() const { return m_tv; }
    PauseMenu* pauseMenu() const { return m_pauseMenu; }
    bool isInGame() const { return m_inGameMode; }

    LibraryPage* libraryPage() const { return m_library; }
    SettingsPage* settingsPage() const { return m_settings; }
    ModsPage* modsPage() const { return m_mods; }
    GameDetailsPage* gameDetailsPage() const { return m_details; }
    GameSettingsPage* gameSettingsPage() const { return m_gameSettings; }
    FloatingBar* floatingBar() const { return m_floating; }
    FirstLaunchPage* firstLaunchPage() const { return m_firstLaunch; }
    InGameView* inGameView() const { return m_inGame; }

protected:
    void paintEvent(QPaintEvent*) override;
#ifdef Q_OS_WIN
    bool nativeEvent(const QByteArray& eventType, void* message, qintptr* result) override;
    void showEvent(QShowEvent*) override;
    void changeEvent(QEvent*) override;
#else
    bool eventFilter(QObject* o, QEvent* e) override;
#endif

private:
#ifdef Q_OS_WIN
    void applyFrame();        // the Windows frame: snapping and the snap layouts (WinFrame)
    void scheduleKeepOnScreen();
    void keepOnScreen();      // brings the window back if its title bar can no longer be reached
    bool ncMessage(void* msg, qintptr* result);
    bool m_ncMaxPressed = false;
    class QTimer* m_keepTimer = nullptr;
#endif
    // play() once its checks, the runner's setup steps and the save sync are through: starts the run
    void start(const Game& game);
    void syncMode();

    Services& m_s;
    TitleBar* m_titleBar;
    QStackedWidget* m_modes;
    QWidget* m_shell;
    Sidebar* m_sidebar;
    QStackedWidget* m_pages;
    LibraryPage* m_library;
    WarmupPage* m_warmup;
    RunnersPage* m_runners;
    SavesPage* m_saves;
    ModsPage* m_mods;
    FloatingBar* m_floating;
    SettingsPage* m_settings;
    GameDetailsPage* m_details;
    GameSettingsPage* m_gameSettings;
    FirstLaunchPage* m_firstLaunch;
    InGameView* m_inGame;
    TvMode* m_tv;
    PauseMenu* m_pauseMenu = nullptr;
    bool m_inGameMode = false;
    bool m_tvMode = false;
    bool m_backToTv = false; // a game played from TV mode returns to it
    bool m_tvWasMaximized = false;
    bool m_wasMaximized = false;
};
