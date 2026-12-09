#include "PauseMenu.h"

#include "core/EmulatorController.h"
#include "core/GamepadInput.h"
#include "core/Language.h"
#include "theme/Theme.h"
#include "widgets/Button.h"
#include "widgets/Text.h"

#include <QGuiApplication>
#include <QKeyEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QVBoxLayout>

PauseMenu::PauseMenu(EmulatorController& emulator, QWidget* parent)
    : QWidget(parent, Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool)
    , m_emulator(emulator)
    , m_pad(new GamepadInput(this))
    , m_title(new Label({}, Label::Style::SectionTitle))
    , m_confirm(new Label(XT("A pause can cut the sound or drop online play. Press A again to pause."), Label::Style::Small, Theme::Role::Warning))
{
    setAttribute(Qt::WA_TranslucentBackground);
    setAccessibleName(XT("Game menu"));
    setFocusPolicy(Qt::StrongFocus);
    auto* v = new QVBoxLayout(this);
    v->setContentsMargins(28, 24, 28, 24);
    v->setSpacing(10);
    v->addWidget(m_title);
    auto* hint = new Label(XT("Up and Down choose, A takes, B goes back."), Label::Style::Small, Theme::Role::Text2);
    hint->setWordWrap(true);
    v->addWidget(hint);
    v->addSpacing(6);
    const QList<QPair<QString, QString>> rows{{XT("Back to the game"), QStringLiteral("play")},
                                              {XT("Pause"), QStringLiteral("pause")},
                                              {XT("Close the game"), QStringLiteral("stop")},
                                              {XT("Force close"), QStringLiteral("close-circle")}};
    for (const auto& [text, icon] : rows) {
        auto* b = new Button(text, Button::Variant::Secondary, Button::Size::Large, icon);
        b->setAccessibleName(text);
        v->addWidget(b);
        const int index = int(m_buttons.size());
        connect(b, &QAbstractButton::clicked, this, [this, index] {
            const int at = int(m_shown.indexOf(index));
            if (at < 0)
                return;
            if (at != m_current)
                choose(at);
            activate();
        });
        m_buttons << b;
    }
    m_confirm->setObjectName(QStringLiteral("pauseConfirm"));
    m_confirm->setWordWrap(true);
    m_confirm->hide();
    v->addWidget(m_confirm);
    m_buttons.last()->setToolTip(XT("Ends the game now, without waiting for it to close itself; what it had not saved is lost."));
    setFixedWidth(380);
    connect(m_pad, &GamepadInput::pressed, this, [this](GamepadInput::Button button) {
        switch (button) {
        case GamepadInput::Up: choose(m_current - 1); break;
        case GamepadInput::Down: choose(m_current + 1); break;
        case GamepadInput::A: activate(); break;
        case GamepadInput::B: goBack(); break;
        default: break;
        }
    });
    connect(&m_emulator, &EmulatorController::stateChanged, this, [this](EmulatorController::State s) {
        if (s == EmulatorController::State::Idle)
            hide();
    });
    // the pause's longest time, or a resume from elsewhere: the rows follow
    connect(&m_emulator, &EmulatorController::frozenChanged, this, [this] {
        if (isVisible())
            refresh();
    });
}

void PauseMenu::open(const QString& gameName)
{
    m_title->setText(gameName.isEmpty() ? XT("Game menu") : gameName);
    refresh();
    adjustSize();
    if (QScreen* screen = QGuiApplication::primaryScreen()) {
        const QRect r = screen->geometry();
        move(r.center() - QPoint(width() / 2, height() / 2));
    }
    show();
    raise();
    activateWindow();
    if (m_pad->available())
        m_pad->start(60);
}

void PauseMenu::refresh()
{
    const bool paused = m_emulator.frozen();
    m_buttons.at(0)->setText(paused ? XT("Resume") : XT("Back to the game"));
    m_buttons.at(0)->setAccessibleName(m_buttons.at(0)->text());
    m_shown = {0};
    if (!paused && m_emulator.canFreeze())
        m_shown << 1;
    m_shown << 2 << 3;
    for (int i = 0; i < m_buttons.size(); ++i)
        m_buttons.at(i)->setVisible(m_shown.contains(i));
    choose(0);
    adjustSize();
}

QStringList PauseMenu::actions() const
{
    QStringList out;
    for (const int i : m_shown) {
        switch (i) {
        case 0: out << (m_emulator.frozen() ? QStringLiteral("resume") : QStringLiteral("back")); break;
        case 1: out << QStringLiteral("pause"); break;
        case 2: out << QStringLiteral("stop"); break;
        default: out << QStringLiteral("force"); break;
        }
    }
    return out;
}

void PauseMenu::choose(int index)
{
    if (m_shown.isEmpty())
        return;
    m_current = qBound(0, index, int(m_shown.size()) - 1);
    // the question before a pause holds only while Pause stays chosen
    m_armed = false;
    m_confirm->hide();
    for (int i = 0; i < m_buttons.size(); ++i)
        m_buttons.at(i)->setVariant(i == m_shown.at(m_current) ? Button::Variant::Primary : Button::Variant::Secondary);
    m_buttons.at(m_shown.at(m_current))->setFocus(Qt::TabFocusReason);
}

void PauseMenu::activate()
{
    const QString chosen = currentAction();
    if (chosen == QLatin1String("pause")) {
        if (!m_armed) {
            m_armed = true;
            m_confirm->show();
            adjustSize();
            return;
        }
        m_armed = false;
        m_confirm->hide();
        if (m_emulator.freeze())
            refresh(); // the menu stays over the paused game, Resume chosen
        else
            choose(m_current);
        return;
    }
    hide();
    if (chosen == QLatin1String("stop"))
        m_emulator.stop(); // a paused game is resumed first (EmulatorController::stop)
    else if (chosen == QLatin1String("force"))
        m_emulator.forceStop();
    else
        goBack();
}

void PauseMenu::goBack()
{
    hide();
    m_emulator.unfreeze();
    m_emulator.focusGame();
}

void PauseMenu::keyPressEvent(QKeyEvent* event)
{
    switch (event->key()) {
    case Qt::Key_Up: choose(m_current - 1); return;
    case Qt::Key_Down: choose(m_current + 1); return;
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Space: activate(); return;
    case Qt::Key_Escape: goBack(); return;
    default: QWidget::keyPressEvent(event);
    }
}

void PauseMenu::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath path;
    path.addRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 14, 14);
    p.fillPath(path, Theme::color(Theme::Role::Surface));
    p.setPen(QPen(Theme::color(Theme::Role::BorderStrong), 1));
    p.drawPath(path);
}

void PauseMenu::hideEvent(QHideEvent* event)
{
    m_pad->stop();
    QWidget::hideEvent(event);
}
