#include "PlayRail.h"

#include "Button.h"
#include "Text.h"

#include <QEvent>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScopeGuard>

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
    void set(State state, double fraction)
    {
        m_state = state;
        m_fraction = fraction;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto ring = qScopeGuard([&] { // the keyboard focus ring, over whatever the square drew
            if (!hasFocus())
                return;
            p.setPen(Theme::focusPen());
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(QRectF(1, 1, kMark - 2, kMark - 2), 4, 4);
        });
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

// The amber note: a soft warning fill with a 4 px corner and a column of 3 px cells at its left edge.
class PlayRail::Note : public QWidget {
public:
    explicit Note(QWidget* parent)
        : QWidget(parent)
    {
        setObjectName(QStringLiteral("railNote"));
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QColor warn = Theme::color(Theme::Role::Warning);
        p.setPen(QPen(Theme::withAlpha(warn, 0.35), 1));
        p.setBrush(Theme::color(Theme::Role::WarningSoft));
        p.drawRoundedRect(QRectF(0.5, 0.5, width() - 1, height() - 1), 4, 4);
        p.setPen(Qt::NoPen);
        p.setBrush(warn);
        const int rows = qMax(1, (height() - 24 + 1) / 4);
        const int top = (height() - (rows * 4 - 1)) / 2;
        for (int row = 0; row < rows; ++row)
            for (int col = 0; col < 3; ++col)
                p.drawRect(12 + col * 4, top + row * 4, 3, 3);
    }
};

PlayRail::PlayRail(QWidget* parent)
    : QWidget(parent)
    , m_grid(new QGridLayout(this))
{
    setObjectName(QStringLiteral("playRail"));
    m_grid->setContentsMargins(0, 0, 0, 0);
    m_grid->setHorizontalSpacing(16);
    m_grid->setVerticalSpacing(8);
    m_note = new Note(this);
    auto* nh = new QHBoxLayout(m_note);
    nh->setContentsMargins(36, 10, 12, 10); // 12 + three cells (11 px) + 13 of air
    nh->setSpacing(16);
    m_noteText = new Label(QString(), Label::Style::Small, Theme::Role::Text);
    m_noteText->setObjectName(QStringLiteral("railNoteText"));
    m_noteText->setWordWrap(true);
    m_noteAction = new Button(QString(), Button::Variant::Link, Button::Size::Small);
    m_noteAction->setObjectName(QStringLiteral("railNoteAction"));
    nh->addWidget(m_noteText, 1);
    nh->addWidget(m_noteAction, 0, Qt::AlignVCenter);
    connect(m_noteAction, &Button::clicked, this, &PlayRail::noteActionClicked);
    m_note->hide();
    connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
}

void PlayRail::setNote(const QString& text, const QString& action)
{
    m_noteText->setText(text);
    m_noteAction->setText(action);
    m_noteAction->setVisible(!action.isEmpty());
    m_note->setVisible(!text.isEmpty());
    m_grid->removeWidget(m_note);
    m_grid->addWidget(m_note, 3, 0, 1, qMax(1, int(m_nodes.size())));
}

bool PlayRail::noteVisible() const
{
    return !m_note->isHidden();
}

bool PlayRail::eventFilter(QObject* watched, QEvent* event)
{
    int index = -1;
    for (int i = 0; i < m_marks.size() && index < 0; ++i) {
        if (watched == m_marks.at(i) || watched == m_titles.at(i) || watched == m_details.at(i))
            index = i;
    }
    if (index < 0)
        return QWidget::eventFilter(watched, event);
    if (event->type() == QEvent::MouseButtonRelease && static_cast<QMouseEvent*>(event)->button() == Qt::LeftButton) {
        emit nodeActivated(index);
        return true;
    }
    if (event->type() == QEvent::KeyPress && watched == m_marks.at(index)) {
        const int key = static_cast<QKeyEvent*>(event)->key();
        if (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Space) {
            emit nodeActivated(index);
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void PlayRail::setNodes(const QList<Node>& nodes)
{
    // the same steps with new states or words: the widgets stay, so a refresh (a shader scan, a runner
    // that changed) neither flickers nor drops the keyboard focus or the layout
    if (nodes.size() == m_marks.size()) {
        for (int i = 0; i < nodes.size(); ++i) {
            const Node& n = nodes.at(i);
            static_cast<Mark*>(m_marks.at(i))->set(n.state, n.fraction);
            m_marks.at(i)->setAccessibleName(n.title);
            m_titles.at(i)->setText(n.title);
            m_details.at(i)->setText(n.detail);
            m_details.at(i)->setToolTip(n.detail);
        }
        m_nodes = nodes;
        update();
        return;
    }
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
        for (QWidget* w : {static_cast<QWidget*>(mark), static_cast<QWidget*>(title), static_cast<QWidget*>(detail)}) {
            w->setCursor(Qt::PointingHandCursor);
            w->installEventFilter(this);
        }
        mark->setFocusPolicy(Qt::StrongFocus);
        mark->setAccessibleName(n.title);
        m_grid->addWidget(mark, 0, i, Qt::AlignLeft | Qt::AlignTop);
        m_grid->addWidget(title, 1, i, Qt::AlignTop);
        m_grid->addWidget(detail, 2, i, Qt::AlignTop);
        m_grid->setColumnStretch(i, 1);
        m_marks << mark;
        m_titles << title;
        m_details << detail;
    }
    m_grid->setRowStretch(4, 1);
    if (!m_note->isHidden())
        m_grid->addWidget(m_note, 3, 0, 1, qMax(1, int(nodes.size())));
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
