#include "TvMode.h"

#include "app/Services.h"
#include "core/GamepadInput.h"
#include "core/Language.h"
#include "theme/Theme.h"
#include "widgets/CoverTile.h"
#include "widgets/Text.h"

#include <QGridLayout>
#include <QKeyEvent>
#include <QPainter>
#include <QScrollArea>
#include <QScrollBar>
#include <QVBoxLayout>

TvMode::TvMode(Services& services, QWidget* parent)
    : QWidget(parent)
    , m_s(services)
    , m_pad(new GamepadInput(this))
    , m_heading(new Label(XT("TV mode"), Label::Style::Display))
    , m_name(new Label({}, Label::Style::SectionTitle, Theme::Role::Text2))
    , m_gridHost(new QWidget)
    , m_grid(new QGridLayout(m_gridHost))
{
    setAccessibleName(XT("TV mode"));
    setFocusPolicy(Qt::StrongFocus);
    auto* v = new QVBoxLayout(this);
    v->setContentsMargins(64, 48, 64, 32);
    v->setSpacing(12);
    v->addWidget(m_heading);
    v->addWidget(m_name);
    auto* scroll = new QScrollArea;
    scroll->setObjectName(QStringLiteral("tvScroll"));
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setFocusPolicy(Qt::NoFocus);
    scroll->setStyleSheet(QStringLiteral("QScrollArea, QScrollArea > QWidget > QWidget { background: transparent; }"));
    m_grid->setContentsMargins(0, 8, 0, 8);
    m_grid->setHorizontalSpacing(24);
    m_grid->setVerticalSpacing(24);
    m_grid->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    scroll->setWidget(m_gridHost);
    v->addWidget(scroll, 1);
    auto* hint = new Label(XT("D-pad or arrows: move · A or Enter: play · B or Escape: leave TV mode"), Label::Style::Body, Theme::Role::Text2);
    v->addWidget(hint);

    connect(m_pad, &GamepadInput::pressed, this, [this](GamepadInput::Button button) {
        switch (button) {
        case GamepadInput::Left: move(-1, 0); break;
        case GamepadInput::Right: move(1, 0); break;
        case GamepadInput::Up: move(0, -1); break;
        case GamepadInput::Down: move(0, 1); break;
        case GamepadInput::A:
        case GamepadInput::Start: playCurrent(); break;
        case GamepadInput::B: hide(); emit closed(); break;
        default: break;
        }
    });
    connect(&m_s.library, &Library::gamesChanged, this, [this] {
        if (isVisible())
            rebuild();
    });
    connect(&m_s.covers, &CoverArtService::artChanged, this, [this] {
        if (isVisible())
            rebuild();
    });
}

void TvMode::open()
{
    rebuild();
    show();
    raise();
    setFocus(Qt::OtherFocusReason);
    if (m_pad->available())
        m_pad->start(60);
}

int TvMode::columns() const
{
    const int cell = CoverTile::ArtWidth + 2 * CoverTile::Ring + 24;
    return qMax(1, (width() - 128) / cell);
}

void TvMode::rebuild()
{
    const QString was = m_current < m_games.size() ? m_games.at(m_current).titleId() : QString();
    qDeleteAll(m_tiles);
    m_tiles.clear();
    m_games = m_s.library.games();
    std::sort(m_games.begin(), m_games.end(), [](const Game& a, const Game& b) { return a.title().localeAwareCompare(b.title()) < 0; });
    m_columns = columns();
    int keep = 0;
    for (int i = 0; i < m_games.size(); ++i) {
        const Game g = m_games.at(i);
        auto* tile = new CoverTile(CoverTile::Kind::NoArt, m_gridHost);
        tile->setTitle(g.title());
        tile->setAccessibleName(g.title());
        tile->setFocusPolicy(Qt::NoFocus);
        if (const QPixmap art = m_s.art(g.titleId(), CoverCache::Kind::Grid); !art.isNull())
            tile->setArt(art);
        connect(tile, &CoverTile::clicked, this, [this, i] { select(i); });
        connect(tile, &CoverTile::playClicked, this, [this, i] { select(i); playCurrent(); });
        connect(tile, &CoverTile::doubleClicked, this, [this, i] { select(i); playCurrent(); });
        m_grid->addWidget(tile, i / m_columns, i % m_columns);
        m_tiles << tile;
        if (g.titleId() == was)
            keep = i;
    }
    if (m_games.isEmpty())
        m_name->setText(XT("No games in the library yet. Add a game folder from the Library page."));
    select(keep);
}

void TvMode::select(int index)
{
    if (m_tiles.isEmpty()) {
        m_current = 0;
        return;
    }
    m_current = qBound(0, index, int(m_tiles.size()) - 1);
    for (int i = 0; i < m_tiles.size(); ++i)
        m_tiles.at(i)->setSelected(i == m_current);
    m_name->setText(m_games.at(m_current).title());
    if (auto* scroll = findChild<QScrollArea*>(QStringLiteral("tvScroll")))
        scroll->ensureWidgetVisible(m_tiles.at(m_current), 0, 40);
}

void TvMode::move(int dx, int dy)
{
    if (m_tiles.isEmpty())
        return;
    const int cols = qMax(1, m_columns);
    int next = m_current + dx + dy * cols;
    if (next < 0 || next >= m_tiles.size())
        next = dy != 0 ? m_current : qBound(0, next, int(m_tiles.size()) - 1);
    select(next);
}

void TvMode::playCurrent()
{
    if (m_current < 0 || m_current >= m_games.size())
        return;
    const Game game = m_games.at(m_current);
    hide();
    emit playRequested(game);
}

void TvMode::keyPressEvent(QKeyEvent* event)
{
    switch (event->key()) {
    case Qt::Key_Left: move(-1, 0); return;
    case Qt::Key_Right: move(1, 0); return;
    case Qt::Key_Up: move(0, -1); return;
    case Qt::Key_Down: move(0, 1); return;
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Space: playCurrent(); return;
    case Qt::Key_Escape: hide(); emit closed(); return;
    default: QWidget::keyPressEvent(event);
    }
}

void TvMode::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.fillRect(rect(), Theme::color(Theme::Role::Bg));
}

void TvMode::hideEvent(QHideEvent* event)
{
    m_pad->stop();
    QWidget::hideEvent(event);
}

void TvMode::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    if (isVisible() && columns() != m_columns)
        rebuild();
}
