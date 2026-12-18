#include "MainWindow.h"
#include "QuietMode.h"
#include "core/Language.h"

#include "FloatingBar.h"
#include "InGameView.h"
#include "LaunchErrors.h"
#include "PauseMenu.h"
#include "TvMode.h"
#include "Sidebar.h"
#include "TitleBar.h"
#include "WinFrame.h"
#include "app/Services.h"
#include "core/NativeWindow.h"
#include "core/DiscordPresence.h"
#include "pages/FirstLaunchPage.h"
#include "pages/GameDetailsPage.h"
#include "pages/GameSettingsPage.h"
#include "pages/ImportSettingsDialog.h"
#include "pages/LibraryPage.h"
#include "pages/SettingsPage.h"
#include "pages/RunnersPage.h"
#include "pages/ModsPage.h"
#include "pages/SavesPage.h"
#include "pages/WarmupPage.h"
#include "theme/Theme.h"
#include "widgets/Icon.h"
#include "widgets/Motion.h"
#include "widgets/SearchBox.h"

#include <QApplication>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QScreen>
#include <QPainter>
#include <QShortcut>
#include <QGuiApplication>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QWindow>

#ifdef Q_OS_WIN
#include <windows.h>
#include <windowsx.h>
#endif

namespace {
constexpr int kResizeBorder = 6;
enum Mode { SetupMode, ShellMode, InGameMode, TvModeIndex };
}

