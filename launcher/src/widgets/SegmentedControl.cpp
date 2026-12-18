#include "SegmentedControl.h"

#include "Motion.h"
#include "Trama.h"
#include "theme/Theme.h"

#include <QAccessible>
#include <QAccessibleWidget>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

namespace {
// XSEmu Reloaded: a screen reader hears the control's name (its settings row) and the chosen segment as
// its value, the way it reads a list box
class SegmentedAccessible : public QAccessibleWidget {
public:
    explicit SegmentedAccessible(SegmentedControl* w)
        : QAccessibleWidget(w, QAccessible::ComboBox)
    {
    }
    QString text(QAccessible::Text t) const override
    {
        if (t == QAccessible::Value) {
            const auto* seg = static_cast<const SegmentedControl*>(widget());
            return seg->items().value(seg->currentIndex());
        }
        return QAccessibleWidget::text(t);
    }
};

QAccessibleInterface* segmentedFactory(const QString& className, QObject* object)
{
    if (className == QLatin1String("SegmentedControl") && object && object->isWidgetType())
        return new SegmentedAccessible(static_cast<SegmentedControl*>(object));
    return nullptr;
}
}

SegmentedControl::SegmentedControl(const QStringList& items, QWidget* parent)
    : QWidget(parent)
    , m_slide(new Tween(this, Motion::Base, Motion::out(), 1))
{
    static const bool registered = [] {
        QAccessible::installFactory(segmentedFactory);
        return true;
    }();
    Q_UNUSED(registered)
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    // Horizontal Preferred, not Fixed: the card this sits in must be able to narrow it (the labels
    // elide), or one wide row sets the whole page's minimum layout width.
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    setCursor(Qt::PointingHandCursor);
    setItems(items);
    connect(&Theme::instance(), &Theme::changed, this, [this] { updateGeometry(); update(); });
}

void SegmentedControl::setItems(const QStringList& items)
{
    m_items = items;
    m_enabled = QList<bool>(items.size(), true);
    m_current = qBound(0, m_current, qMax(0, int(items.size()) - 1));
    updateGeometry();
    update();
}

void SegmentedControl::setCurrentIndex(int index)
{
    if (index < 0 || index >= m_items.size() || index == m_current)
        return;
    const QList<QRect> rects = segmentRects();
    const QRectF to = rects.value(m_current);
    m_from = m_from.isNull() ? to : QRectF(m_from.x() + (to.x() - m_from.x()) * m_slide->value(), to.y(), m_from.width() + (to.width() - m_from.width()) * m_slide->value(), to.height());
    m_current = index;
    m_slide->set(0);
    m_slide->to(1);
    update();
    if (QAccessible::isActive()) {
        QAccessibleValueChangeEvent ev(this, m_items.value(index));
        QAccessible::updateAccessibility(&ev);
    }
    emit currentChanged(index);
}

void SegmentedControl::setItemEnabled(int index, bool enabled)
{
    if (index >= 0 && index < m_enabled.size()) {
        m_enabled[index] = enabled;
        update();
    }
}

QList<QRect> SegmentedControl::segmentRects() const
{
    // Natural widths first, then one squeeze if the card a control sits in is narrower than its
    // labels: a settings card must be free to shrink, or it takes the whole page's layout with it.
    const QFontMetrics fm(Theme::font(12, 600));
    QList<int> widths;
    int natural = 4;
    for (const QString& item : m_items) {
        widths << fm.horizontalAdvance(item) + 20;
        natural += widths.last();
    }
    if (natural > width() && !m_items.isEmpty()) {
        const int each = qMax(12, (width() - 4) / m_items.size());
        widths.fill(each);
    }
    QList<QRect> out;
    int x = 2;
    for (int w : widths) {
        out << QRect(x, 2, w, 24);
        x += w;
    }
    return out;
}

QSize SegmentedControl::sizeHint() const
{
    int w = 4;
    for (const QString& s : m_items)
        w += QFontMetrics(Theme::font(12, 600)).horizontalAdvance(s) + 20;
    return {w, 28};
}

