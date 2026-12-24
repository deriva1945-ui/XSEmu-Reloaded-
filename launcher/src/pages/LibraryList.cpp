#include "LibraryList.h"

#include "core/Language.h"
#include "widgets/Button.h"
#include "widgets/CoverThumb.h"
#include "widgets/Motion.h"
#include "widgets/PlayRail.h"
#include "widgets/Text.h"
#include "widgets/Trama.h"

#include <QBoxLayout>
#include <QKeyEvent>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>

namespace {

constexpr int kCoverW = 40;
constexpr int kCoverH = 52;
constexpr int kRowPad = 10;

QColor pendingCell()
{
    const Palette& c = Theme::instance().palette();
    return Theme::instance().isDark() ? QColor(0x33, 0x33, 0x33) : c.borderStrong;
}

}

// ---------------------------------------------------------------------------------------------- row

LibraryRow::LibraryRow(const QString& titleId, QWidget* parent)
    : QAbstractButton(parent)
    , m_titleId(titleId)
    , m_hover(new Tween(this, Motion::Fast))
{
    setObjectName(QStringLiteral("libraryRow-") + titleId);
    setCheckable(true);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
}

void LibraryRow::setTitle(const QString& title)
{
    setText(title);
    updateNames();
    update();
}

void LibraryRow::setArt(const QPixmap& art)
{
    m_art = art;
    update();
}

void LibraryRow::setReadiness(const QList<PlayRail::State>& cells, const QString& summary, Theme::Tone tone)
{
    m_cells = cells;
    m_summary = summary;
    m_tone = tone;
    updateNames();
    update();
}

void LibraryRow::setCompact(bool compact)
{
    if (compact == m_compact)
        return;
    m_compact = compact;
    updateNames();
    updateGeometry();
    update();
}

void LibraryRow::updateNames()
{
    const QString all = m_summary.isEmpty() ? text() : QStringLiteral("%1 \u00B7 %2").arg(text(), m_summary);
    setAccessibleName(all);
    setToolTip(m_compact ? all : QString());
}

QSize LibraryRow::sizeHint() const
{
    return {m_compact ? CompactWidth : 240, kCoverH + 2 * kRowPad + 2};
}

void LibraryRow::enterEvent(QEnterEvent* e)
{
    m_hover->to(1);
    QAbstractButton::enterEvent(e);
}

void LibraryRow::leaveEvent(QEvent* e)
{
    m_hover->to(0);
    QAbstractButton::leaveEvent(e);
}

void LibraryRow::mouseDoubleClickEvent(QMouseEvent* e)
{
    QAbstractButton::mouseDoubleClickEvent(e);
    emit doubleClicked();
}

void LibraryRow::keyPressEvent(QKeyEvent* e)
{
    // Enter plays, as a double click does; the arrows walk the list
    if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) {
        emit doubleClicked();
        return;
    }
    if (e->key() == Qt::Key_Up || e->key() == Qt::Key_Down) {
        focusNextPrevChild(e->key() == Qt::Key_Down);
        return;
    }
    QAbstractButton::keyPressEvent(e);
}