MainWindow::MainWindow(Services& services, QWidget* parent)
    : QWidget(parent, Qt::Window | Qt::FramelessWindowHint)
    , m_s(services)
    , m_titleBar(new TitleBar)
    , m_modes(new QStackedWidget)
    , m_shell(new QWidget)
    , m_sidebar(new Sidebar(services))
    , m_pages(new QStackedWidget)
    , m_library(new LibraryPage(services))
    , m_warmup(new WarmupPage(services))
    , m_runners(new RunnersPage(services))
    , m_saves(new SavesPage(services))
    , m_mods(new ModsPage(services))
    , m_floating(new FloatingBar(services))
    , m_settings(new SettingsPage(services))
    , m_details(new GameDetailsPage(services))
    , m_gameSettings(new GameSettingsPage(services))
    , m_firstLaunch(new FirstLaunchPage(services))
    , m_inGame(new InGameView(services))
    , m_tv(new TvMode(services))
{
    setWindowTitle(XT("XSEmu Reloaded"));
    setWindowIcon(Icon::appIcon());
    setMinimumSize(960, 600);
    // whether the player is in the launcher: what QuietMode holds while they are in the game
    connect(qApp, &QGuiApplication::applicationStateChanged, this,
            [](Qt::ApplicationState state) { QuietMode::setInFront(state == Qt::ApplicationActive); });

    auto* v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    v->addWidget(m_titleBar);
    v->addWidget(m_modes, 1);

    auto* h = new QHBoxLayout(m_shell);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(0);
    h->addWidget(m_sidebar);
    h->addWidget(m_pages, 1);
    m_pages->addWidget(m_library);
    m_pages->addWidget(m_warmup);
    m_pages->addWidget(m_runners);
    m_pages->addWidget(m_saves);
    m_pages->addWidget(m_mods);
    m_pages->addWidget(m_settings);
    m_pages->addWidget(m_details);
    m_pages->addWidget(m_gameSettings);

    m_modes->insertWidget(SetupMode, m_firstLaunch);
    m_modes->insertWidget(ShellMode, m_shell);
    m_modes->insertWidget(InGameMode, m_inGame);
    m_modes->insertWidget(TvModeIndex, m_tv);
    connect(m_sidebar, &Sidebar::tvModeRequested, this, &MainWindow::openTvMode);
    connect(m_tv, &TvMode::closed, this, &MainWindow::closeTvMode);
    connect(m_tv, &TvMode::playRequested, this, [this](const Game& game) {
        closeTvMode();
        m_backToTv = true;
        play(game);
    });
    // the pause menu a gamepad opens while a game runs (Back + Start held)
    connect(&m_s.emulator, &EmulatorController::gamepadMenuRequested, this, [this] {
        // a paused game: the same buttons resume it (Settings → While playing → Pause the game)
        if (m_s.emulator.frozen()) {
            if (m_pauseMenu)
                m_pauseMenu->hide();
            m_s.emulator.unfreeze();
            m_s.emulator.focusGame();
            return;
        }
        if (!m_pauseMenu)
            m_pauseMenu = new PauseMenu(m_s.emulator, this);
        m_pauseMenu->open(m_s.emulator.game().title());
    });

    connect(m_sidebar, &Sidebar::navigate, this, &MainWindow::showPage);
    connect(m_sidebar, &Sidebar::nowPlayingClicked, this, &MainWindow::enterInGame);
    const auto search = [this] {
        showPage(Page::Library);
        m_library->searchBox()->lineEdit()->setFocus(Qt::ShortcutFocusReason);
        m_library->searchBox()->lineEdit()->selectAll();
    };
    connect(m_sidebar, &Sidebar::searchRequested, this, search);
    connect(new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_K), m_shell), &QShortcut::activated, this, search);
    connect(m_library, &LibraryPage::playRequested, this, &MainWindow::play);
    connect(m_library, &LibraryPage::detailsRequested, this, &MainWindow::showGameDetails);
    connect(m_library, &LibraryPage::addGamesRequested, this, &MainWindow::addGameFolder);
    connect(m_library, &LibraryPage::nowPlayingRequested, this, &MainWindow::enterInGame);
    connect(m_library, &LibraryPage::tvModeRequested, this, &MainWindow::openTvMode); // XSEmu Reloaded
    connect(m_settings, &SettingsPage::addGamesRequested, this, &MainWindow::addGameFolder);
    connect(m_details, &GameDetailsPage::back, this, [this] { showPage(Page::Library); });
    connect(m_details, &GameDetailsPage::playRequested, this, &MainWindow::play);
    const auto warmUp = [this](const Game& game) {
        m_s.warmup.start(false, game);
        showPage(Page::Warmup);
    };
    connect(m_library, &LibraryPage::warmupRequested, this, warmUp);
    connect(m_details, &GameDetailsPage::warmupRequested, this, warmUp);
    connect(m_details, &GameDetailsPage::manageRunners, this, [this] { showPage(Page::Runners); });
    connect(m_details, &GameDetailsPage::openSettings, this, &MainWindow::showGameSettings);
    connect(m_gameSettings, &GameSettingsPage::back, this, [this] { showGameDetails(m_gameSettings->game()); });
    connect(m_gameSettings, &GameSettingsPage::manageRunners, this, [this] { showPage(Page::Runners); });
    connect(m_runners, &RunnersPage::manageMods, this, [this] { showPage(Page::Mods); });
    connect(m_details, &GameDetailsPage::manageSaves, this, [this](const QString& titleId) {
        m_saves->showGame(titleId);
        showPage(Page::Saves);
    });
    connect(m_details, &GameDetailsPage::manageMods, this, [this](const QString& titleId) {
        m_mods->showGame(titleId);
        showPage(Page::Mods);
    });
    // XSEmu Reloaded: the library card's rail goes where the details page's does
    connect(m_library, &LibraryPage::manageRunners, this, [this] { showPage(Page::Runners); });
    connect(m_library, &LibraryPage::manageSaves, this, [this](const QString& titleId) {
        m_saves->showGame(titleId);
        showPage(Page::Saves);
    });
    connect(m_library, &LibraryPage::manageMods, this, [this](const QString& titleId) {
        m_mods->showGame(titleId);
        showPage(Page::Mods);
    });
    // a third-party runner's own window: the floating bar over it brings the launcher back
    connect(this, &QObject::destroyed, m_floating, &QObject::deleteLater);
    connect(m_floating, &FloatingBar::showLauncher, this, [this] {
        if (isMinimized())
            showNormal();
        raise();
        activateWindow();
        showPage(Page::Library);
    });
    connect(m_firstLaunch, &FirstLaunchPage::addGamesRequested, this, &MainWindow::addGameFolder);
    connect(m_firstLaunch, &FirstLaunchPage::finished, this, [this] { showPage(Page::Library); });
    connect(m_inGame, &InGameView::backToLibrary, this, &MainWindow::leaveInGame);
    connect(m_inGame, &InGameView::relaunchRequested, this, &MainWindow::play);
    connect(m_inGame, &InGameView::fullScreenToggled, this, &MainWindow::toggleFullScreen);

    connect(&m_s.settings, &AppSettings::changed, this, [this](const QString& key) {
        if (key == QLatin1String(AppSettings::Key::FirstLaunchDone))
            syncMode();
    });
    connect(&m_s.emulator, &EmulatorController::exited, this, [this](const EmulatorController::ExitInfo& info) {
        using K = EmulatorController::ExitInfo::Kind;
        m_s.warmup.check(info.game); // the run may have recorded pipelines no warm-up has built
        if (m_backToTv && (info.kind == EmulatorController::ExitInfo::Kind::Stopped || info.kind == EmulatorController::ExitInfo::Kind::TitleExit)) {
            m_backToTv = false;
            if (m_inGameMode)
                leaveInGame();
            openTvMode();
            return;
        }
        m_backToTv = false;
        if (info.kind == K::Stopped || info.kind == K::TitleExit) {
            if (m_inGameMode)
                leaveInGame();
            return;
        }
        EmulatorController::ExitInfo shown = info;
        shown.hint = LaunchErrors::setupHint(m_s, m_s.emulator.runner());
        if (m_inGameMode) {
            if (isFullScreen())
                toggleFullScreen();
            m_inGame->showExit(shown);
            return;
        }
        const Game game = info.game;
        LaunchErrors::showExit(this, shown, [this, game] { play(game); });
    });
    connect(&Theme::instance(), &Theme::changed, this, [this] {
        setWindowIcon(Icon::appIcon());
        update();
    });

    SettingsImport::install(
        this, m_s,
        [this] {
            if (m_pages->currentWidget() == m_gameSettings)
                return m_gameSettings->game().titleId();
            return m_pages->currentWidget() == m_details ? m_details->game().titleId() : QString();
        },
        [this] { return !m_inGameMode && m_s.settings.firstLaunchDone(); });

