#include "PlayRail.h"

#include "Text.h"

#include <QGridLayout>
#include <QPainter>
#include <QPainterPath>

namespace {
constexpr int kMark = 24;
}

// The square on the line: 3 px corners, a check inside when done, cells filled to the fraction when partial.
class PlayRail::Mark : public QWidget {
public:
    Mark(State state, double fraction, QWidget* parent)
        : QWidget(parent)
        , m_state(state)
        , m_fraction(fraction)
    {
        setFixedSize(kMark, kMark);
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r(0.5, 0.5, kMark - 1, kMark - 1);
        const QColor ok = Theme::color(Theme::Role::Success);
        const QColor warn = Theme::color(Theme::Role::Warning);
        if (m_state == State::Done) {
            p.setPen(Qt::NoPen);
            p.setBrush(ok);
            p.drawRoundedRect(r, 3, 3);
            QPen check(Theme::color(Theme::Role::Bg), 2.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
            p.setPen(check);
            p.drawPolyline(QPolygonF{QPointF(6.5, 12.5), QPointF(10.5, 16.5), QPointF(17.5, 8)});
            return;
        }
        p.setPen(QPen(Theme::color(Theme::Role::BorderStrong), 1));
        p.setBrush(Theme::color(Theme::Role::Surface));
        p.drawRoundedRect(r, 3, 3);
        if (m_state == State::Partial) {
            // 3 px cells on a 4 px pitch, filled from the left up to the fraction
            p.setPen(Qt::NoPen);
            const int cells = 5;
            const int filled = qBound(0, int(m_fraction * cells + 0.5), cells);
            for (int row = 0; row < 5; ++row) {
                for (int col = 0; col < cells; ++col) {
                    p.setBrush(col < filled ? warn : Theme::color(Theme::Role::Border));
                    p.drawRect(QRectF(3 + col * 4, 3 + row * 4, 3, 3));
                }
            }
        }
    }

private:
    State m_state;
    double m_fraction;
};

PlayRail::PlayRail(QWidget* parent)
    : QWidget(parent)
    , m_grid(new QGridLayout(this))
{
    setObjectName(QStringLiteral("playRail"));
    m_grid->setContentsMargins(0, 0, 0, 0);
    m_grid->setHorizontalSpacing(16);
    m_grid->setVerticalSpacing(8);
    connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
}

void PlayRail::setNodes(const QList<Node>& nodes)
{
    for (QWidget* w : std::as_const(m_marks))
        delete w;
    for (Label* l : std::as_const(m_titles))
        delete l;
    for (Label* l : std::as_const(m_details))
        delete l;
    m_marks.clear();
    m_titles.clear();
    m_details.clear();
    m_nodes = nodes;
    for (int i = 0; i < nodes.size(); ++i) {
        const Node& n = nodes.at(i);
        auto* mark = new Mark(n.state, n.fraction, this);
        auto* title = new Label(n.title, Label::Style::SmallStrong, Theme::Role::Text);
        auto* detail = new Label(n.detail, Label::Style::Caption, Theme::Role::Text2);
        title->setWordWrap(true);
        detail->setWordWrap(true);
        detail->setToolTip(n.detail);
        m_grid->addWidget(mark, 0, i, Qt::AlignLeft | Qt::AlignTop);
        m_grid->addWidget(title, 1, i, Qt::AlignTop);
        m_grid->addWidget(detail, 2, i, Qt::AlignTop);
        m_grid->setColumnStretch(i, 1);
        m_marks << mark;
        m_titles << title;
        m_details << detail;
    }
    m_grid->setRowStretch(3, 1);
    update();
}

// the line between the squares: cells of 3 px on a 4 px pitch, green between two done steps, grey after
void PlayRail::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setPen(Qt::NoPen);
    for (int i = 0; i + 1 < m_marks.size(); ++i) {
        const QRect a = m_marks.at(i)->geometry();
        const QRect b = m_marks.at(i + 1)->geometry();
        const bool done = m_nodes.at(i).state == State::Done && m_nodes.at(i + 1).state == State::Done;
        p.setBrush(done ? Theme::color(Theme::Role::Success) : Theme::color(Theme::Role::BorderStrong));
        const int y = a.center().y() - 1;
        for (int x = a.right() + 5; x + 3 <= b.left() - 4; x += 4)
            p.drawRect(x, y, 3, 3);
    }
}
