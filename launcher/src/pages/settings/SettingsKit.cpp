#include "SettingsKit.h"

#include "core/Language.h"

#include "widgets/Button.h"
#include "widgets/Icon.h"
#include "widgets/InfoNote.h"
#include "widgets/Motion.h"
#include "widgets/Shell.h"
#include "widgets/Text.h"

#include <QAbstractItemView>
#include <QDir>
#include <QEvent>
#include <QHash>
#include <QHBoxLayout>
#include <QPainter>
#include <QPainterPath>
#include <QResizeEvent>
#include <QTimer>
#include <QVBoxLayout>

namespace SettingsKit {

QString notInBuild()
{
    return XT("Not in this XSEmu Core build yet.");
}

Row::Row(const QString& label, const QString& help, QWidget* parent)
    : QWidget(parent)
    , m_row(new QHBoxLayout(this))
    , m_help(new Label(XTs(help), Label::Style::Small, Theme::Role::Text2))
    , m_why(new Label({}, Label::Style::Caption, Theme::Role::Text3))
{
    m_row->setContentsMargins(22, 12, 22, 12);
    m_row->setSpacing(24);
    m_row->addStrut(36); // 60 high at least with the margins, the mock-up's row (fila)
    auto* text = m_text = new QVBoxLayout;
    text->setSpacing(3);
    // XSEmu Reloaded: every row's words go through the language in use (Language.h)
    m_source = label;
    m_title = XTs(label);
    auto* title = new Label(m_title, Label::Style::Title);
    title->setWordWrap(true);
    text->addWidget(title);
    m_help->setWordWrap(true);
    m_help->setVisible(!help.isEmpty());
    text->addWidget(m_help);
    m_why->setWordWrap(true);
    m_why->hide();
    text->addWidget(m_why);
    m_row->addLayout(text, 1);
    m_controls = new QHBoxLayout;
    m_controls->setContentsMargins(0, 0, 0, 0);
    m_controls->setSpacing(12);
    m_row->addLayout(m_controls);
}

// The words keep at least 260 px beside the controls; narrower (a long language at the smallest
// window), the controls go under them, so no text is squeezed into a tall column or cut short.
void Row::fit(int width)
{
    const int controls = m_controls->sizeHint().width();
    const QMargins m = m_row->contentsMargins();
    // 32 px of slack before they come back beside: a scroll bar that comes and goes with the row's
    // height must not flip it back and forth
    const int words = width - m.left() - m.right() - controls - 24;
    const bool under = m_controls->count() > 0 && words < (m_row->direction() == QBoxLayout::TopToBottom ? 292 : 260);
    const QBoxLayout::Direction want = under ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight;
    if (m_row->direction() == want)
        return;
    m_row->setDirection(want);
    m_row->setSpacing(under ? 10 : 24);
    m_row->setAlignment(m_controls, under ? Qt::AlignLeft : Qt::Alignment());
    updateGeometry();
}

void Row::resizeEvent(QResizeEvent* e)
{
    QWidget::resizeEvent(e);
    fit(width());
}

void Row::addControl(QWidget* w)
{
    // XSEmu Reloaded: a control with no name of its own is named by its row, for screen readers
    if (w->accessibleName().isEmpty())
        w->setAccessibleName(m_title);
    if (w->accessibleDescription().isEmpty() && !m_help->text().isEmpty())
        w->setAccessibleDescription(m_help->text());
    m_controls->addWidget(w, 0, Qt::AlignVCenter);
    if (width() > 0)
        fit(width());
}

void Row::setHelp(const QString& help)
{
    m_help->setText(XTs(help));
    m_help->setVisible(!help.isEmpty());
}

void Row::setUnavailable(const QString& why)
{
    for (int i = 0; i < m_controls->count(); ++i) {
        if (QWidget* w = m_controls->itemAt(i)->widget())
            w->setEnabled(false);
    }
    m_unavailable = true;
    m_why->setText(why);
    m_why->show();
}

void Row::setAvailable()
{
    for (int i = 0; i < m_controls->count(); ++i) {
        if (QWidget* w = m_controls->itemAt(i)->widget())
            w->setEnabled(true);
    }
    m_unavailable = false;
    m_why->hide();
}

void Row::setBorder(bool on)
{
    m_border = on;
    update();
}

void Row::setChanged(bool changed)
{
    m_mark = changed ? Mark::Changed : Mark::AsItComes;
    if (changed && !m_reset) {
        auto* reset = new Button(XT("Reset"), Button::Variant::Link, Button::Size::Tiny, QStringLiteral("refresh"));
        reset->setObjectName(QStringLiteral("settingReset"));
        reset->setAccessibleName(XT("Reset") + QStringLiteral(": ") + m_title);
        connect(reset, &Button::clicked, this, &Row::resetRequested);
        m_text->addWidget(reset, 0, Qt::AlignLeft);
        m_reset = reset;
    }
    if (m_reset)
        m_reset->setVisible(changed);
    update();
}

void Row::flash()
{
    m_flash = true;
    update();
    QTimer::singleShot(1000, this, [this] {
        m_flash = false;
        update();
    });
}

void Row::paintEvent(QPaintEvent*)
{
    if (m_flash) {
        QPainter p(this);
        p.fillRect(rect(), Theme::withAlpha(Theme::color(Theme::Role::Accent), 0.16));
    }
    if (m_mark != Mark::None) {
        QPainter p(this);
        paintMark(p, QPointF(11, m_row->contentsMargins().top() + 9), m_mark == Mark::Changed);
    }
    // a hairline above every row but the first in its panel
    QLayout* l = parentWidget() ? parentWidget()->layout() : nullptr;
    if (!m_border || !l || l->indexOf(this) <= 0)
        return;
    QPainter p(this);
    p.fillRect(QRect(0, 0, width(), 1), Theme::color(Theme::Role::Divider));
}

namespace {

// Anything that is not a row, padded like one and ruled off from the row above it.
class Block : public QWidget {
public:
    explicit Block(QWidget* w, int spacingBefore)
    {
        auto* v = new QVBoxLayout(this);
        v->setContentsMargins(20, 14 + spacingBefore / 2, 20, 16);
        v->addWidget(w);
        connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QLayout* l = parentWidget() ? parentWidget()->layout() : nullptr;
        if (!l || l->indexOf(this) <= 0)
            return;
        QPainter p(this);
        p.fillRect(QRect(0, 0, width(), 1), Theme::color(Theme::Role::Divider));
    }
};

}

void Section::caps(const QString& text) const
{
    auto* shell = new Shell(XTs(text));
    shell->setCard(true);
    body->addWidget(shell);
    *group = shell->body();
}

QVBoxLayout* Section::panel() const
{
    if (!*group) {
        auto* shell = new Shell;
        shell->setCard(true);
        shell->setHeaderVisible(false);
        body->addWidget(shell);
        *group = shell->body();
    }
    return *group;
}

Row* Section::row(const QString& label, const QString& help, QWidget* control) const
{
    auto* r = new Row(label, help);
    if (control)
        r->addControl(control);
    panel()->addWidget(r);
    return r;
}

void Section::add(QWidget* w, int spacingBefore) const
{
    if (auto* note = qobject_cast<InfoNote*>(w); note && *group) {
        // a group's note reads as the shell's footer
        auto* shell = qobject_cast<Shell*>((*group)->parentWidget()->parentWidget());
        note->setPlain(true);
        shell->layout()->addWidget(note);
        return;
    }
    panel()->addWidget(new Block(w, spacingBefore));
}

void Section::finish() const
{
    body->addStretch(1);
}

QString sectionIcon(const QString& title)
{
    static const QHash<QString, QString> icons{
        {XT("Console"), QStringLiteral("gamepad")},     {XT("Network"), QStringLiteral("network-off")},
        {XT("Shaders"), QStringLiteral("bolt")},        {XT("Run profile"), QStringLiteral("chip")},
        {XT("Overlay"), QStringLiteral("overlay")},     {XT("Game folders"), QStringLiteral("folder")},
        {XT("Input"), QStringLiteral("keyboard")},      {XT("Graphics"), QStringLiteral("monitor")},
        {XT("Logs & crash reports"), QStringLiteral("file")}, {XT("Updates"), QStringLiteral("refresh")},
        {XT("About"), QStringLiteral("info")},          {XT("Saves"), QStringLiteral("save")},
        {XT("Linux"), QStringLiteral("runner")},         {XT("Language"), QStringLiteral("key")},
        {XT("While playing"), QStringLiteral("gamepad")}, {XT("Accessibility"), QStringLiteral("info")},
    };
    return icons.value(title);
}

namespace {

// The section's glyph on a raised 40 px tile, beside its title.
class HeadingTile : public QWidget {
public:
    explicit HeadingTile(QString icon)
        : m_icon(std::move(icon))
    {
        setFixedSize(40, 40);
        connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        const Palette& c = Theme::instance().palette();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(c.borderStrong, 1));
        p.setBrush(c.raised);
        p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 4, 4);
        Icon::paint(p, QRectF(rect()), m_icon, c.text, 20);
    }

private:
    QString m_icon;
};

}