#ifndef Q_OS_WIN
    qApp->installEventFilter(this);
#endif
    syncMode();
}

void MainWindow::syncMode()
{
    const bool setup = !m_s.settings.firstLaunchDone();
    const bool inGame = !setup && m_inGameMode;
    if (m_tvMode && !setup && !inGame) {
        m_modes->setCurrentIndex(TvModeIndex);
        m_titleBar->setVisible(false);
        return;
    }
    m_modes->setCurrentIndex(setup ? SetupMode : inGame ? InGameMode : ShellMode);
    m_titleBar->setVisible(!inGame);
    m_titleBar->setCaption(setup ? XT("XSEmu Reloaded \u00B7 Setup") : QString());
}

void MainWindow::showPage(Page page)
{
    switch (page) {
    case Page::Library: Motion::switchTo(m_pages, m_library); break;
    case Page::Warmup: Motion::switchTo(m_pages, m_warmup); break;
    case Page::Runners: Motion::switchTo(m_pages, m_runners); break;
    case Page::Saves: Motion::switchTo(m_pages, m_saves); break;
    case Page::Mods: Motion::switchTo(m_pages, m_mods); break;
    case Page::Settings: Motion::switchTo(m_pages, m_settings); break;
    case Page::GameDetails: Motion::switchTo(m_pages, m_details); break;
    case Page::GameSettings: Motion::switchTo(m_pages, m_gameSettings); break;
    }
    m_sidebar->setCurrent(page);
    if (m_inGameMode)
        leaveInGame();
    syncMode();
    m_s.shaderCache.refreshIfStale();
}

void MainWindow::showGameDetails(const Game& game)
{
    m_details->setGame(game);
    m_gameSettings->setGame(game); // so it follows the game's runner from here on, for its Runs with note
    showPage(Page::GameDetails);
}

