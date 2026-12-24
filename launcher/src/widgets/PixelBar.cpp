#include "PixelBar.h"

#include "Motion.h"
#include "theme/Theme.h"

#include <QCache>
#include <QPainter>
#include <QtMath>

namespace {
constexpr int Cell = 3;
constexpr int Pitch = 4;
constexpr int SweepMs = 2400;
}

PixelBar::PixelBar(Size size, QWidget* parent)
    : QWidget(parent)
    , m_shown(new Tween(this, 420, QEasingCurve::OutCubic))
{
    setFixedHeight(int(size));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    m_frame.setInterval(16);
    m_frame.setTimerType(Qt::PreciseTimer);
    connect(&m_frame, &QTimer::timeout, this, qOverload<>(&QWidget::update));
    connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
}

void PixelBar::setFraction(double fraction)
{
    const bool wasUnknown = m_fraction < 0;
    m_fraction = fraction < 0 ? -1 : qMin(1.0, fraction);
    if (m_fraction < 0) {
        if (!wasUnknown && isVisible() && !Motion::reduced()) {
            m_clock.start();
            m_frame.start();
        }
        update();
        return;
    }
    if (wasUnknown && !m_live)
        m_frame.stop();
    m_shown->to(m_fraction);
    update();
}

void PixelBar::setColor(const QColor& color)
{
    m_color = color;
    update();
}

void PixelBar::setLive(bool live)
{
    if (live == m_live)
        return;
    m_live = live;
    if (live && isVisible() && !Motion::reduced()) {
        m_clock.start();
        m_frame.start();
    } else {
        m_frame.stop();
    }
    update();
}

void PixelBar::showEvent(QShowEvent*)
{
    if ((m_live || m_fraction < 0) && !Motion::reduced()) {
        if (!m_clock.isValid())
            m_clock.start();
        m_frame.start();
    }
}

void PixelBar::hideEvent(QHideEvent*)
{
    m_frame.stop();
}

void PixelBar::paintEvent(QPaintEvent*)
{
    const Palette& c = Theme::instance().palette();
    QPainter p(this);
    const int cols = (width() + Pitch - Cell) / Pitch;
    const int rows = qMax(1, (height() + Pitch - Cell) / Pitch);
    const int cellH = rows == 1 ? height() : Cell;
    const QColor track = c.sunken;
    const QColor fill = m_color.isValid() ? m_color : c.accent;

    if (m_fraction < 0) {
        // no total: a band a quarter of the bar wide travels across it every 1.6 s
        const double band = qMax(4.0, cols * 0.25);
        const double t = m_clock.isValid() ? double(m_clock.elapsed() % 1600) / 1600.0 : 0.3;
        const double head = -band + t * (cols + band);
        for (int col = 0; col < cols; ++col) {
            const double d = (col - head) / band; // 0 at the head .. 1 at the tail
            const double a = d >= 0 && d <= 1 ? 1.0 - qAbs(d - 0.5) * 2 : 0.0;
            const QColor color = Motion::mix(track, fill, qMin(1.0, a * 1.4));
            for (int row = 0; row < rows; ++row)
                p.fillRect(QRect(col * Pitch, row * Pitch, Cell, cellH), color);
        }
        return;
    }

    const double shown = m_shown->value();
    // at least four cells once anything is done, so a start reads as a start
    int filled = qCeil(shown * cols - 1e-6);
    if (m_fraction > 0 && filled < 4)
        filled = qMin(cols, 4);
    const bool complete = shown >= 0.999;

    // the sweep: a band about a fifth of the bar wide crossing the fill every 2.4 s
    double sweepCentre = -1e9;
    const double band = qMax(6.0, filled * 0.3);
    if (m_live && m_clock.isValid()) {
        const double t = double(m_clock.elapsed() % SweepMs) / SweepMs;
        sweepCentre = -band + t * (filled + 2 * band);
    }

    for (int col = 0; col < cols; ++col) {
        QColor color = track;
        if (col < filled) {
            // the leading edge steps down: full, 2/3, 2/5, 1/5
            const int fromEdge = filled - 1 - col;
            double a = 1.0;
            if (!complete && filled >= 4)
                a = fromEdge == 0 ? 0.2 : fromEdge == 1 ? 0.4 : fromEdge == 2 ? 0.67 : 1.0;
            color = Motion::mix(track, fill, a);
            if (m_live) {
                const double d = qAbs(col - sweepCentre) / band;
                if (d < 1.0)
                    color = Motion::mix(color, QColor(255, 255, 255), 0.5 * (1.0 - d) * a);
            }
        }
        for (int row = 0; row < rows; ++row)
            p.fillRect(QRect(col * Pitch, row * Pitch, Cell, cellH), color);
    }
}
