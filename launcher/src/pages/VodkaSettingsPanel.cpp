#include "VodkaSettingsPanel.h"
#include "core/Language.h"
#include "core/VodkaSettingsFile.h"
#include "core/VodkaVersions.h"
#include "settings/SettingsKit.h"
#include "theme/Theme.h"
#include "widgets/Button.h"
#include "widgets/Card.h"
#include "widgets/InfoNote.h"
#include "widgets/Text.h"

#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

// the words VODKA's files use everywhere are translated; any other value is shown as VODKA writes it
QString shown(const QString& value)
{
    if (value == QLatin1String("default"))
        return XT("Default");
    if (value == QLatin1String("on"))
        return XT("On");
    if (value == QLatin1String("off"))
        return XT("Off");
    return value;
}

}

VodkaSettingsPanel::VodkaSettingsPanel(QWidget* parent)
    : QWidget(parent)
    , m_watcher(new VodkaSettingsWatcher(this))
    , m_missing(new InfoNote(XT("VODKA will make this file the first time you open the game."), Theme::Tone::Neutral, QStringLiteral("info")))
    , m_openStrip(new InfoNote(XT("The game is open: changes apply the next time you open it. To change them now, use F10."), Theme::Tone::Warning,
                               QStringLiteral("warning")))
    , m_error(new Label({}, Label::Style::Small, Theme::Role::Danger))
{
    setObjectName(QStringLiteral("vodkaSettings"));
    build();
    connect(m_watcher, &VodkaSettingsWatcher::changed, this, &VodkaSettingsPanel::reload);
}

void VodkaSettingsPanel::build()
{
    auto* column = new QVBoxLayout(this);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(10);
    auto* title = new Label(XT("VODKA settings"), Label::Style::Title, Theme::Role::Text);
    auto* lead = new Label(XT("VODKA reads this file when the game starts. A change made with its F10 menu shows here too."),
                           Label::Style::Small, Theme::Role::Text3);
    lead->setWordWrap(true);
    column->addWidget(title);
    column->addWidget(lead);
    column->addWidget(m_missing);
    column->addWidget(m_openStrip);
    m_error->setWordWrap(true);
    m_error->hide();
    column->addWidget(m_error);

    auto* card = new Card(Card::Kind::Surface);
    auto* rows = new QVBoxLayout(card);
    rows->setContentsMargins(20, 6, 20, 6);
    rows->setSpacing(0);
    auto* experimentalRows = new QVBoxLayout;
    experimentalRows->setSpacing(0);

    const auto addRow = [this](QVBoxLayout* into, const VodkaVersions::Key& k) {
        auto* row = new QWidget;
        auto* h = new QHBoxLayout(row);
        h->setContentsMargins(0, 8, 0, 8);
        auto* names = new QVBoxLayout;
        names->setSpacing(1);
        if (!k.label.isEmpty())
            names->addWidget(new Label(XTs(k.label), Label::Style::SmallMedium, Theme::Role::Text));
        names->addWidget(new Label(k.key, Label::Style::Mono, Theme::Role::Text3)); // the key is a technical name: not translated
        h->addLayout(names, 1);
        m_section.insert(k.key, k.section);
        if (k.values.isEmpty()) {
            auto* text = new Label({}, Label::Style::Mono, Theme::Role::Text2);
            m_plain.insert(k.key, text);
            h->addWidget(text);
        } else {
            auto* box = new SettingsKit::Dropdown;
            box->setObjectName(QStringLiteral("vodka_") + k.key);
            box->setFixedSize(180, 34);
            box->setCursor(Qt::PointingHandCursor);
            for (const QString& v : k.values)
                box->addItem(shown(v), v);
            m_combos.insert(k.key, box);
            h->addWidget(box);
            connect(box, &QComboBox::activated, this, [this, key = k.key, box](int) { choose(m_section.value(key), key, box); });
        }
        into->addWidget(row);
    };
    for (const auto& k : VodkaVersions::keys()) {
        if (k.section == QLatin1String("picture"))
            addRow(rows, k);
        else
            addRow(experimentalRows, k);
    }
    column->addWidget(card);

    // Experimental: folded, with what VODKA says about it (nothing more is claimed)
    m_experimentalToggle = new QToolButton;
    m_experimentalToggle->setObjectName(QStringLiteral("vodkaExperimentalToggle"));
    m_experimentalToggle->setText(XT("Experimental"));
    m_experimentalToggle->setCheckable(true);
    m_experimentalToggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_experimentalToggle->setArrowType(Qt::RightArrow);
    m_experimentalToggle->setAutoRaise(true);
    m_experimentalToggle->setCursor(Qt::PointingHandCursor);
    column->addWidget(m_experimentalToggle, 0, Qt::AlignLeft);
    m_experimental = new QWidget;
    m_experimental->setObjectName(QStringLiteral("vodkaExperimental"));
    auto* ev = new QVBoxLayout(m_experimental);
    ev->setContentsMargins(0, 0, 0, 0);
    ev->setSpacing(10);
    ev->addWidget(new InfoNote(XT("VODKA lists these settings as untested."), Theme::Tone::Warning, QStringLiteral("warning")));
    m_resetExperimental = new Button(XT("Set all to default"), Button::Variant::Secondary, Button::Size::Small);
    ev->addWidget(m_resetExperimental, 0, Qt::AlignLeft);
    auto* experimentalCard = new Card(Card::Kind::Surface);
    auto* ec = new QVBoxLayout(experimentalCard);
    ec->setContentsMargins(20, 6, 20, 6);
    ec->addLayout(experimentalRows);
    ev->addWidget(experimentalCard);
    m_experimental->hide();
    column->addWidget(m_experimental);
    connect(m_experimentalToggle, &QToolButton::toggled, this, [this](bool on) { setExperimentalShown(on); });
    connect(m_resetExperimental, &Button::clicked, this, &VodkaSettingsPanel::resetExperimental);
}

