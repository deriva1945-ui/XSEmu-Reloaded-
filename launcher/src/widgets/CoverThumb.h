#pragma once

#include <QPixmap>
#include <QWidget>

class QPainter;

// A small cover (Game details 64×96, first-launch scan results 44×66, dialogs 24×36): the cover art
// cropped to fill, or the no-art fallback, a flat tile in a tone of the title's with its
// initials in the middle.
//   auto* thumb = new CoverThumb(QSize(44, 66));
//   thumb->setCover(QPixmap(artPath), game.title());
class CoverThumb : public QWidget {
    Q_OBJECT
public:
    explicit CoverThumb(QSize size, QWidget* parent = nullptr);
    void setCover(const QPixmap& art, const QString& title);
    void setThumbSize(QSize size);

    QSize sizeHint() const override { return m_size; }

    // "Signal Garden" -> "SG": the first letter of the first two words.
    static QString initials(const QString& title);
    // art scaled once with the smooth filter and cropped to fill size, kept in the pixmap cache:
    // sharp at any size. focusY: which part stays when the height is cropped (0 top, 1 bottom).
    static QPixmap fitted(const QPixmap& art, QSize size, qreal dpr, qreal focusY = 0.5);
    // Paint art (cropped to fill) or the fallback into rect.
    static void paint(QPainter& p, const QRectF& rect, const QPixmap& art, const QString& title, qreal radius);

protected:
    void paintEvent(QPaintEvent*) override;

private:
    QSize m_size;
    QPixmap m_art;
    QString m_title;
};
