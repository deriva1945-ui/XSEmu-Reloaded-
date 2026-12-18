#include "SettingsPage.h"

#include "app/Services.h"
#include "core/AppSettings.h"
#include "core/Language.h"
#include "core/SettingsIndex.h"
#include "settings/Sections.h"
#include "settings/SettingsKit.h"
#include "widgets/Icon.h"
#include "widgets/Motion.h"
#include "widgets/NavItem.h"
#include "widgets/SearchBox.h"
#include "widgets/Toggle.h"
#include "widgets/Text.h"

#include <QAbstractButton>
#include <QEvent>
#include <QFontMetrics>
#include <QKeyEvent>
#include <QPushButton>
#include <QShortcut>
#include <QButtonGroup>
#include <QHBoxLayout>
#include <QPainter>
#include <QScrollArea>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace {

// "Trama + Carril": a section of the settings rail (the mock-up's vrail): a 10 px square on the line,
// the name beside it; the open one is a red square ringed in red, its name bright and semibold.
class RailItem : public QAbstractButton {
public:
    static constexpr int LineX = 14; // the line's centre, the marks sit on it
    explicit RailItem(const QString& text)
    {
        setText(text);
        setAccessibleName(text);
        setCheckable(true);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::TabFocus);
        setAttribute(Qt::WA_Hover);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
    }
    QSize sizeHint() const override { return {180, 32}; }
    QSize minimumSizeHint() const override { return {60, 32}; }

protected:
    void paintEvent(QPaintEvent*) override
    {
        const Palette& c = Theme::instance().palette();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool on = isChecked();
        const bool hover = underMouse();
        const QPointF mid(LineX, height() / 2.0);
        if (on) {
            p.setPen(QPen(c.accent, 2));
            p.setBrush(c.bg);
            p.drawRoundedRect(QRectF(mid.x() - 9, mid.y() - 9, 18, 18), 2, 2);
            p.setPen(Qt::NoPen);
            p.setBrush(c.accent);
            p.drawRoundedRect(QRectF(mid.x() - 4, mid.y() - 4, 8, 8), 1, 1);
        } else {
            p.setPen(QPen(hover ? c.text3 : Motion::mix(c.borderStrong, c.text3, 0.45), 1));
            p.setBrush(c.bg);
            p.drawRoundedRect(QRectF(mid.x() - 4.5, mid.y() - 4.5, 9, 9), 1, 1);
        }
        p.setFont(Theme::font(13, on ? 600 : 400));
        p.setPen(on || hover ? c.text : c.text2);
        const QRect text = rect().adjusted(LineX + 18, 0, -4, 0);
        p.drawText(text, Qt::AlignVCenter | Qt::AlignLeft, QFontMetrics(p.font()).elidedText(this->text(), Qt::ElideRight, text.width()));
        if (hasFocus() && focusPolicy() != Qt::NoFocus) {
            p.setPen(Theme::focusPen());
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 4, 4);
        }
    }
    void keyPressEvent(QKeyEvent* e) override
    {
        if (e->key() == Qt::Key_Down || e->key() == Qt::Key_Up) {
            focusNextPrevChild(e->key() == Qt::Key_Down);
            return;
        }
        QAbstractButton::keyPressEvent(e);
    }
};

// The column the rail runs down: a 2 px line from the first mark to the last.
class RailColumn : public QWidget {
public:
    RailColumn() { connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update)); }
    QList<QWidget*> items;

protected:
    void paintEvent(QPaintEvent*) override
    {
        int top = -1;
        int bottom = -1;
        for (QWidget* w : std::as_const(items)) {
            if (!w->isVisible())
                continue;
            const int y = w->geometry().center().y();
            top = top < 0 ? y : qMin(top, y);
            bottom = qMax(bottom, y);
        }
        if (top < 0)
            return;
        QPainter p(this);
        const Palette& c = Theme::instance().palette();
        p.fillRect(QRect(RailItem::LineX - 1, top, 2, bottom - top), Theme::instance().isDark() ? QColor(0x2A, 0x2A, 0x2A) : c.borderStrong);
    }
};

// The sub-navigation column with its hairline on the right.
class SubNav : public QWidget {
public:
    SubNav()
    {
        setFixedWidth(220);
        connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.fillRect(QRect(width() - 1, 0, 1, height()), Theme::color(Theme::Role::Divider));
    }
};

}