bool VodkaSettingsPanel::experimentalShown() const { return !m_experimental->isHidden(); }

void VodkaSettingsPanel::setExperimentalShown(bool on)
{
    m_experimental->setVisible(on);
    m_experimentalToggle->setArrowType(on ? Qt::DownArrow : Qt::RightArrow);
    QSignalBlocker block(m_experimentalToggle);
    m_experimentalToggle->setChecked(on);
}

bool VodkaSettingsPanel::openStripShown() const { return !m_openStrip->isHidden(); }

void VodkaSettingsPanel::setTarget(const QString& iniPath, bool gameOpen)
{
    m_open = gameOpen;
    if (iniPath != m_path) {
        m_path = iniPath;
        m_watcher->watch(iniPath);
    }
    reload();
}

// every row asks the file again; nothing is kept
void VodkaSettingsPanel::reload()
{
    const bool there = !m_path.isEmpty() && QFileInfo::exists(m_path);
    m_missing->setVisible(!there);
    m_openStrip->setVisible(m_open);
    m_error->hide();
    for (auto it = m_combos.begin(); it != m_combos.end(); ++it) {
        QComboBox* box = it.value();
        QSignalBlocker block(box);
        // a value no longer listed from a previous read is dropped before the file is read again
        for (int i = box->count() - 1; i >= 0; --i) {
            if (box->itemData(i, Qt::UserRole + 1).toBool())
                box->removeItem(i);
        }
        box->setEnabled(there);
        const QString value = there ? VodkaSettingsFile::value(m_path, it.key()) : QString();
        int index = box->findData(value.isEmpty() ? QStringLiteral("default") : value);
        if (index < 0 && !value.isEmpty()) {
            box->addItem(XT("Value not recognised: %1").arg(value), value);
            index = box->count() - 1;
            box->setItemData(index, true, Qt::UserRole + 1);
        }
        box->setCurrentIndex(std::max(0, index));
    }
    for (auto it = m_plain.begin(); it != m_plain.end(); ++it)
        it.value()->setText(there ? VodkaSettingsFile::value(m_path, it.key()) : QString());
}

void VodkaSettingsPanel::choose(const QString& section, const QString& key, QComboBox* box)
{
    // a value shown as "not recognised" is only changed by choosing another one
    if (box->currentData(Qt::UserRole + 1).toBool())
        return;
    QString error;
    if (!VodkaSettingsFile::set(m_path, section, key, box->currentData().toString(), &error)) {
        m_error->setText(XT("Could not change %1: %2").arg(key, error));
        m_error->show();
        reload();
    }
}

void VodkaSettingsPanel::resetExperimental()
{
    if (!QFileInfo::exists(m_path))
        return;
    QString error;
    for (const auto& k : VodkaVersions::keys()) {
        if (k.section != QLatin1String("untested") || k.values.isEmpty())
            continue;
        // only what the file holds and is not default: a key the file lacks stays absent
        const QString now = VodkaSettingsFile::value(m_path, k.key);
        if (!now.isEmpty() && now != QLatin1String("default") && !VodkaSettingsFile::set(m_path, k.section, k.key, QStringLiteral("default"), &error)) {
            m_error->setText(XT("Could not change %1: %2").arg(k.key, error));
            m_error->show();
            break;
        }
    }
    reload();
}