void MainWindow::showGameSettings(const Game& game)
{
    m_gameSettings->setGame(game);
    showPage(Page::GameSettings);
}

void MainWindow::play(const Game& game)
{
    if (m_s.emulator.isActive() && m_s.emulator.game().titleId() == game.titleId()) {
        enterInGame();
        return;
    }
    const EmulatorController::LaunchCheck check = m_s.emulator.checkLaunch(game);
    if (!check.ok()) {
        LaunchErrors::showLaunchProblem(this, m_s, game, check, [this, game] { play(game); });
        return;
    }
    LaunchErrors::setupThenPlay(this, m_s, game, [this, game] {
        LaunchErrors::syncSaves(this, m_s, game, [this, game] { start(game); });
    });
}

void MainWindow::start(const Game& game)
{
    // the setup steps may have taken a while: what was true at the Play click is asked again
    const EmulatorController::LaunchCheck check = m_s.emulator.checkLaunch(game);
    if (!check.ok()) {
        LaunchErrors::showLaunchProblem(this, m_s, game, check, [this, game] { play(game); });
        return;
    }
    QString error;
    m_inGame->clearExit();
    m_s.warmup.stopCheck();
    if (!m_s.emulator.start(game, m_inGame->hostWinId(), &error)) {
        EmulatorController::ExitInfo info;
        info.kind = EmulatorController::ExitInfo::Kind::Error;
        info.message = error;
        info.game = game;
        LaunchErrors::showExit(this, info, [this, game] { play(game); });
        return;
    }
    // the first Play with Discord open offers its presence, once, in a line of the Now playing banner
    if (DiscordPresence::takeOffer(m_s.settings))
        m_library->offerDiscord();
    if (!m_s.emulator.runner().speaksCoreProtocol()) {
        showPage(Page::Library); // it opens its own window; the library says so and the floating bar follows it
        return;
    }
    enterInGame();
}

void MainWindow::enterInGame()
{
    if (m_s.emulator.isActive() && !m_s.emulator.runner().speaksCoreProtocol()) {
        NativeWindow::activate(m_s.emulator.gameWindow());
        return;
    }
    m_inGameMode = true;
    syncMode();
}

void MainWindow::leaveInGame()
{
    if (isFullScreen())
        toggleFullScreen();
    const EmulatorController::State st = m_s.emulator.state();
    if ((st == EmulatorController::State::Running || st == EmulatorController::State::Booting) && m_s.emulator.canPause())
        m_s.emulator.pause();
    m_inGame->clearExit();
    m_inGameMode = false;
    syncMode();
}

void MainWindow::openTvMode()
{
    if (!m_s.settings.firstLaunchDone() || m_tvMode)
        return;
    if (m_inGameMode)
        leaveInGame();
    m_tvMode = true;
    m_tvWasMaximized = isMaximized();
    m_titleBar->setVisible(false);
    m_modes->setCurrentIndex(TvModeIndex);
    if (!isFullScreen())
        showFullScreen();
    m_tv->open();
}

void MainWindow::closeTvMode()
{
    if (!m_tvMode)
        return;
    m_tvMode = false;
    m_tv->hide();
    if (isFullScreen()) {
        if (m_tvWasMaximized)
            showMaximized();
        else
            showNormal();
    }
    syncMode();
}

void MainWindow::toggleFullScreen()
{
    if (!isFullScreen()) {
        if (!m_inGameMode)
            return;
        m_wasMaximized = isMaximized();
        showFullScreen();
        m_inGame->setFullScreen(true);
        return;
    }
    m_inGame->setFullScreen(false);
    if (m_wasMaximized)
        showMaximized();
    else
        showNormal();
}

void MainWindow::addGameFolder()
{
    const QString dir = QFileDialog::getExistingDirectory(this, XT("Add game folder"));
    if (dir.isEmpty())
        return;
    QStringList folders = m_s.settings.gameFolders();
    if (!folders.contains(dir))
        folders << dir;
    m_s.settings.setGameFolders(folders);
}

void MainWindow::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.fillRect(rect(), Theme::color(Theme::Role::Bg));
}

