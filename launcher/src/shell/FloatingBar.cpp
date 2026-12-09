#include "FloatingBar.h"
#include "core/Language.h"

#include "app/Services.h"
#include "core/NativeWindow.h"
#include "core/ProgressParsers.h"
#include "widgets/Button.h"
#include "widgets/CoverThumb.h"
#include "widgets/Icon.h"
#include "widgets/Text.h"

#include <QCursor>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPropertyAnimation>
#include <QScreen>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {

#ifdef Q_OS_WIN
constexpr int kHotkeyId = 0x5845; // "XE"
#endif
constexpr int kFadeMs = 180;
constexpr int kTopStrip = 6; // how near the top of the game's window the mouse brings the bar back

class Rule : public QWidget {
public:
    Rule() { setFixedSize(1, 14); }

protected:
    void paintEvent(QPaintEvent*) override { QPainter(this).fillRect(rect(), Theme::withAlpha(Theme::color(Theme::Role::HudText2), 0.3)); }
};

QString runningFor(qint64 s)
{
    const qint64 m = s / 60;
    if (m < 1)
        return XT("Running");
    if (m < 60)
        return XT("Running %1 min").arg(m);
    return XT("Running %1 h %2 min").arg(m / 60).arg(m % 60);
}

}

FloatingBar::FloatingBar(Services& services)
    : QWidget(nullptr, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus)
    , m_s(services)
    , m_pill(new QWidget)
    , m_cover(new CoverThumb(QSize(12, 17)))
    , m_title(new Label({}, Label::Style::SmallStrong, Theme::Role::HudText))
    , m_runner(new Label({}, Label::Style::Small, Theme::Role::HudText2))
    , m_time(new Label({}, Label::Style::Small, Theme::Role::HudText2))
    , m_stats(new Label({}, Label::Style::SmallStrong, Theme::Role::HudText))
    , m_show(new Button(XT("Show XSEmu Reloaded"), Button::Variant::OnArt, Button::Size::Tiny, QStringLiteral("back")))
    , m_stop(new Button(XT("Stop"), Button::Variant::DangerGhost, Button::Size::Tiny, QStringLiteral("stop")))
    , m_pause(new Button(XT("Pause"), Button::Variant::OnArt, Button::Size::Tiny, QStringLiteral("pause")))
    , m_fade(new QPropertyAnimation(this, "windowOpacity", this))
{
    setObjectName(QStringLiteral("floatingBar"));
    setAttribute(Qt::WA_TranslucentBackground); // only for the rounded corners: the bar itself is solid
    setAttribute(Qt::WA_ShowWithoutActivating);
    setWindowTitle(XT("XSEmu Reloaded"));
    m_show->setObjectName(QStringLiteral("floatingShow"));
    m_stop->setObjectName(QStringLiteral("floatingStop"));
    m_stats->setObjectName(QStringLiteral("floatingStats"));
    m_show->setToolTip(XT("Show XSEmu Reloaded"));
    m_stop->setToolTip(XT("Stop the game"));
    m_pause->setObjectName(QStringLiteral("floatingPause"));
    m_pause->hide();

    auto* v = new QHBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    auto* h = new QHBoxLayout(m_pill);
    h->setContentsMargins(10, 4, 6, 5);
    h->setSpacing(8);
    h->addWidget(new BrandMark(14));
    h->addWidget(m_cover);
    h->addWidget(m_title);
    h->addWidget(new Rule);
    h->addWidget(m_runner);
    h->addWidget(new Rule);
    h->addWidget(m_time);
    h->addWidget(m_stats);
    h->addWidget(m_show);
    h->addWidget(m_pause);
    h->addWidget(m_stop);
    v->addWidget(m_pill);
#ifdef Q_OS_WIN
    m_pill->setToolTip(XT("It hides by itself after a few seconds; move the mouse to the top of the game's window, or press Ctrl+Shift+H, to bring it back. Drag to move it."));
#else
    m_pill->setToolTip(XT("It hides by itself after a few seconds; move the mouse to the top of the game's window to bring it back. Drag to move it."));
#endif

    m_fade->setDuration(kFadeMs);
    connect(m_fade, &QPropertyAnimation::finished, this, [this] {
        if (!m_revealed)
            hide();
    });
    connect(m_show, &Button::clicked, this, &FloatingBar::showLauncher);
    connect(m_stop, &Button::clicked, &m_s.emulator, &EmulatorController::stop);
    connect(m_pause, &Button::clicked, this, &FloatingBar::onPause);
    m_disarm.setSingleShot(true);
    m_disarm.setInterval(6000);
    connect(&m_disarm, &QTimer::timeout, this, &FloatingBar::disarm);
    connect(&m_s.emulator, &EmulatorController::frozenChanged, this, [this] {
        disarm();
        sync();
    });
    connect(&m_s.emulator, &EmulatorController::stateChanged, this, [this](EmulatorController::State st) {
        if (st == EmulatorController::State::Idle) {
            m_moved = false;
            m_stats->clear();
        }
        // follow the game only while a runner plays in its own window
        if (st != EmulatorController::State::Idle && !m_s.emulator.runner().speaksCoreProtocol())
            m_poll.start();
        else
            m_poll.stop();
        sync();
    });
    connect(&m_s.emulator, &EmulatorController::gameWindowChanged, this, &FloatingBar::sync);
    connect(&m_s.covers, &CoverArtService::artChanged, this, [this] {
        m_coverTitle.clear();
        sync();
    });
    connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
    m_poll.setInterval(250);
    connect(&m_poll, &QTimer::timeout, this, &FloatingBar::sync);
#ifdef Q_OS_WIN
    m_hotkey = RegisterHotKey(reinterpret_cast<HWND>(winId()), kHotkeyId, MOD_CONTROL | MOD_SHIFT | MOD_NOREPEAT, 'H');
#endif
}

