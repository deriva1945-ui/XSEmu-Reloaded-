#include "CoverThumb.h"

#include "theme/Theme.h"

#include <QPainter>
#include <QPainterPath>
#include <QPixmapCache>

#include <algorithm>
#include <iterator>

namespace {

// the flat tile of a game or runner without art: a dark tone, the same for the same title
QColor tileColor(const QString& title)
{
    static const QColor tones[] = {
        QColor(0x6B, 0x1D, 0x26), QColor(0x6E, 0x42, 0x1F), QColor(0x1B, 0x5A, 0x55),
        QColor(0x3E, 0x3F, 0x47), QColor(0x24, 0x44, 0x63), QColor(0x4A, 0x2F, 0x5E),
    };
    return tones[qHash(title) % std::size(tones)];
}

}

CoverThumb::CoverThumb(QSize size, QWidget* parent)
    : QWidget(parent)
    , m_size(size)
{
    setFixedSize(size);
    connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
}

void CoverThumb::setThumbSize(QSize size)
{
    if (size == m_size)
        return;
    m_size = size;
    setFixedSize(size);
    updateGeometry();
    update();
}

QPixmap CoverThumb::fitted(const QPixmap& art, QSize size, qreal dpr, qreal focusY)
{
    const QSize px = (QSizeF(size) * dpr).toSize();
    if (art.isNull() || px.isEmpty())
        return {};
    const QString key = QStringLiteral("fit-%1-%2x%3-%4-%5").arg(art.cacheKey()).arg(px.width()).arg(px.height()).arg(dpr).arg(focusY);
    QPixmap out;
    if (QPixmapCache::find(key, &out))
        return out;
    const QPixmap scaled = art.scaled(px, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    out = scaled.copy((scaled.width() - px.width()) / 2, int((scaled.height() - px.height()) * focusY), px.width(), px.height());
    out.setDevicePixelRatio(dpr);
    QPixmapCache::insert(key, out);
    return out;
}

void CoverThumb::setCover(const QPixmap& art, const QString& title)
{
    m_art = art;
    m_title = title;
    setAccessibleName(title);
    update();
}

QString CoverThumb::initials(const QString& title)
{
    QString out;
    for (const QString& word : title.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
        // "larp (Community)" -> "LC": a word's first letter, past any bracket
        const auto c = std::find_if(word.cbegin(), word.cend(), [](QChar ch) { return ch.isLetterOrNumber(); });
        if (c == word.cend())
            continue;
        out += c->toUpper();
        if (out.size() == 2)
            break;
    }
    return out;
}

void CoverThumb::paint(QPainter& p, const QRectF& rect, const QPixmap& art, const QString& title, qreal radius)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    QPainterPath clip;
    clip.addRoundedRect(rect, radius, radius);
    if (!art.isNull()) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0x22, 0x22, 0x22));
        p.drawPath(clip);
        p.setClipPath(clip);
        const qreal dpr = p.device() ? p.device()->devicePixelRatioF() : 1;
        p.drawPixmap(rect, fitted(art, rect.size().toSize(), dpr), QRectF(QPointF(), rect.size().toSize() * dpr));
        p.setClipping(false);
        p.setPen(QPen(QColor(0, 0, 0, 0x0F), 1));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(rect.adjusted(-0.5, -0.5, 0.5, 0.5), radius + 0.5, radius + 0.5);
        p.restore();
        return;
    }
    const bool plain = Theme::instance().highContrast();
    p.fillPath(clip, plain ? Theme::color(Theme::Role::Sunken) : tileColor(title));
    if (plain) {
        p.setPen(QPen(Theme::color(Theme::Role::Border), 1));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(rect.adjusted(0.5, 0.5, -0.5, -0.5), radius - 0.5, radius - 0.5);
    }
    const int px = qMax(8, int(rect.width() * 0.4 + 0.5));
    p.setFont(Theme::display(px, 700));
    p.setPen(plain ? Theme::color(Theme::Role::Text) : QColor(255, 255, 255, 0xE6));
    p.drawText(rect, Qt::AlignCenter, initials(title));
    p.restore();
}

void CoverThumb::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    const qreal radius = m_size.width() >= 90 ? 8 : m_size.width() >= 40 ? 6 : 3;
    paint(p, QRectF(rect()), m_art, m_title, radius);
}
