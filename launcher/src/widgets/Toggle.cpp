#include "Toggle.h"

#include "Motion.h"
#include "Trama.h"
#include "theme/Theme.h"

#include <QFocusEvent>
#include <QPainter>

Toggle::Toggle(QWidget* parent)
    : QAbstractButton(parent)
    , m_pos(new Tween(this, Motion::Base, QEasingCurve::OutBack))
    , m_press(new Tween(this, Motion::Fast))
    , m_hover(new Tween(this, Motion::Fast))
{
    setCheckable(true);
    setCursor(Qt::PointingHandCursor);
    setFixedSize(46, 24);
    setFocusPolicy(Qt::StrongFocus);
    connect(this, &QAbstractButton::pressed, this, [this] { m_press->to(1); });
    connect(this, &QAbstractButton::released, this, [this] { m_press->to(0); });
    connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
}

void Toggle::checkStateSet()
{
    m_pos->set(isChecked() ? 1 : 0);
    update();
}

void Toggle::nextCheckState()
{
    QAbstractButton::nextCheckState();
    m_pos->to(isChecked() ? 1 : 0);
}

void Toggle::enterEvent(QEnterEvent*) { m_hover->to(1); }
void Toggle::leaveEvent(QEvent*) { m_hover->to(0); }

void Toggle::focusInEvent(QFocusEvent* e)
{
    m_keyboardFocus = e->reason() == Qt::TabFocusReason || e->reason() == Qt::BacktabFocusReason;
    QAbstractButton::focusInEvent(e);
}

void Toggle::focusOutEvent(QFocusEvent* e)
{
    m_keyboardFocus = false;
    QAbstractButton::focusOutEvent(e);
}

void Toggle::paintEvent(QPaintEvent*)
{
    // "Trama": a 46 x 24 track with 4 px corners and a knob of cells; on, the track fills with dark
    // red cells and the knob turns white at the right
    const Palette& c = Theme::instance().palette();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (!isEnabled())
        p.setOpacity(Metrics::DisabledOpacity);
    const qreal pos = m_pos->value();
    const qreal t = qBound<qreal>(0, pos, 1);
    const QRectF track(0.5, 0.5, 45, 23);
    const QColor onTrack = Motion::mix(c.accent, Qt::black, 0.18);
    p.setPen(QPen(Motion::mix(Motion::mix(c.border, c.borderStrong, m_hover->value()), Motion::mix(c.accent, c.bg, 0.55), t), 1));
    p.setBrush(c.sunken);
    p.drawRoundedRect(track, 4, 4);
    if (t > 0.001) {
        p.save();
        p.setOpacity(p.opacity() * t);
        p.setClipRect(QRectF(1, 1, 44, 22));
        Trama::paint(p, QRectF(1, 1, 44, 22), Trama::Mode::Fill, onTrack);
        p.restore();
    }
    const qreal stretch = 4 * m_press->value();
    const qreal knob = 15;
    const qreal x = 4 + pos * (46 - 8 - knob - stretch);
    const QColor knobColor = Motion::mix(Motion::mix(c.text3, c.text2, m_hover->value() * 0.5), QColor(Qt::white), t);
    Trama::paint(p, QRectF(x, 4, knob + stretch, knob), Trama::Mode::Fill, knobColor);
    if (hasFocus() && m_keyboardFocus) {
        p.setBrush(Qt::NoBrush);
        p.setPen(Theme::focusPen());
        p.drawRoundedRect(QRectF(1, 1, 44, 22), 3.5, 3.5);
    }
}