FloatingBar::~FloatingBar()
{
#ifdef Q_OS_WIN
    if (m_hotkey)
        UnregisterHotKey(reinterpret_cast<HWND>(winId()), kHotkeyId);
#endif
}

void FloatingBar::readTitle()
{
    const ProgressParsers::TitleStats t = ProgressParsers::windowTitle(NativeWindow::title(m_s.emulator.gameWindow()));
    QString text;
    if (t.loadingPipelines)
        text = t.pipelinesTotal > 0 ? (t.pipelinesTotal == 100 ? XT("Pipelines %1%").arg(t.pipelinesDone) : XT("Pipelines %1/%2").arg(t.pipelinesDone).arg(t.pipelinesTotal))
                                    : XT("Loading pipelines");
    else if (t.fps >= 0)
        text = t.msPerFrame >= 0 ? XT("%1 fps · %2 ms").arg(qRound(t.fps)).arg(t.msPerFrame, 0, 'f', 1) : XT("%1 fps").arg(qRound(t.fps));
    m_stats->setText(text);
    m_stats->setVisible(!text.isEmpty());
}

void FloatingBar::sync()
{
    using S = EmulatorController::State;
    const S st = m_s.emulator.state();
    const bool ownWindow = st != S::Idle && !m_s.emulator.runner().speaksCoreProtocol();
    const quintptr game = m_s.emulator.gameWindow();
    if (!ownWindow && !m_screenshot) {
        m_revealed = false;
        m_fade->stop();
        hide();
        return;
    }
    if (ownWindow) {
        const Game& g = m_s.emulator.game();
        if (g.titleId() != m_coverTitle) {
            m_coverTitle = g.titleId();
            m_cover->setCover(m_s.art(g.titleId(), CoverCache::Kind::Grid), g.title());
        }
        m_title->setText(g.title());
        m_runner->setText(m_s.emulator.runner().name);
        m_time->setText(st == S::Booting    ? XT("Starting")
                        : st == S::Stopping ? XT("Stopping")
                        : m_s.emulator.frozen() ? XT("Paused")
                                            : runningFor(m_s.emulator.sessionSeconds()));
        m_stop->setEnabled(st != S::Stopping);
        // Pause is asked about only while the bar shows: nothing more on each tick while hidden
        const bool frozen = m_s.emulator.frozen();
        const bool offer = frozen || (m_revealed && m_s.emulator.canFreeze());
        if (m_pause->isHidden() == offer) {
            m_pause->setVisible(offer);
            adjustSize();
        }
        // the title once a second while it shows: larp updates it about that often
        if (game && m_revealed && m_titleTick++ % 4 == 0)
            readTitle();
    }
    if (m_screenshot) {
        if (!m_revealed)
            reveal();
        return;
    }
    // paused: it stays where Resume can be reached (a frozen game's window may not count as in front)
    if (m_s.emulator.frozen()) {
        reveal();
        if (!m_moved)
            place();
        return;
    }

    const bool wanted = game && NativeWindow::isForeground(game, isVisible() ? winId() : 0);
    if (!wanted) {
        if (m_revealed)
            fadeOut();
        return;
    }
    const QRect area = NativeWindow::geometry(game);
    const QPoint mouse = QCursor::pos();
    const bool atTop = !area.isEmpty() && mouse.x() >= area.left() && mouse.x() <= area.right() && mouse.y() >= area.top() - 2
                       && mouse.y() <= area.top() + kTopStrip;
    const bool over = isVisible() && frameGeometry().contains(mouse);
    if (atTop) {
        reveal();
    } else if (over || m_dragging) {
        m_since.restart();
    } else if (m_revealed && m_since.elapsed() > kVisibleMs) {
        fadeOut();
    }
    if (m_revealed && !m_moved)
        place();
}