void paintMark(QPainter& p, QPointF centre, bool changed)
{
    const Palette& c = Theme::instance().palette();
    p.save();
    p.setRenderHint(QPainter::Antialiasing, false);
    const QRect r(int(centre.x()) - 3, int(centre.y()) - 3, 7, 7);
    if (changed) {
        p.fillRect(r, c.accent);
    } else {
        p.setPen(QPen(c.borderStrong, 1));
        p.setBrush(Qt::NoBrush);
        p.drawRect(r.adjusted(0, 0, -1, -1));
    }
    p.restore();
}

QVBoxLayout* columnOf(QWidget* sectionPage)
{
    auto* column = sectionPage->findChild<QWidget*>(QStringLiteral("settingsColumn"));
    return column ? static_cast<QVBoxLayout*>(column->layout()) : nullptr;
}

Section makeSection(const QString& title, const QString& description)
{
    auto* page = new QWidget;
    auto* centre = new QHBoxLayout(page);
    centre->setContentsMargins(Metrics::PagePadding, Metrics::S12, Metrics::PagePadding, 64);
    auto* column = new QWidget;
    column->setObjectName(QStringLiteral("settingsColumn"));
    column->setMaximumWidth(760);
    column->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    centre->addStretch(1);
    centre->addWidget(column, 1000);
    centre->addStretch(1);
    auto* v = new QVBoxLayout(column);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(Metrics::S6);
    auto** group = new QVBoxLayout*(nullptr);
    QObject::connect(page, &QObject::destroyed, [group] { delete group; });
    if (title.isEmpty())
        return {page, v, group};
    auto* head = new QHBoxLayout;
    head->setContentsMargins(0, 0, 0, Metrics::S4);
    head->setSpacing(16);
    if (const QString icon = sectionIcon(title); !icon.isEmpty())
        head->addWidget(new HeadingTile(icon), 0, Qt::AlignTop);
    auto* text = new QVBoxLayout;
    text->setSpacing(4);
    text->addWidget(new Label(XTs(title), Label::Style::PageTitle)); // Bahnschrift, the mock-up's heading
    auto* d = new Label(XTs(description), Label::Style::Small, Theme::Role::Text2);
    d->setWordWrap(true);
    text->addWidget(d);
    head->addLayout(text, 1);
    v->addLayout(head);
    return {page, v, group};
}

