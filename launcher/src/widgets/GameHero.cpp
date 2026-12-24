#include "GameHero.h"

#include "CoverThumb.h"
#include "Text.h"
#include "theme/Theme.h"

#include <QHBoxLayout>
#include <QVBoxLayout>

GameHero::GameHero(QSize cover, QWidget* parent)
    : QWidget(parent)
    , m_coverSize(cover)
    , m_cover(new CoverThumb(cover))
    , m_name(new Label({}, Label::Style::Title))
    , m_line(new Label({}, Label::Style::Small, Theme::Role::Text2))
    , m_extra(new QHBoxLayout)
    , m_actions(new QHBoxLayout)
{
    const auto nameFont = [this] { m_name->setFont(Theme::font(17, 600, -0.012)); };
    nameFont();
    connect(&Theme::instance(), &Theme::changed, this, nameFont);
    auto* h = new QHBoxLayout(this);
    h->setContentsMargins(20, 20, 20, 20);
    h->setSpacing(16);
    h->addWidget(m_cover, 0, Qt::AlignVCenter);
    auto* text = new QVBoxLayout;
    text->setSpacing(6);
    text->addStretch(1);
    // a long display name wraps instead of imposing its whole width on the row: the hero sits in a
    // page whose horizontal scrollbar is off, and its actions must stay inside the window
    m_name->setWordWrap(true);
    text->addWidget(m_name);
    m_line->setWordWrap(true);
    text->addWidget(m_line);
    m_extra->setContentsMargins(0, 4, 0, 0);
    m_extra->setSpacing(8);
    text->addLayout(m_extra);
    text->addStretch(1);
    h->addLayout(text, 1);
    m_actions->setSpacing(8);
    h->addLayout(m_actions);
    m_cover->hide();
    m_name->hide();
    m_line->hide();
}

void GameHero::setGame(const QString& name, const QPixmap& cover, const QPixmap& art)
{
    m_name->setText(name);
    m_name->setVisible(!name.isEmpty());
    m_cover->setVisible(!name.isEmpty());
    m_art = cover;
    m_banner = art;
    layoutArt();
    m_line->setStyle(name.isEmpty() ? Label::Style::BodyMedium : Label::Style::Small);
    m_line->setRole(name.isEmpty() ? Theme::Role::Text : Theme::Role::Text2);
}

void GameHero::resizeEvent(QResizeEvent* e)
{
    QWidget::resizeEvent(e);
    layoutArt();
}

// the whole banner, sharp, at the row's left; the cover where the banner would crowd the name
void GameHero::layoutArt()
{
    const QSize wide(m_coverSize.height() * 31 / 10, m_coverSize.height());
    const bool banner = !m_banner.isNull() && width() >= wide.width() + 460;
    m_cover->setThumbSize(banner ? wide : m_coverSize);
    m_cover->setCover(banner ? m_banner : m_art, m_name->text());
}

void GameHero::setLine(const QString& text)
{
    m_line->setText(text);
    m_line->setVisible(!text.isEmpty());
}

void GameHero::addAction(QWidget* w)
{
    m_actions->addWidget(w, 0, Qt::AlignVCenter);
}
