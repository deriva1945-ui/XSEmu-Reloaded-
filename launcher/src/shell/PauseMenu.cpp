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
                                              {XT("Close the game"), QStringLiteral("stop")},
                                              {XT("Force close"), QStringLiteral("close-circle")}};
    for (const auto& [text, icon] : rows) {
        auto* b = new Button(text, Button::Variant::Secondary, Button::Size::Large, icon);
        b->setAccessibleName(text);
        v->addWidget(b);
        const int index = int(m_buttons.size());
        connect(b, &QAbstractButton::clicked, this, [this, index] {
            choose(index);
            activate();
        });
        m_buttons << b;
    }
    m_buttons.last()->setToolTip(XT("Ends the game now, without waiting for it to close itself; what it had not saved is lost."));
    setFixedWidth(380);
    connect(m_pad, &GamepadInput::pressed, this, [this](GamepadInput::Button button) {
        switch (button) {
        case GamepadInput::Up: choose(m_current - 1); break;
        case GamepadInput::Down: choose(m_current + 1); break;
        case GamepadInput::A: activate(); break;
        case GamepadInput::B: hide(); break;
        default: break;
        }
    });
    connect(&m_emulator, &EmulatorController::stateChanged, this, [this](EmulatorController::State s) {
        if (s == EmulatorController::State::Idle)
            hide();
    });
}

void PauseMenu::open(const QString& gameName)
{
    m_title->setText(gameName.isEmpty() ? XT("Game menu") : gameName);
    choose(0);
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

void PauseMenu::choose(int index)
{
    m_current = qBound(0, index, int(m_buttons.size()) - 1);
    for (int i = 0; i < m_buttons.size(); ++i)
        m_buttons.at(i)->setVariant(i == m_current ? Button::Variant::Primary : Button::Variant::Secondary);
    m_buttons.at(m_current)->setFocus(Qt::TabFocusReason);
}

void PauseMenu::activate()
{
    const int chosen = m_current;
    hide();
    if (chosen == 1)
        m_emulator.stop();
    else if (chosen == 2)
        m_emulator.forceStop();
    else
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
    case Qt::Key_Escape: hide(); m_emulator.focusGame(); return;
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