void Dropdown::paintEvent(QPaintEvent*)
{
    const Palette& c = Theme::instance().palette();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (!isEnabled())
        p.setOpacity(Metrics::DisabledOpacity);
    const bool hover = underMouse() && isEnabled();
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    p.setPen(QPen(hasFocus() ? Theme::withAlpha(c.accent, 0.8) : hover ? Motion::mix(c.borderStrong, c.text3, 0.35) : c.borderStrong, 1));
    p.setBrush(hover ? c.raised : c.well);
    p.drawRoundedRect(r, 4, 4); // the mock-up's selector
    p.setFont(Theme::font(13));
    p.setPen(c.text);
    QRect text = rect().adjusted(12, 0, -30, 0);
    if (const QIcon icon = itemIcon(currentIndex()); !icon.isNull()) {
        const QSize s = iconSize();
        icon.paint(&p, QRect(QPoint(text.left(), (height() - s.height()) / 2), s));
        text.setLeft(text.left() + s.width() + 8);
    }
    p.drawText(text, Qt::AlignVCenter | Qt::AlignLeft, QFontMetrics(p.font()).elidedText(currentText(), Qt::ElideRight, text.width()));
    Icon::paint(p, QRectF(width() - 24, (height() - 12) / 2.0, 12, 12), QStringLiteral("chevron-down"), c.text2, 12);
}