void FloatingBar::onPause()
{
    if (m_s.emulator.frozen()) {
        m_s.emulator.unfreeze();
        m_s.emulator.focusGame();
        return;
    }
    if (!m_armed) {
        // asked in one line, on the button itself: no dialog over the game
        m_armed = true;
        m_pause->setText(XT("Pause? The sound or online play may cut out. Click again"));
        m_pause->setVariant(Button::Variant::Soft);
        adjustSize();
        m_since.restart();
        m_disarm.start();
        return;
    }
    disarm();
    m_s.emulator.freeze();
}

void FloatingBar::disarm()
{
    m_armed = false;
    m_disarm.stop();
    const bool frozen = m_s.emulator.frozen();
    m_pause->setText(frozen ? XT("Resume") : XT("Pause"));
    m_pause->setIconName(frozen ? QStringLiteral("play") : QStringLiteral("pause"));
    m_pause->setVariant(frozen ? Button::Variant::Soft : Button::Variant::OnArt);
    adjustSize();
}

void FloatingBar::reveal()
{
    m_since.restart();
    adjustSize();
    if (!m_moved)
        place();
    if (m_revealed && isVisible())
        return;
    m_revealed = true;
    m_fade->stop();
    if (!isVisible()) {
        setWindowOpacity(0.0);
        show();
    }
    m_fade->setStartValue(windowOpacity());
    m_fade->setEndValue(1.0);
    m_fade->start();
}

void FloatingBar::fadeOut()
{
    if (!m_revealed)
        return;
    m_revealed = false;
    m_fade->stop();
    m_fade->setStartValue(windowOpacity());
    m_fade->setEndValue(0.0);
    m_fade->start();
}

void FloatingBar::showForScreenshot()
{
    m_screenshot = true;
    m_title->setText(QStringLiteral("Signal Garden"));
    m_runner->setText(QStringLiteral("larp"));
    m_time->setText(runningFor(42 * 60));
    m_stats->setText(XT("%1 fps · %2 ms").arg(59).arg(17.1, 0, 'f', 1));
    sync();
}

void FloatingBar::toggle()
{
    if (m_revealed) {
        fadeOut();
    } else if (m_s.emulator.gameWindow()) {
        readTitle();
        reveal();
    }
}

void FloatingBar::place()
{
    const QRect game = NativeWindow::geometry(m_s.emulator.gameWindow());
    QScreen* screen = game.isEmpty() ? QGuiApplication::primaryScreen() : QGuiApplication::screenAt(game.center());
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    const QRect avail = screen->availableGeometry();
    const QRect over = game.isEmpty() ? avail : game.intersected(screen->geometry());
    // against the top edge of the game's window, inside it
    move(over.center().x() - width() / 2, qMax(over.top(), screen->geometry().top()));
}

void FloatingBar::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(m_pill->geometry()).adjusted(0.5, 0, -0.5, -0.5);
    // a tab hanging from the top edge: square at the top, rounded below
    QPainterPath path;
    const qreal k = 8;
    path.moveTo(r.topLeft());
    path.lineTo(r.topRight());
    path.lineTo(r.right(), r.bottom() - k);
    path.quadTo(r.bottomRight(), QPointF(r.right() - k, r.bottom()));
    path.lineTo(r.left() + k, r.bottom());
    path.quadTo(r.bottomLeft(), QPointF(r.left(), r.bottom() - k));
    path.closeSubpath();
    QColor fill = Theme::color(Theme::Role::Hud);
    fill.setAlpha(255);
    p.fillPath(path, fill);
    p.setPen(QPen(QColor(255, 255, 255, 26), 1));
    p.drawPath(path);
}

void FloatingBar::mousePressEvent(QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton)
        return;
    m_dragging = true;
    m_dragFrom = e->globalPosition().toPoint() - pos();
}

void FloatingBar::mouseMoveEvent(QMouseEvent* e)
{
    if (!m_dragging)
        return;
    move(e->globalPosition().toPoint() - m_dragFrom);
    m_moved = true;
}

void FloatingBar::mouseReleaseEvent(QMouseEvent*)
{
    m_dragging = false;
}

bool FloatingBar::nativeEvent(const QByteArray& type, void* message, qintptr* result)
{
#ifdef Q_OS_WIN
    const MSG* msg = static_cast<const MSG*>(message);
    if (msg->message == WM_HOTKEY && msg->wParam == kHotkeyId) {
        toggle();
        return true;
    }
#endif
    return QWidget::nativeEvent(type, message, result);
}