#ifdef Q_OS_WIN
void MainWindow::applyFrame()
{
    if (!WinFrame::enabled() || isFullScreen() || isMinimized())
        return;
    WinFrame::apply(reinterpret_cast<void*>(winId()));
}

void MainWindow::showEvent(QShowEvent* e)
{
    QWidget::showEvent(e);
    applyFrame();
    if (!m_keepTimer) {
        m_keepTimer = new QTimer(this);
        m_keepTimer->setSingleShot(true);
        m_keepTimer->setInterval(150);
        connect(m_keepTimer, &QTimer::timeout, this, &MainWindow::keepOnScreen);
        // a monitor unplugged or a resolution change must never leave the window out of reach
        connect(qApp, &QGuiApplication::screenRemoved, this, [this] { scheduleKeepOnScreen(); });
        connect(qApp, &QGuiApplication::primaryScreenChanged, this, [this] { scheduleKeepOnScreen(); });
    }
    scheduleKeepOnScreen();
}

void MainWindow::changeEvent(QEvent* e)
{
    QWidget::changeEvent(e);
    // leaving full screen (TV mode, F11) puts the frame styles back; Qt dropped them for the full screen
    if (e->type() == QEvent::WindowStateChange && isVisible())
        applyFrame();
}

void MainWindow::scheduleKeepOnScreen()
{
    if (m_keepTimer)
        m_keepTimer->start();
}

void MainWindow::keepOnScreen()
{
    if (!WinFrame::enabled() || isMaximized() || isFullScreen() || isMinimized())
        return;
    QList<QRect> screens;
    for (QScreen* s : QGuiApplication::screens())
        screens << s->availableGeometry();
    const QRect now = geometry();
    const QRect safe = WinFrame::rescueRect(now, screens, Metrics::TitleBar);
    if (safe != now)
        setGeometry(safe);
}

// The mouse over the maximise button belongs to Windows (HTMAXBUTTON: that is what opens the snap
// layouts), so its hover and click arrive as non-client messages
bool MainWindow::ncMessage(void* message, qintptr* result)
{
    MSG* msg = static_cast<MSG*>(message);
    const bool onMax = msg->wParam == HTMAXBUTTON;
    switch (msg->message) {
    case WM_NCMOUSEMOVE:
        m_titleBar->setMaximiseHover(onMax);
        if (onMax) {
            TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE | TME_NONCLIENT, msg->hwnd, 0};
            TrackMouseEvent(&t);
            *result = 0;
            return true;
        }
        return false;
    case WM_NCMOUSELEAVE:
    case WM_MOUSEMOVE:
        m_titleBar->setMaximiseHover(false);
        m_ncMaxPressed = false;
        return false;
    case WM_NCLBUTTONDOWN:
    case WM_NCLBUTTONDBLCLK:
        if (onMax) {
            m_ncMaxPressed = true; // not to DefWindowProc: it would paint its own classic button
            *result = 0;
            return true;
        }
        return false;
    case WM_NCLBUTTONUP:
        if (onMax) {
            const bool click = m_ncMaxPressed;
            m_ncMaxPressed = false;
            if (click)
                m_titleBar->clickMaximise();
            *result = 0;
            return true;
        }
        m_ncMaxPressed = false;
        return false;
    default:
        return false;
    }
}

