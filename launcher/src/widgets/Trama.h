#pragma once

#include <QColor>
#include <QRectF>
#include <QWidget>

class QPainter;

// "Trama + Carril": the cells every decorative surface is made of, 3 px on a 4 px pitch with a 4x4
// Bayer threshold (the PixelBar's and Dither::paint's own grid). The fields are the mock-up's:
// Fill (a solid block of cells), Left (dense at the left, thinning to nothing: the strip under a
// title), Diagonal, Radial and Sun (the stand-in art of a game without a cover). The second tone is
// dithered too, so a field's edge breaks into cells. In high contrast the cells become solid colour.
//   Trama::paint(p, rect, Trama::Mode::Left, Theme::color(Theme::Role::Accent));
namespace Trama {

constexpr int Cell = 3;
constexpr int Pitch = 4;

enum class Mode { Fill, Left, Diagonal, Radial, Sun };

struct Field {
    Mode mode = Mode::Fill;
    QColor a;          // the cells over the threshold
    QColor b;          // the dithered second tone; invalid: none
    double cx = 0.5;   // Radial: the centre, 0..1
    double cy = 0.5;
    double k = 1.3;    // Left: how fast it thins (1 - u * k)
};

void paint(QPainter& p, const QRectF& area, const Field& field);
inline void paint(QPainter& p, const QRectF& area, Mode mode, const QColor& a, const QColor& b = {})
{
    paint(p, area, Field{mode, a, b});
}

// The stand-in art for a game without a cover, the same for the same title: one of the mock-up's
// fields in two tones picked from the title.
Field coverField(const QString& title);

}

// The red strip of cells under a section title (the mock-up's "izq" field, 7 px: two rows).
class TramaStrip : public QWidget {
    Q_OBJECT
public:
    explicit TramaStrip(QWidget* parent = nullptr);
    QSize sizeHint() const override { return {120, 7}; }
    QSize minimumSizeHint() const override { return {0, 7}; }

protected:
    void paintEvent(QPaintEvent*) override;
};