void LibraryRow::paintEvent(QPaintEvent*)
{
    const Palette& c = Theme::instance().palette();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    // the chosen row: the raised fill and a hairline (the mock-up's ".c-juego.sel")
    if (isChecked()) {
        p.setPen(QPen(c.border, 1));
        p.setBrush(c.raised);
        p.drawRoundedRect(r, 8, 8);
    } else if (m_hover->value() > 0.001) {
        p.setPen(Qt::NoPen);
        p.setBrush(Theme::withAlpha(c.hover, m_hover->value()));
        p.drawRoundedRect(r, 8, 8);
    }
    if (hasFocus()) {
        p.setPen(Theme::focusPen());
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(r, 8, 8);
    }
    const qreal coverX = m_compact ? (width() - kCoverW) / 2.0 : 12;
    const QRectF cover(coverX, (height() - kCoverH) / 2.0, kCoverW, kCoverH);
    CoverThumb::paint(p, cover, m_art, text(), 4);
    if (m_compact) {
        // the one word as a cell under the cover's corner: the rail's state at a glance
        if (!m_cells.isEmpty()) {
            const bool allDone = std::all_of(m_cells.cbegin(), m_cells.cend(), [](PlayRail::State s) { return s == PlayRail::State::Done; });
            p.fillRect(QRectF(cover.right() - 3, cover.bottom() - 3, 7, 7), allDone ? c.success : c.warning);
        }
        return;
    }
    const qreal x = cover.right() + 12;
    const qreal w = width() - x - 12;
    QFont title = Theme::font(14, 600);
    p.setFont(title);
    p.setPen(c.text);
    const QFontMetrics tm(title);
    const qreal titleTop = height() / 2.0 - tm.height() - 1;
    p.drawText(QRectF(x, titleTop, w, tm.height()), Qt::AlignLeft | Qt::AlignVCenter, tm.elidedText(text(), Qt::ElideRight, int(w)));
    // the five cells, then the word
    const qreal cellsTop = height() / 2.0 + 5;
    qreal cx = x;
    for (PlayRail::State s : std::as_const(m_cells)) {
        const QColor fill = s == PlayRail::State::Done ? c.success : s == PlayRail::State::Partial ? c.warning : pendingCell();
        p.fillRect(QRectF(cx, cellsTop + 3, 7, 7), fill);
        cx += 10;
    }
    if (!m_summary.isEmpty()) {
        QFont small = Theme::font(12, 400);
        p.setFont(small);
        const QFontMetrics sm(small);
        const qreal sx = cx + (m_cells.isEmpty() ? 0 : 3);
        p.setPen(m_tone == Theme::Tone::Neutral ? c.text2 : Theme::toneColor(m_tone));
        p.drawText(QRectF(sx, cellsTop, x + w - sx, 13), Qt::AlignLeft | Qt::AlignVCenter, sm.elidedText(m_summary, Qt::ElideRight, int(x + w - sx)));
    }
}

// --------------------------------------------------------------------------------------------- card

class LibraryCard::Band : public QWidget {
public:
    Band()
    {
        setFixedHeight(172);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setAttribute(Qt::WA_TransparentForMouseEvents);
    }
    void set(const QPixmap& art)
    {
        m_art = art;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        // the card's top corners: its radius less its hairline
        QPainterPath clip;
        clip.addRoundedRect(QRectF(rect()).adjusted(0, 0, 0, 12), Metrics::RadiusLg - 1, Metrics::RadiusLg - 1);
        p.setClipPath(clip);
        p.drawPixmap(0, 0, CoverThumb::fitted(m_art, size(), devicePixelRatioF(), 0.42));
    }

private:
    QPixmap m_art;
};