void SegmentedControl::paintEvent(QPaintEvent*)
{
    const Palette& c = Theme::instance().palette();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (!isEnabled())
        p.setOpacity(Metrics::DisabledOpacity);
    // "Trama": a sunken track with a hairline; the chosen segment is a dark red block with a strip of
    // red cells along its foot
    QPainterPath track;
    track.addRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 4, 4);
    p.fillPath(track, c.sunken);
    p.setPen(QPen(c.border, 1));
    p.drawPath(track);
    const QList<QRect> rects = segmentRects();
    if (m_current >= 0 && m_current < rects.size()) {
        const QRectF to = rects[m_current];
        const qreal t = m_slide->value();
        const QRectF from = m_from.isNull() ? to : m_from;
        const QRectF r(from.x() + (to.x() - from.x()) * t, to.y(), from.width() + (to.width() - from.width()) * t, to.height());
        QPainterPath seg;
        seg.addRoundedRect(r, 2, 2);
        p.fillPath(seg, Motion::mix(c.bg, c.accent, Theme::instance().isDark() ? 0.14 : 0.12));
        p.save();
        p.setClipPath(seg);
        Trama::paint(p, QRectF(r.x(), r.bottom() - 3, r.width(), 3), Trama::Mode::Fill, c.accent);
        p.restore();
    }
    for (int i = 0; i < rects.size(); ++i) {
        QRectF r = rects[i];
        const bool sel = i == m_current;
        p.setFont(Theme::font(12, sel ? 600 : 500));
        QColor fg = sel ? Motion::mix(c.text2, c.text, m_slide->value()) : (i == m_hovered ? c.text : c.text2);
        if (!m_enabled.value(i, true))
            fg = c.text3;
        p.setPen(fg);
        p.drawText(r, Qt::AlignCenter, QFontMetrics(p.font()).elidedText(m_items[i], Qt::ElideRight, int(r.width()) - 8));
    }
    if (hasFocus() && m_keyboardFocus) {
        p.setPen(Theme::focusPen());
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 4, 4);
    }
}

void SegmentedControl::mouseMoveEvent(QMouseEvent* e)
{
    int over = -1;
    const QList<QRect> rects = segmentRects();
    for (int i = 0; i < rects.size(); ++i) {
        if (rects[i].contains(e->position().toPoint()) && m_enabled.value(i, true))
            over = i;
    }
    setCursor(over >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
    if (over != m_hovered) {
        m_hovered = over;
        update();
    }
}

void SegmentedControl::leaveEvent(QEvent*)
{
    m_hovered = -1;
    update();
}

void SegmentedControl::focusInEvent(QFocusEvent* e)
{
    m_keyboardFocus = e->reason() == Qt::TabFocusReason || e->reason() == Qt::BacktabFocusReason;
    QWidget::focusInEvent(e);
}

void SegmentedControl::focusOutEvent(QFocusEvent* e)
{
    m_keyboardFocus = false;
    QWidget::focusOutEvent(e);
}

void SegmentedControl::mousePressEvent(QMouseEvent* e)
{
    m_keyboardFocus = false;
    const QList<QRect> rects = segmentRects();
    for (int i = 0; i < rects.size(); ++i) {
        if (rects[i].contains(e->position().toPoint()) && m_enabled.value(i, true)) {
            setCurrentIndex(i);
            return;
        }
    }
}

void SegmentedControl::keyPressEvent(QKeyEvent* e)
{
    if (e->key() == Qt::Key_Left || e->key() == Qt::Key_Right) {
        m_keyboardFocus = true;
        const int step = e->key() == Qt::Key_Left ? -1 : 1;
        for (int i = m_current + step; i >= 0 && i < m_items.size(); i += step) {
            if (m_enabled.value(i, true)) {
                setCurrentIndex(i);
                break;
            }
        }
        return;
    }
    QWidget::keyPressEvent(e);
}