bool MainWindow::nativeEvent(const QByteArray& eventType, void* message, qintptr* result)
{
    MSG* msg = static_cast<MSG*>(message);
    if (WinFrame::enabled()) {
        switch (msg->message) {
        case WM_NCCALCSIZE:
            if (WinFrame::calcSize(msg->hwnd, msg->wParam, msg->lParam, result))
                return true;
            break;
        case WM_NCHITTEST: {
            const qreal dpr = devicePixelRatioF();
            POINT origin = {0, 0};
            ClientToScreen(msg->hwnd, &origin);
            RECT client;
            GetClientRect(msg->hwnd, &client);
            WinFrame::HitInput in;
            in.point = QPoint(GET_X_LPARAM(msg->lParam) - origin.x, GET_Y_LPARAM(msg->lParam) - origin.y);
            in.windowSize = QSize(client.right, client.bottom);
            in.border = qRound(kResizeBorder * dpr);
            in.maximized = isMaximized();
            in.fullScreen = isFullScreen();
            if (m_titleBar->isVisible()) {
                in.titleBar = WinFrame::scaled(QRect(m_titleBar->mapTo(this, QPoint()), m_titleBar->size()), dpr);
                in.maxButton = WinFrame::scaled(m_titleBar->maximiseRect(this), dpr);
                for (const QRect& r : m_titleBar->buttonRects(this))
                    in.interactive << WinFrame::scaled(r, dpr);
            }
            if (m_modes->currentIndex() == InGameMode)
                in.gameArea = WinFrame::scaled(QRect(m_inGame->mapTo(this, QPoint()), m_inGame->size()), dpr);
            using H = WinFrame::Hit;
            switch (WinFrame::hitTest(in)) {
            case H::Caption: *result = HTCAPTION; return true;
            case H::MaxButton: *result = HTMAXBUTTON; return true;
            case H::Left: *result = HTLEFT; return true;
            case H::Right: *result = HTRIGHT; return true;
            case H::Top: *result = HTTOP; return true;
            case H::Bottom: *result = HTBOTTOM; return true;
            case H::TopLeft: *result = HTTOPLEFT; return true;
            case H::TopRight: *result = HTTOPRIGHT; return true;
            case H::BottomLeft: *result = HTBOTTOMLEFT; return true;
            case H::BottomRight: *result = HTBOTTOMRIGHT; return true;
            case H::Client: *result = HTCLIENT; return true;
            }
            break;
        }
        case WM_EXITSIZEMOVE:
        case WM_DISPLAYCHANGE:
        case WM_DPICHANGED:
            scheduleKeepOnScreen();
            break;
        default:
            if (ncMessage(message, result))
                return true;
        }
        return QWidget::nativeEvent(eventType, message, result);
    }
    if (msg->message == WM_NCHITTEST && !isMaximized() && !isFullScreen()) {
        RECT r;
        GetWindowRect(msg->hwnd, &r);
        const LONG x = GET_X_LPARAM(msg->lParam);
        const LONG y = GET_Y_LPARAM(msg->lParam);
        const LONG b = LONG(kResizeBorder * devicePixelRatioF());
        const bool left = x < r.left + b;
        const bool right = x >= r.right - b;
        const bool top = y < r.top + b;
        const bool bottom = y >= r.bottom - b;
        LRESULT hit = 0;
        if (top && left) hit = HTTOPLEFT;
        else if (top && right) hit = HTTOPRIGHT;
        else if (bottom && left) hit = HTBOTTOMLEFT;
        else if (bottom && right) hit = HTBOTTOMRIGHT;
        else if (left) hit = HTLEFT;
        else if (right) hit = HTRIGHT;
        else if (top) hit = HTTOP;
        else if (bottom) hit = HTBOTTOM;
        if (hit) {
            *result = hit;
            return true;
        }
    }
    return QWidget::nativeEvent(eventType, message, result);
}
#else
bool MainWindow::eventFilter(QObject* o, QEvent* e)
{
    if (e->type() == QEvent::MouseButtonPress && o->isWidgetType() && static_cast<QWidget*>(o)->window() == this
        && !isMaximized() && !isFullScreen() && windowHandle()) {
        auto* me = static_cast<QMouseEvent*>(e);
        const QPoint pos = mapFromGlobal(me->globalPosition().toPoint());
        Qt::Edges edges;
        if (pos.x() < kResizeBorder) edges |= Qt::LeftEdge;
        if (pos.x() >= width() - kResizeBorder) edges |= Qt::RightEdge;
        if (pos.y() < kResizeBorder) edges |= Qt::TopEdge;
        if (pos.y() >= height() - kResizeBorder) edges |= Qt::BottomEdge;
        if (me->button() == Qt::LeftButton && edges && windowHandle()->startSystemResize(edges))
            return true;
    }
    return QWidget::eventFilter(o, e);
}
#endif