SettingsPage::SettingsPage(Services& services, QWidget* parent)
    : QWidget(parent)
    , m_app(services.settings)
    , m_stack(new QStackedWidget)
{
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);
    auto* nav = new SubNav;
    auto* nv = new QVBoxLayout(nav);
    nv->setContentsMargins(12, Metrics::S12 - 4, 13, 16);
    nv->setSpacing(2);
    auto* navTitle = new Label(XT("Settings"), Label::Style::SectionTitle);
    navTitle->setContentsMargins(8, 0, 0, 10);
    nv->addWidget(navTitle);
    // block 6: the search over every setting, and the switch for the advanced ones
    m_search = new SearchBox(XT("Search settings"));
    m_search->setObjectName(QStringLiteral("settingsSearch"));
    m_search->setHint(XT("Ctrl F"));
    m_search->setMinimumWidth(0);
    m_search->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    nv->addWidget(m_search);
    auto* advancedRow = new QHBoxLayout;
    advancedRow->setContentsMargins(8, 8, 0, 6);
    m_advancedToggle = new Toggle;
    m_advancedToggle->setObjectName(QStringLiteral("settingsAdvancedToggle"));
    m_advancedToggle->setAccessibleName(XT("Show advanced"));
    m_advancedToggle->setChecked(m_app.settingsAdvanced());
    advancedRow->addWidget(m_advancedToggle);
    advancedRow->addWidget(new Label(XT("Show advanced"), Label::Style::SmallMedium, Theme::Role::Text2), 1);
    nv->addLayout(advancedRow);
    auto* group = new QButtonGroup(this);
    // the sections in Section order, then how the column groups them
    QStringList names = {XT("Console"), XT("Network"), XT("Shaders"), XT("Run profile"),
                         XT("Overlay"), XT("Game folders"), XT("Input"), XT("Graphics"),
                         XT("Logs & crash reports"), XT("Updates"), XT("About"),
                         XT("Saves"), XT("Language"), XT("While playing"), XT("Accessibility")};
#ifdef Q_OS_LINUX
    names << XT("Linux");
#endif
    // the sections, their group captions and the search results scroll in the column, so a short
    // window never squeezes one onto another
    auto* rail = new RailColumn;
    rail->setObjectName(QStringLiteral("settingsRail"));
    auto* rv = new QVBoxLayout(rail);
    rv->setContentsMargins(0, 0, 0, 8);
    rv->setSpacing(0);
    auto* railScroll = new QScrollArea;
    railScroll->setObjectName(QStringLiteral("settingsRailScroll"));
    railScroll->setFrameShape(QFrame::NoFrame);
    railScroll->setWidgetResizable(true);
    railScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    railScroll->setWidget(rail);
    rail->setObjectName(QStringLiteral("scrollContents"));
    group->setExclusive(true);
    for (int i = 0; i < names.size(); ++i) {
        auto* item = new RailItem(XTs(names[i]));
        item->setObjectName(QStringLiteral("settingsRailItem"));
        group->addButton(item, i);
        rail->items << item;
        m_nav << item;
        m_names << names[i];
        connect(item, &QAbstractButton::clicked, this, [this, i] { showSection(Section(i)); });
    }
    // the groups of core/SettingsIndex.h; a section this build has no page for (Linux elsewhere) is left out
    const QStringList ids = SettingsIndex::sectionIds();
    const QHash<QString, QString> groupTitles = {
        {QStringLiteral("play"), XT("Play")},
        {QStringLiteral("library"), XT("Library & saves")},
        {QStringLiteral("emulation"), XT("Emulation")},
        {QStringLiteral("connection"), XT("Connection & privacy")},
        {QStringLiteral("appearance"), XT("Appearance")},
        {QStringLiteral("launcher"), XT("Launcher")},
    };
    bool firstGroup = true;
    for (const SettingsIndex::Group& g : SettingsIndex::groups()) {
        QList<int> inGroup;
        for (const QString& id : g.sections) {
            const int at = int(ids.indexOf(id));
            if (at >= 0 && at < m_nav.size())
                inGroup << at;
        }
        if (inGroup.isEmpty())
            continue;
        auto* label = new Label(groupTitles.value(g.id), Label::Style::CaptionMedium, Theme::Role::Text3);
        label->setContentsMargins(RailItem::LineX + 18, firstGroup ? 4 : 12, 0, 2);
        label->setWordWrap(true);
        firstGroup = false;
        rv->addWidget(label);
        m_navParts << label;
        for (int at : inGroup) {
            rv->addWidget(m_nav[at]);
            m_navParts << m_nav[at];
        }
    }
    m_results = new QWidget;
    m_results->setObjectName(QStringLiteral("settingsResults"));
    m_resultsLayout = new QVBoxLayout(m_results);
    m_resultsLayout->setContentsMargins(0, 0, 0, 0);
    m_resultsLayout->setSpacing(2);
    m_results->hide();
    rv->addWidget(m_results);
    rv->addStretch(1);
    nv->addWidget(railScroll, 1);
    auto* footer = new Label(XT("Changes save as you make them. Console and graphics changes apply on the next launch."),
                             Label::Style::Caption, Theme::Role::Text3);
    footer->setWordWrap(true);
    footer->setContentsMargins(10, 0, 10, 4);
    nv->addWidget(footer);
    row->addWidget(nav);

    QList<QWidget*> pages = {
        SettingsSections::console(services), SettingsSections::network(services), SettingsSections::shaders(services),
        SettingsSections::runProfile(services), SettingsSections::overlay(services), SettingsSections::gameFolders(services, [this] { emit addGamesRequested(); }),
        SettingsSections::input(services), SettingsSections::graphics(services), SettingsSections::logs(services),
        SettingsSections::updates(services), SettingsSections::about(services), SettingsSections::saves(services),
        SettingsSections::language(services), SettingsSections::session(services), SettingsSections::accessibility(services),
    };