LibraryCard::LibraryCard(QWidget* parent)
    : QWidget(parent)
    , m_band(new Band)
    , m_cover(new CoverThumb(QSize(64, 96)))
    , m_title(new Label({}, Label::Style::Poster))
    , m_meta(new Label({}, Label::Style::Body, Theme::Role::Text2))
    , m_rail(new PlayRail)
    , m_play(new Button(XT("Play"), Button::Variant::Primary, Button::Size::Large, QStringLiteral("play-bold")))
    , m_details(new Button(XT("Details"), Button::Variant::Secondary, Button::Size::Large))
    , m_railRow(new QBoxLayout(QBoxLayout::LeftToRight))
    , m_buttons(new QBoxLayout(QBoxLayout::TopToBottom))
{
    setObjectName(QStringLiteral("libraryCard"));
    m_rail->setObjectName(QStringLiteral("libraryCardRail"));
    m_play->setObjectName(QStringLiteral("libraryCardPlay"));
    m_details->setObjectName(QStringLiteral("libraryCardDetails"));
    m_title->setObjectName(QStringLiteral("libraryCardTitle"));
    m_title->setWordWrap(true);
    m_meta->setWordWrap(true);
    auto* v = new QVBoxLayout(this);
    v->setContentsMargins(1, 1, 1, 1);
    v->setSpacing(0);
    v->addWidget(m_band);
    m_band->hide();
    m_cover->hide();
    auto* body = new QVBoxLayout;
    body->setContentsMargins(28, 22, 28, 24);
    body->setSpacing(0);
    auto* head = new QHBoxLayout;
    head->setSpacing(18);
    head->addWidget(m_cover, 0, Qt::AlignVCenter);
    auto* names = new QVBoxLayout;
    names->setSpacing(4);
    names->addStretch(1);
    names->addWidget(m_title);
    names->addWidget(m_meta);
    names->addStretch(1);
    head->addLayout(names, 1);
    body->addLayout(head);
    body->addSpacing(26);
    auto* before = new Label(XT("Before you play"), Label::Style::RailTitle);
    body->addWidget(before);
    body->addSpacing(6);
    body->addWidget(new TramaStrip);
    body->addSpacing(16);
    m_railRow->setSpacing(16);
    m_railRow->addWidget(m_rail, 1);
    m_buttons->setSpacing(8);
    m_buttons->addWidget(m_play);
    m_buttons->addWidget(m_details);
    m_buttons->addStretch(1);
    m_railRow->addLayout(m_buttons);
    body->addLayout(m_railRow);
    v->addLayout(body);
    v->addStretch(1);
    m_play->setFixedHeight(48);
    m_details->setFixedHeight(48);
    // one pair of buttons, one width: the longer word's
    const int wide = qMax(m_play->sizeHint().width(), m_details->sizeHint().width());
    m_play->setMinimumWidth(wide);
    m_details->setMinimumWidth(wide);
    connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
}

void LibraryCard::setGame(const QString& title, const QString& meta, const QPixmap& hero, const QPixmap& grid)
{
    m_title->setText(title);
    m_meta->setText(meta);
    m_meta->setVisible(!meta.isEmpty());
    // the banner across the card; a game without one has its cover beside the title instead
    m_band->set(hero);
    m_band->setVisible(!hero.isNull());
    m_cover->setCover(grid, title);
    m_cover->setVisible(hero.isNull());
}

void LibraryCard::setReadiness(const PlayReadiness::Result& r)
{
    m_rail->setNodes(r.nodes);
    m_rail->setNote(r.note, r.noteAction);
}

void LibraryCard::resizeEvent(QResizeEvent* e)
{
    QWidget::resizeEvent(e);
    m_band->setFixedHeight(qBound(120, width() * 31 / 96, 260)); // the banners' own 96:31
    // Play at the rail's end while the five nodes keep 96 px each; under the rail, side by side, when
    // the card is narrower
    const int body = width() - 2 - 56;
    const int buttons = qMax(m_play->sizeHint().width(), m_details->sizeHint().width());
    const bool beside = body - buttons - 16 >= 5 * 96;
    const QBoxLayout::Direction rowDir = beside ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom;
    if (m_railRow->direction() != rowDir) {
        m_railRow->setDirection(rowDir);
        m_buttons->setDirection(beside ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
        // the stretch goes to the other end: under the buttons beside the rail, before them under it
        while (QLayoutItem* item = m_buttons->takeAt(0))
            delete item; // the widget items and the stretch; the buttons stay children of the card
        if (!beside)
            m_buttons->addStretch(1);
        m_buttons->addWidget(m_play);
        m_buttons->addWidget(m_details);
        if (beside)
            m_buttons->addStretch(1);
    }
}

void LibraryCard::paintEvent(QPaintEvent*)
{
    const Palette& c = Theme::instance().palette();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(c.border, 1));
    p.setBrush(c.surface);
    p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), Metrics::RadiusLg, Metrics::RadiusLg);
}