bool Dropdown::event(QEvent* e)
{
    if (e->type() == QEvent::Enter || e->type() == QEvent::Leave)
        update();
    return QComboBox::event(e);
}

QComboBox* dropdown(const QList<QPair<QString, QVariant>>& items, const QVariant& current, int width)
{
    auto* c = new Dropdown;
    for (const auto& it : items)
        c->addItem(it.first, it.second);
    const int i = c->findData(current);
    c->setCurrentIndex(i >= 0 ? i : 0);
    c->setFixedSize(width, 34);
    c->setCursor(Qt::PointingHandCursor);
    // Long option labels (two same-named runners tell apart by their
    // description) ellipsize in the popup instead of running past it.
    c->view()->setTextElideMode(Qt::ElideRight);
    return c;
}

Label* status(const QString& text, Theme::Role role)
{
    auto* l = new Label(text, Label::Style::SmallMedium, role);
    l->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    return l;
}

namespace {

class KeyCap : public QWidget {
public:
    explicit KeyCap(QString key)
        : m_key(std::move(key))
    {
        const QFontMetrics fm(Theme::mono(11));
        setFixedSize(fm.horizontalAdvance(m_key) + 16, 24);
        connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -1.5);
        p.setPen(QPen(Theme::color(Theme::Role::BorderStrong), 1));
        p.setBrush(Theme::color(Theme::Role::Raised));
        p.drawRoundedRect(r.translated(0, 1), 6, 6);
        p.drawRoundedRect(r, 6, 6);
        p.setFont(Theme::mono(11));
        p.setPen(Theme::color(Theme::Role::Text));
        p.drawText(r, Qt::AlignCenter, m_key);
    }

private:
    QString m_key;
};

}

namespace {

class ShowWatcher : public QObject {
public:
    ShowWatcher(QWidget* w, std::function<void()> f)
        : QObject(w)
        , m_f(std::move(f))
    {
        w->installEventFilter(this);
    }

protected:
    bool eventFilter(QObject*, QEvent* e) override
    {
        if (e->type() == QEvent::Show)
            m_f();
        return false;
    }

private:
    std::function<void()> m_f;
};

}

void onShow(QWidget* w, std::function<void()> f)
{
    new ShowWatcher(w, std::move(f));
}

QWidget* keyCap(const QString& key)
{
    return new KeyCap(key);
}

PathField::PathField(const QString& path, QWidget* parent)
    : QWidget(parent)
{
    setFixedHeight(32);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setPath(path);
    connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
}

void PathField::setPath(const QString& path)
{
    m_path = QDir::toNativeSeparators(path);
    setToolTip(m_path);
    update();
}

void PathField::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath path;
    path.addRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 8, 8);
    p.fillPath(path, Theme::color(Theme::Role::Hover));
    p.setPen(QPen(Theme::color(Theme::Role::Border), 1));
    p.drawPath(path);
    p.setFont(Theme::mono(12));
    p.setPen(Theme::color(Theme::Role::Text));
    const QRect text = rect().adjusted(12, 0, -12, 0);
    p.drawText(text, Qt::AlignVCenter | Qt::AlignLeft, QFontMetrics(p.font()).elidedText(m_path, Qt::ElideMiddle, text.width()));
}

}