#ifdef Q_OS_LINUX
    pages << SettingsSections::linuxCompat(services);
#endif
    for (QWidget* page : pages) {
        auto* scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        page->setObjectName(QStringLiteral("scrollContents"));
        scroll->setWidget(page);
        m_stack->addWidget(scroll);
    }
    row->addWidget(m_stack, 1);

    connect(m_search, &SearchBox::textChanged, this, [this] { rebuildResults(); });
    connect(m_advancedToggle, &Toggle::toggled, this, [this](bool on) {
        m_app.setSettingsAdvanced(on);
        applyLevel();
        rebuildResults();
    });
    m_search->lineEdit()->installEventFilter(this);
    auto* find = new QShortcut(QKeySequence::Find, this);
    find->setContext(Qt::WidgetWithChildrenShortcut);
    connect(find, &QShortcut::activated, this, [this] { m_search->lineEdit()->setFocus(); m_search->lineEdit()->selectAll(); });

    // the section last open, by its id (reordering the list never moves it)
    const int remembered = int(ids.indexOf(m_app.settingsSection()));
    showSection(Section(remembered >= 0 && remembered < m_nav.size() ? remembered : int(Section::Console)));
}

bool SettingsPage::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_search->lineEdit() && event->type() == QEvent::KeyPress && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape
        && !m_search->text().isEmpty()) {
        m_search->setText({});
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

QString SettingsPage::currentSectionId() const
{
    return SettingsIndex::sectionIds().value(m_current);
}

bool SettingsPage::showAdvanced() const
{
    return m_advancedToggle->isChecked();
}

void SettingsPage::setShowAdvanced(bool on)
{
    m_advancedToggle->setChecked(on);
}

void SettingsPage::setSearch(const QString& text)
{
    m_search->setText(text);
}

// The basic view leaves out the advanced rows and the ones XSEmu Core cannot do yet; "Show advanced"
// brings them back (switched off, as before). Only rows the index names are touched.
void SettingsPage::applyLevel()
{
    const bool advanced = m_advancedToggle->isChecked();
    const QStringList ids = SettingsIndex::sectionIds();
    for (int i = 0; i < m_stack->count() && i < ids.size(); ++i) {
        for (auto* row : sectionPage(Section(i))->findChildren<SettingsKit::Row*>()) {
            const SettingsIndex::Entry* entry = SettingsIndex::find(ids[i], row->sourceTitle());
            const bool hide = !advanced && entry && ((entry->advanced && !entry->ownToggle) || (entry->notBuilt && row->isUnavailable()));
            if (hide) {
                row->hide();
                if (!m_levelHidden.contains(row))
                    m_levelHidden << row;
            } else if (m_levelHidden.removeOne(row)) {
                row->show();
            }
        }
    }
}

QString SettingsPage::sectionTitles(int index) const
{
    return m_names.value(index) + QLatin1Char(' ') + XTs(m_names.value(index));
}

void SettingsPage::rebuildResults()
{
    while (QLayoutItem* item = m_resultsLayout->takeAt(0)) {
        if (QWidget* w = item->widget())
            w->deleteLater();
        delete item;
    }
    const QString query = m_search->text().trimmed();
    const bool searching = !query.isEmpty();
    for (QWidget* w : m_navParts)
        w->setVisible(!searching);
    m_results->setVisible(searching);
    if (!searching)
        return;
    const QStringList ids = SettingsIndex::sectionIds();
    int found = 0;
    for (int i = 0; i < ids.size() && i < m_nav.size(); ++i) {
        QList<SettingsIndex::Entry> hits;
        for (const SettingsIndex::Entry& entry : SettingsIndex::entriesOf(ids[i])) {
            if (SettingsIndex::matches(entry, query, XTs(entry.title), sectionTitles(i)))
                hits << entry;
        }
        if (hits.isEmpty())
            continue;
        auto* caption = new Label(XTs(m_names.value(i)), Label::Style::Caption, Theme::Role::Text3);
        caption->setContentsMargins(8, found ? 10 : 0, 0, 2);
        m_resultsLayout->addWidget(caption);
        for (const SettingsIndex::Entry& entry : hits) {
            ++found;
            QString text = XTs(entry.title);
            if (entry.advanced)
                text += QStringLiteral(" \u00B7 ") + XT("Advanced");
            auto* button = new QPushButton;
            button->setObjectName(QStringLiteral("settingsResult"));
            button->setFlat(true);
            button->setCursor(Qt::PointingHandCursor);
            button->setToolTip(text);
            button->setAccessibleName(XTs(m_names.value(i)) + QStringLiteral(": ") + text);
            button->setText(QFontMetrics(button->font()).elidedText(text, Qt::ElideRight, 170));
            button->setStyleSheet(QStringLiteral("text-align: left; padding: 4px 8px;"));
            connect(button, &QPushButton::clicked, this, [this, id = ids[i], title = entry.title] { openResult(id, title); });
            m_resultsLayout->addWidget(button);
        }
    }
    if (!found) {
        auto* none = new Label(XT("No setting matches \u201C%1\u201D.").arg(query), Label::Style::Caption, Theme::Role::Text3);
        none->setWordWrap(true);
        none->setContentsMargins(8, 4, 8, 0);
        m_resultsLayout->addWidget(none);
    }
}

// Opens the section; an advanced result turns "Show advanced" on so the row is there to see.
void SettingsPage::openResult(const QString& sectionId, const QString& title)
{
    const int at = int(SettingsIndex::sectionIds().indexOf(sectionId));
    if (at < 0 || at >= m_nav.size())
        return;
    const SettingsIndex::Entry* entry = SettingsIndex::find(sectionId, title);
    if (entry && entry->advanced && !entry->ownToggle && !m_advancedToggle->isChecked())
        m_advancedToggle->setChecked(true);
    showSection(Section(at));
    for (auto* row : sectionPage(Section(at))->findChildren<SettingsKit::Row*>()) {
        if (row->sourceTitle() == title) {
            if (auto* scroll = qobject_cast<QScrollArea*>(m_stack->widget(at)))
                scroll->ensureWidgetVisible(row);
            break;
        }
    }
}

void SettingsPage::showSection(Section section)
{
    m_current = int(section);
    m_app.setSettingsSection(SettingsIndex::sectionIds().value(m_current));
    m_nav[int(section)]->setChecked(true);
    applyLevel();
    Motion::switchTo(m_stack, m_stack->widget(int(section)));
}

QWidget* SettingsPage::sectionPage(Section section) const
{
    return static_cast<QScrollArea*>(m_stack->widget(int(section)))->widget();
}
