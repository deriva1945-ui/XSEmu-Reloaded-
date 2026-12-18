#include "Trama.h"

#include "theme/Theme.h"

#include <QPainter>
#include <QtMath>

namespace Trama {

namespace {

constexpr int Bayer[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};

double clamp01(double v) { return qBound(0.0, v, 1.0); }

double value(const Field& f, double u, double v, double aspect, double h)
{
    switch (f.mode) {
    case Mode::Fill: return 1;
    case Mode::Left: return 1 - u * f.k;
    case Mode::Diagonal: return 0.08 + 0.9 * clamp01(1 - (u * 0.55 + v * 0.75));
    case Mode::Radial: return 0.08 + 0.9 * clamp01(1 - std::hypot((u - f.cx) * aspect, v - f.cy) * 1.5);
    case Mode::Sun: {
        const double base = clamp01((u - 0.42) / 0.58);
        if (std::hypot((u - 0.76) * aspect, v - 0.42) < 0.24)
            return 0.2 + 0.8 * base + 0.25;
        if (v > 0.66)
            return base * ((int(v * h / 12) % 2) ? 0.85 : 0.35);
        return base * 0.42;
    }
    }
    return 0;
}

}

void paint(QPainter& p, const QRectF& area, const Field& f)
{
    if (area.width() < 1 || area.height() < 1)
        return;
    if (Theme::instance().highContrast()) {
        // high contrast: no cells, the field's main colour as a block (a strip, a mark, a knob)
        if (f.mode == Mode::Fill || f.mode == Mode::Left)
            p.fillRect(f.mode == Mode::Left ? QRectF(area.x(), area.y(), area.width() * qMin(1.0, 0.8 / f.k), area.height()) : area, f.a);
        else
            p.fillRect(area, f.b.isValid() ? f.b : f.a);
        return;
    }
    const int w = int(area.width());
    const int h = int(area.height());
    const int cols = qMax(1, (w + 1) / Pitch);
    const int rows = qMax(1, (h + 1) / Pitch);
    const double tall = rows == 1 ? h : Cell;
    const double aspect = double(w) / qMax(1, h);
    for (int y = 0; y < rows; ++y) {
        for (int x = 0; x < cols; ++x) {
            const double u = cols > 1 ? double(x) / (cols - 1) : 0;
            const double v = rows > 1 ? double(y) / (rows - 1) : 0;
            const double val = value(f, u, v, aspect, h);
            if (val <= 0)
                continue;
            const double threshold = (Bayer[(y % 4) * 4 + (x % 4)] + 0.5) / 16.0;
            const QColor* c = val > threshold ? &f.a : (f.b.isValid() && val * 3 > threshold ? &f.b : nullptr);
            if (!c)
                continue;
            p.fillRect(QRectF(area.x() + x * Pitch, area.y() + y * Pitch, Cell, tall), *c);
        }
    }
}

Field coverField(const QString& title)
{
    // the mock-up's pairs: the accent on wine, sand on rust, teal on copper, steel on graphite
    static const QColor pairs[][2] = {
        {QColor(0xE0, 0x2F, 0x3B), QColor(0x3A, 0x10, 0x16)},
        {QColor(0xE3, 0xB6, 0x6B), QColor(0x5C, 0x34, 0x18)},
        {QColor(0x2F, 0xB3, 0xA6), QColor(0x6E, 0x35, 0x19)},
        {QColor(0x8A, 0x8A, 0x90), QColor(0x2A, 0x2A, 0x2E)},
        {QColor(0xD9, 0xD3, 0xC4), QColor(0x24, 0x38, 0x4E)},
    };
    const uint seed = qHash(title);
    Field f;
    const auto& pair = pairs[seed % 5];
    f.a = pair[0];
    f.b = pair[1];
    switch ((seed / 5) % 3) {
    case 0: f.mode = Mode::Radial; f.cx = 0.25 + 0.5 * ((seed / 15) % 3) / 2.0; f.cy = 0.35; break;
    case 1: f.mode = Mode::Diagonal; break;
    default: f.mode = Mode::Radial; f.cx = 0.3; f.cy = 1.0; break;
    }
    return f;
}

}

TramaStrip::TramaStrip(QWidget* parent)
    : QWidget(parent)
{
    setFixedHeight(7);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
}

void TramaStrip::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    Trama::paint(p, QRectF(rect()), Trama::Mode::Left, Theme::color(Theme::Role::Accent));
}
