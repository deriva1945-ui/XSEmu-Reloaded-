#include "GameDetailsPage.h"
#include "widgets/QuietGate.h"
#include "core/SteamShortcuts.h"
#include "core/BugReport.h"
#include "core/ModDeploy.h"
#include "core/ModLibrary.h"
#include "core/Language.h"

#include "ArtworkCard.h"
#include "ModsCard.h"
#include "ImportSettingsDialog.h"
#include "RunProfileEditor.h"
#include "RunsWithPicker.h"
#include "ShareSettingsDialog.h"

#include "app/Services.h"
#include "core/EmulatorBuild.h"
#include "core/Format.h"
#include "core/GameOverrides.h"
#include "core/GameTuning.h"
#include "core/ModLibrary.h"
#include "core/SessionCheckpoint.h"
#include "core/DeepDiagnosis.h"
#include "core/PerfLogGroup.h"
#include "core/SessionReport.h"
#include "core/HardwareInfo.h"
#include "core/RunnerSetup.h"
#include "core/GraphicsPreset.h"
#include "core/LarpSettingsSync.h"
#include "core/LaunchConfig.h"
#include "core/Paths.h"
#include "core/PcCheck.h"
#include "core/PcScan.h"
#include "core/RunnerReports.h"
#include "core/ShaderCacheInfo.h"
#include "core/Streamline.h"
#include "shell/LaunchErrors.h"
#include "widgets/Badge.h"
#include "widgets/Button.h"
#include "widgets/Motion.h"
#include "widgets/OfferLine.h"
#include "widgets/PixelBar.h"
#include "widgets/Shell.h"
#include "widgets/CoverThumb.h"
#include "widgets/Dialog.h"
#include "widgets/Icon.h"
#include "widgets/SegmentedControl.h"
#include "widgets/Text.h"
#include "widgets/Toggle.h"
#include "pages/TuningPanel.h"
#include "core/SessionReport.h"

#include <QDesktopServices>
#include <QSysInfo>
#include <QProcess>
#include <QGuiApplication>
#include <QDirIterator>
#include <QDateTime>
#include <QClipboard>
#include <QDir>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QLinearGradient>
#include <QLocale>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QCoreApplication>
#include <QFileDialog>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <cmath>

namespace {

QString lowerFirst(const QString& s)
{
    return s.isEmpty() ? s : s.at(0).toLower() + s.mid(1);
}

// "Today 09:02", "Yesterday 21:40", "24 Nov 21:40"
QString when(const QDateTime& at)
{
    if (!at.isValid())
        return XT("Never");
    const QDateTime local = at.toLocalTime();
    const qint64 days = local.date().daysTo(QDate::currentDate());
    const QString time = local.toString(QStringLiteral("HH:mm"));
    if (days == 0)
        return XT("Today %1").arg(time);
    if (days == 1)
        return XT("Yesterday %1").arg(time);
    return QStringLiteral("%1 %2").arg(local.toString(QStringLiteral("d MMM")), time);
}

QString minutes(qint64 s)
{
    return Format::duration(s).remove(QRegularExpression(QStringLiteral(" \\d+ s$")));
}

}

// The hero card at the top of the column: the game's banner under a scrim, or with no banner a
// dither of its cover on the surface; the back link, then the game's logo over its banner, or its
// cover and title, and the play record. Switching games cross-fades from the last game's card.
class DetailsHero : public QWidget {
public:
    explicit DetailsHero(QWidget* parent = nullptr)
        : QWidget(parent)
        , m_cover(new CoverThumb(QSize(96, 144), this))
        , m_findArt(new Button(XT("Find art"), Button::Variant::Ghost, Button::Size::Tiny, QStringLiteral("search"), this))
        , m_fade(new Tween(this, Motion::Slow, Motion::out()))
        , m_back(new Tween(this, Motion::Fast))
    {
        setFixedHeight(300);
        setMouseTracking(true);
        connect(&Theme::instance(), &Theme::changed, this, [this] {
            m_backdrop = {};
            update();
        });
    }
    Button* findArt() const { return m_findArt; }
    std::function<void()> onBack;

    void set(const QString& title, const QString& meta, const QPixmap& cover, const QPixmap& hero, const QPixmap& logo, bool canFindArt)
    {
        const bool switching = !m_title.isEmpty() && title != m_title && isVisible() && !Motion::reduced();
        if (switching) {
            m_previous = m_backdrop;
            m_fade->set(1);
        }
        if (hero.cacheKey() != m_hero.cacheKey() || (hero.isNull() && cover.cacheKey() != m_coverKey))
            m_backdrop = {};
        m_coverKey = cover.cacheKey();
        m_title = title;
        m_meta = meta;
        m_hero = hero;
        m_logo = logo;
        m_coverImage = cover.toImage();
        m_cover->setCover(cover, title);
        m_cover->setVisible(hero.isNull() || logo.isNull());
        m_findArt->setVisible(hero.isNull() && canFindArt);
        layoutChildren();
        if (switching)
            m_fade->to(0);
        update();
    }

protected:
    void resizeEvent(QResizeEvent*) override
    {
        m_backdrop = {};
        layoutChildren();
    }

    void mouseMoveEvent(QMouseEvent* e) override
    {
        const bool over = backRect().contains(e->position());
        if (over != (m_back->target() > 0.5)) {
            setCursor(over ? Qt::PointingHandCursor : Qt::ArrowCursor);
            m_back->to(over ? 1 : 0);
        }
    }
    void leaveEvent(QEvent*) override
    {
        unsetCursor();
        m_back->to(0);
    }
    void mouseReleaseEvent(QMouseEvent* e) override
    {
        if (e->button() == Qt::LeftButton && backRect().contains(e->position()) && onBack)
            onBack();
    }

    void paintEvent(QPaintEvent*) override
    {
        const Palette& c = Theme::instance().palette();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        QPainterPath card;
        card.addRoundedRect(r, Metrics::ShellRadius, Metrics::ShellRadius);
        const bool art = !m_hero.isNull();
        if (m_backdrop.isNull())
            m_backdrop = backdrop(c);
        p.drawPixmap(0, 0, m_backdrop);
        if (m_fade->value() > 0 && !m_previous.isNull() && m_previous.size() == m_backdrop.size()) {
            p.setOpacity(m_fade->value());
            p.drawPixmap(0, 0, m_previous);
            p.setOpacity(1);
        } else if (!m_fade->running()) {
            m_previous = {};
        }
        p.setPen(QPen(art ? QColor(255, 255, 255, 0x14) : c.border, 1));
        p.setBrush(Qt::NoBrush);
        p.drawPath(card);

        const qreal hover = m_back->value();
        const QColor back = art ? QColor(255, 255, 255, int(0xB8 + (0xFF - 0xB8) * hover)) : Motion::mix(c.text2, c.text, hover);
        if (hover > 0) {
            p.setPen(Qt::NoPen);
            QColor pill = art ? QColor(255, 255, 255, 0x1F) : c.hover;
            pill.setAlphaF(pill.alphaF() * hover);
            p.setBrush(pill);
            p.drawRoundedRect(backRect(), 7, 7);
        }
        Icon::paint(p, QRectF(28 - 3 * hover, 20, 14, 24), QStringLiteral("back"), back, 14);
        p.setFont(Theme::font(13, 500));
        p.setPen(back);
        p.drawText(QRectF(48, 20, 80, 24), Qt::AlignLeft | Qt::AlignVCenter, XT("Library"));

        const bool logoLeads = art && !m_logo.isNull();
        const qreal x = logoLeads ? 28 : 24 + 96 + 20;
        const qreal textW = r.width() - x - 24;
        const QRectF titleRect(x, height() - 24 - 4 - 16 - 6 - 34, textW, 34);
        if (logoLeads) {
            const QRectF box(x, titleRect.bottom() - 116, qMin<qreal>(textW, 420), 116);
            const QSizeF fit = QSizeF(m_logo.size()).scaled(box.size(), Qt::KeepAspectRatio);
            p.drawPixmap(QRectF(box.left(), box.bottom() - fit.height(), fit.width(), fit.height()), m_logo, QRectF(m_logo.rect()));
        } else {
            const QFont tf = Theme::font(26, 600, -0.02);
            p.setFont(tf);
            p.setPen(art ? QColor(Qt::white) : c.text);
            p.drawText(titleRect, Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(tf).elidedText(m_title, Qt::ElideRight, int(textW)));
        }
        p.setFont(Theme::font(13));
        p.setPen(art ? QColor(255, 255, 255, 0xBF) : c.text2);
        p.drawText(QRectF(x, height() - 24 - 4 - 16, textW, 16), Qt::AlignLeft | Qt::AlignVCenter, m_meta);
    }

private:
    // The card's background at its size: the banner under its scrims, or the cover's dither on the
    // surface. Built once per game, size and theme.
    QPixmap backdrop(const Palette& c) const
    {
        const qreal dpr = devicePixelRatioF();
        QPixmap out(size() * dpr);
        out.setDevicePixelRatio(dpr);
        out.fill(Qt::transparent);
        QPainter p(&out);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        QPainterPath card;
        card.addRoundedRect(r, Metrics::ShellRadius, Metrics::ShellRadius);
        p.setClipPath(card);
        if (!m_hero.isNull()) {
            p.fillRect(r, QColor(0x14, 0x14, 0x14));
            const QSizeF scaled = QSizeF(m_hero.size()).scaled(r.size(), Qt::KeepAspectRatioByExpanding);
            p.drawPixmap(QRectF(r.center().x() - scaled.width() / 2, r.top() + (r.height() - scaled.height()) * 0.42, scaled.width(), scaled.height()), m_hero, QRectF(m_hero.rect()));
            QLinearGradient across(r.topLeft(), r.topRight());
            across.setColorAt(0, QColor(0, 0, 0, 0xA0));
            across.setColorAt(0.45, QColor(0, 0, 0, 0x28));
            across.setColorAt(1, QColor(0, 0, 0, 0));
            p.fillRect(r, across);
            QLinearGradient up(r.bottomLeft(), r.topLeft());
            up.setColorAt(0, QColor(0, 0, 0, 0xC0));
            up.setColorAt(0.5, QColor(0, 0, 0, 0x18));
            up.setColorAt(1, QColor(0, 0, 0, 0x30));
            p.fillRect(r, up);
        } else {
            p.fillRect(r, c.surface);
            if (!m_coverImage.isNull()) {
                const qreal w = qMin<qreal>(r.width() * 0.5, 460);
                Dither::paint(p, QRectF(r.right() - w, r.top(), w, r.height()), m_coverImage, 0.6);
            }
        }
        return out;
    }

    QRectF backRect() const { return QRectF(18, 16, 96, 32); }
    void layoutChildren()
    {
        m_cover->move(24, height() - 24 - 144);
        m_cover->raise();
        const QSize s = m_findArt->sizeHint();
        m_findArt->setGeometry(width() - 16 - s.width(), 19, s.width(), s.height());
    }

    CoverThumb* m_cover;
    Button* m_findArt;
    Tween* m_fade;
    Tween* m_back;
    QString m_title;
    QString m_meta;
    QPixmap m_hero;
    QPixmap m_logo;
    QImage m_coverImage;
    qint64 m_coverKey = 0;
    QPixmap m_backdrop;
    QPixmap m_previous;
};

// A details shell: the title in the strip with optional trailing widgets, then 40 px label/value
// rows split by hairlines. The rows sit in one grid, so showing the page lays out one layout per
// card rather than several per row.
class InfoCard : public Shell {
public:
    InfoCard(const QString& title, const QString& icon)
        : Shell(title, icon)
        , m_grid(new QGridLayout)
        , m_trailing(new QHBoxLayout)
    {
        auto* trailing = new QWidget;
        m_trailing->setContentsMargins(0, 0, 0, 0);
        m_trailing->setSpacing(10);
        trailing->setLayout(m_trailing);
        addHeaderWidget(trailing);
        auto* rows = new QWidget;
        rows->setLayout(m_grid);
        m_grid->setContentsMargins(18, 0, 18, 0);
        m_grid->setHorizontalSpacing(12);
        m_grid->setVerticalSpacing(0);
        m_grid->setColumnStretch(1, 1);
        body()->addWidget(rows);
    }

    void setTrailing(const QList<QWidget*>& widgets)
    {
        while (QLayoutItem* item = m_trailing->takeAt(0)) {
            if (item->widget())
                item->widget()->deleteLater();
            delete item;
        }
        for (QWidget* w : widgets)
            m_trailing->addWidget(w);
    }

    // Rows are kept between refreshes. A refresh calls begin(), adds its rows in order and calls end():
    // a row whose label (and key) matches the row already in that place is updated in place, and from
    // the first mismatch on the rows are rebuilt. Building rows is what made switching games slow.
    void begin() { m_next = 0; }
    void end() { truncate(m_next); }

    // True when the custom row in this place has this label and key, so the caller keeps it as it is.
    bool reuse(const QString& label, const QString& key)
    {
        if (m_next >= m_entries.size() || m_entries[m_next].text || m_entries[m_next].label != label || m_entries[m_next].key != key)
            return false;
        ++m_next;
        return true;
    }

    // Returns the row's label, for a tooltip.
    QWidget* addRow(const QString& label, QWidget* value, QWidget* below = nullptr, const QString& key = {}, Qt::Alignment align = {})
    {
        truncate(m_next);
        return append({label, key, nullptr, nullptr, value, below, nullptr, Theme::Role::Text}, align);
    }

    // A heading across both columns above the rows that follow it; reuse(text, "#heading") keeps it.
    void addHeading(const QString& text)
    {
        truncate(m_next);
        append({text, QStringLiteral("#heading"), nullptr, nullptr, nullptr, nullptr, nullptr, Theme::Role::Text3, 0, true}, {});
    }

    Label* addText(const QString& label, const QString& value, Theme::Role role = Theme::Role::Text)
    {
        if (m_next < m_entries.size() && m_entries[m_next].text && m_entries[m_next].label == label) {
            Entry& e = m_entries[m_next++];
            e.text->setText(value);
            if (e.role != role) {
                e.text->setRole(role);
                e.role = role;
            }
            return e.text;
        }
        truncate(m_next);
        auto* v = new Label(value, Label::Style::SmallMedium, role);
        v->setWordWrap(true);
        v->setTextInteractionFlags(Qt::TextSelectableByMouse);
        append({label, {}, nullptr, nullptr, v, nullptr, v, role}, {});
        return v;
    }

private:
    class Hairline : public QWidget {
    public:
        Hairline() { setFixedHeight(1); }

    protected:
        void paintEvent(QPaintEvent*) override
        {
            QPainter p(this);
            p.fillRect(rect(), Theme::color(Theme::Role::Divider));
        }
    };

    struct Entry {
        QString label;
        QString key;
        QWidget* line;    // the hairline above the row; null on the first row
        QWidget* caption; // the label column
        QWidget* value;
        QWidget* below;   // a note under the value, in a grid row of its own; may be null
        Label* text;      // the value of a text row; null for a custom row
        Theme::Role role;
        int gridRow = 0;
        bool heading = false;
    };

    QWidget* append(Entry e, Qt::Alignment align)
    {
        e.gridRow = m_entries.isEmpty() ? 0 : m_entries.last().gridRow + (m_entries.last().below ? 2 : 1);
        auto* caption = new Label(e.label, e.heading ? Label::Style::CaptionMedium : Label::Style::Small, e.heading ? Theme::Role::Text3 : Theme::Role::Text2);
        caption->setWordWrap(true);
        e.caption = caption;
        m_grid->setRowMinimumHeight(e.gridRow, e.heading ? 34 : 42);
        if (!m_entries.isEmpty()) {
            e.line = new Hairline;
            m_grid->addWidget(e.line, e.gridRow, 0, 1, 2, Qt::AlignTop);
        }
        if (e.heading) {
            m_grid->addWidget(caption, e.gridRow, 0, 1, 2, Qt::AlignBottom);
            caption->setContentsMargins(0, 12, 0, 4);
        } else {
            caption->setFixedWidth(112);
            m_grid->addWidget(caption, e.gridRow, 0, Qt::AlignVCenter);
            m_grid->addWidget(e.value, e.gridRow, 1, align | Qt::AlignVCenter);
        }
        if (e.below) {
            e.below->setContentsMargins(0, 0, 0, 10);
            m_grid->setRowMinimumHeight(e.gridRow + 1, 0);
            m_grid->addWidget(e.below, e.gridRow + 1, 1);
        }
        // shown now rather than at the next event loop pass (QLayout's queued show), so a row added
        // to a card on screen is there as soon as the refresh that added it returns
        for (QWidget* w : {e.line, e.caption, e.value, e.below}) {
            if (w && !(w->isHidden() && w->testAttribute(Qt::WA_WState_ExplicitShowHide)))
                w->show();
        }
        m_entries.append(e);
        ++m_next;
        return caption;
    }

    void truncate(qsizetype n)
    {
        while (m_entries.size() > n) {
            const Entry e = m_entries.takeLast();
            for (QWidget* w : {e.line, e.caption, e.value, e.below}) {
                if (!w)
                    continue;
                m_grid->removeWidget(w);
                w->hide();
                w->deleteLater();
            }
            m_grid->setRowMinimumHeight(e.gridRow, 0);
        }
    }

    QGridLayout* m_grid;
    QHBoxLayout* m_trailing;
    QList<Entry> m_entries;
    qsizetype m_next = 0;
};

// The two card columns side by side, or stacked when the page is too narrow for both.
class TwoColumns : public QWidget {
public:
    TwoColumns()
        : m_box(new QBoxLayout(QBoxLayout::LeftToRight, this))
        , m_left(new QVBoxLayout)
        , m_right(new QVBoxLayout)
    {
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        m_box->setContentsMargins(0, 0, 0, 0);
        m_box->setSpacing(16);
        m_left->setSpacing(16);
        m_right->setSpacing(16);
        m_box->addLayout(m_left, 1);
        m_box->addLayout(m_right, 1);
    }
    QVBoxLayout* left() const { return m_left; }
    QVBoxLayout* right() const { return m_right; }
    // The scroll area asks for this widget's minimum: report one column's, not both, so the page can
    // be narrower than two cards and resizeEvent() gets the chance to stack them.
    QSize minimumSizeHint() const override
    {
        const QSize one = m_box->direction() == QBoxLayout::LeftToRight
                              ? QSize(qMax(m_left->minimumSize().width(), m_right->minimumSize().width()), QWidget::minimumSizeHint().height())
                              : QWidget::minimumSizeHint();
        return one;
    }

protected:
    void resizeEvent(QResizeEvent* e) override
    {
        const int both = m_left->minimumSize().width() + m_box->spacing() + m_right->minimumSize().width();
        m_box->setDirection(e->size().width() >= both ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
        QWidget::resizeEvent(e);
    }

private:
    QBoxLayout* m_box;
    QVBoxLayout* m_left;
    QVBoxLayout* m_right;
};

GameDetailsPage::GameDetailsPage(Services& services, QWidget* parent)
    : QWidget(parent)
    , m_s(services)
    , m_hero(new DetailsHero)
    , m_primary(new Button(XT("Play"), Button::Variant::Primary, Button::Size::Large, QStringLiteral("play")))
    , m_secondary(new Button(XT("Warm up again"), Button::Variant::Secondary, Button::Size::Large, QStringLiteral("bolt")))
    , m_state(new Badge)
    , m_runsWith(new RunsWithSelector(services))
    , m_openFolder(new Button(XT("Open folder"), Button::Variant::Ghost, Button::Size::Small, QStringLiteral("folder")))
    , m_more(new Button({}, Button::Variant::Ghost, Button::Size::Small, QStringLiteral("more")))
    , m_gameCard(new InfoCard(XT("Game"), QStringLiteral("gamepad")))
    , m_cacheCard(new InfoCard(XT("Shader cache"), QStringLiteral("bolt")))
    , m_runCard(new InfoCard(XT("Last run"), QStringLiteral("clock")))
    , m_crashCard(new InfoCard(XT("What happened"), QStringLiteral("warning")))
    , m_artCard(new ArtworkCard(services))
    , m_mods(new ModsCard(services, false))
    , m_overrides(new InfoCard(XT("Per-game overrides"), QStringLiteral("gear")))
    , m_overridesNote(new Label({}, Label::Style::Caption, Theme::Role::Text3))
    , m_profileCard(new InfoCard(XT("Run profile"), QStringLiteral("runner")))
    , m_ownProfile(new Toggle)
    , m_profileEditor(new RunProfileEditor(12))
    , m_profileNote(new Label({}, Label::Style::Caption, Theme::Role::Text3))
{
    auto* v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    auto* scroll = m_scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    v->addWidget(scroll, 1);
    auto* inner = new QWidget;
    inner->setObjectName(QStringLiteral("scrollContents"));
    auto* centre = new QHBoxLayout(inner);
    centre->setContentsMargins(Metrics::PagePadding, 24, Metrics::PagePadding, 64);
    centre->setSpacing(0);
    auto* column = new QWidget;
    column->setMaximumWidth(Metrics::PageColumnWide);
    centre->addStretch(1);
    centre->addWidget(column, 1000);
    centre->addStretch(1);
    auto* col = new QVBoxLayout(column);
    col->setContentsMargins(0, 0, 0, 0);
    col->setSpacing(0);
    col->addWidget(m_hero);

    auto* bar = m_bar = new QWidget;
    bar->setFixedHeight(76);
    auto* bh = new QHBoxLayout(bar);
    bh->setContentsMargins(0, 0, 0, 0);
    bh->setSpacing(8);
    bh->addWidget(m_primary);
    bh->addWidget(m_secondary);
    m_gapAfterActions = new QSpacerItem(12, 0, QSizePolicy::Fixed, QSizePolicy::Minimum);
    bh->addItem(m_gapAfterActions);
    m_gameCard->setObjectName(QStringLiteral("gameCard"));
    m_cacheCard->setObjectName(QStringLiteral("cacheCard"));
    m_state->setObjectName(QStringLiteral("stateBadge"));
    bh->addWidget(m_state);
    bh->addStretch(1);
    bh->addWidget(m_runsWith);
    m_gapBeforeFolder = new QSpacerItem(4, 0, QSizePolicy::Fixed, QSizePolicy::Minimum);
    bh->addItem(m_gapBeforeFolder);
    bh->addWidget(m_openFolder);
    connect(m_runsWith, &RunsWithSelector::manageRunners, this, &GameDetailsPage::manageRunners);
    m_more->setToolTip(XT("More"));
    bh->addWidget(m_more);
    col->addWidget(bar);

    auto* cols = new TwoColumns;
    cols->setObjectName(QStringLiteral("detailsColumns"));
    col->addWidget(cols);
    col->addStretch(1);
    QVBoxLayout* left = cols->left();
    left->addWidget(m_gameCard);
    left->addWidget(m_runCard);
    left->addWidget(m_crashCard);
    m_crashCard->setObjectName(QStringLiteral("crashCard"));
    left->addWidget(m_mods);
    auto* modsLink = new Button(XT("Mods page"), Button::Variant::Link, Button::Size::Tiny);
    modsLink->setObjectName(QStringLiteral("manageMods"));
    m_mods->addFooterWidget(modsLink);
    connect(modsLink, &Button::clicked, this, [this] { emit manageMods(m_game.titleId()); });
    left->addWidget(m_artCard);
    left->addStretch(1);
    QVBoxLayout* right = cols->right();
    right->addWidget(m_cacheCard);
    m_cacheCard->setTrailing({new Label(XT("Shared by all games"), Label::Style::Caption, Theme::Role::Text3)});
    m_overrides->setObjectName(QStringLiteral("overridesCard"));
    right->addWidget(m_overrides);
    m_overridesNote->setWordWrap(true);
    m_overridesNote->setContentsMargins(4, 0, 4, 0);
    right->addWidget(m_overridesNote);
    auto* own = new QWidget;
    auto* oh = new QHBoxLayout(own);
    oh->setContentsMargins(0, 0, 0, 0);
    oh->setSpacing(10);
    m_ownProfile->setObjectName(QStringLiteral("ownRunProfile"));
    oh->addWidget(m_ownProfile);
    auto* ownCaption = new Label(XT("Use a custom run profile for this game"), Label::Style::Small);
    ownCaption->setWordWrap(true);
    oh->addWidget(ownCaption, 1);
    auto* profileBody = new QWidget;
    auto* pv = new QVBoxLayout(profileBody);
    pv->setContentsMargins(0, 0, 0, 0);
    pv->setSpacing(8);
    m_profileNote->setWordWrap(true);
    pv->addWidget(m_profileNote);
    pv->addWidget(m_profileEditor);
    m_profileCard->addRow(XT("Custom profile"), own, profileBody);
    right->addWidget(m_profileCard);
    right->addStretch(1);
    scroll->setWidget(inner);

    m_hero->onBack = [this] { emit back(); };
    connect(m_hero->findArt(), &Button::clicked, this, [this] { m_s.covers.refresh(m_game); });
    connect(m_primary, &Button::clicked, this, [this] {
        if (m_primary->property("warmup").toBool())
            emit warmupRequested(m_game);
        else
            requestPlay();
    });
    connect(m_secondary, &Button::clicked, this, [this] {
        if (m_secondary->property("warmup").toBool())
            emit warmupRequested(m_game);
        else
            emit playRequested(m_game);
    });
    connect(m_openFolder, &Button::clicked, this, [this] { QDesktopServices::openUrl(QUrl::fromLocalFile(m_game.folder)); });
    connect(m_more, &Button::clicked, this, [this] {
        QMenu menu(this);
        const QString toml = Paths::xclToml(m_game.titleId());
        QAction* openToml = menu.addAction(QStringLiteral("Open xcl.toml"));
        openToml->setEnabled(QFileInfo::exists(toml));
        QAction* openLogs = menu.addAction(XT("Open logs folder"));
        openLogs->setEnabled(QFileInfo(LaunchErrors::logsFolder(m_game)).isDir());
        QAction* findArt = nullptr;
        if (m_s.covers.canLookUp())
            findArt = menu.addAction(XT("Refresh artwork"));
        menu.addSeparator();
        QAction* share = menu.addAction(XT("Share settings..."));
        QAction* paste = menu.addAction(XT("Paste settings code\tCtrl+Shift+V"));
        QAction* importFile = menu.addAction(XT("Import settings file..."));
        menu.addSeparator();
        QAction* toSteam = menu.addAction(XT("Add to Steam..."));
        QAction* scripts = menu.addAction(XT("Scripts for this game..."));
        const RunnerSpec* reportRunner = m_s.emulator.runnerFor(m_game);
        QAction* report = nullptr;
        if (reportRunner && reportRunner->id.startsWith(QLatin1String("larp")))
            report = menu.addAction(XT("Report a problem to LarpCity..."));
        QAction* chosen = menu.exec(m_more->mapToGlobal(QPoint(0, m_more->height() + 4)));
        if (chosen && chosen == report)
            reportProblem();
        if (chosen == toSteam)
            addToSteam();
        else if (chosen == scripts)
            gameScripts();
        if (chosen == share)
            SettingsShare::openForGame(window(), m_s, m_game.titleId());
        else if (chosen == paste)
            SettingsImport::fromClipboard(window(), m_s, m_game.titleId());
        else if (chosen == importFile)
            SettingsImport::chooseFile(window(), m_s, m_game.titleId());
        if (chosen == openToml)
            QDesktopServices::openUrl(QUrl::fromLocalFile(toml));
        else if (chosen == openLogs)
            QDesktopServices::openUrl(QUrl::fromLocalFile(LaunchErrors::logsFolder(m_game)));
        else if (chosen && chosen == findArt)
            m_s.covers.refresh(m_game);
    });
    connect(&m_s.gate, &ProcessGate::changed, this, &GameDetailsPage::refresh);
    connect(&m_s.runners, &RunnerManager::stateChanged, this, [this](const QString& id) {
        const RunnerSpec* runner = m_game.isValid() ? m_s.emulator.runnerFor(m_game) : nullptr;
        if (m_game.isValid() && (!runner || id == runner->id))
            refresh();
    });
    connect(&m_s.shaderCache, &ShaderCacheMonitor::changed, this, &GameDetailsPage::refresh);
    connect(&m_s.warmup, &WarmupController::checked, this, [this](const QString& titleId) {
        if (titleId == m_game.titleId())
            refresh();
    });
    connect(&m_s.emulator, &EmulatorController::stateChanged, this, &GameDetailsPage::refresh);
    connect(&m_s.pcScanner, &PcScanner::started, this, [this] {
        if (m_pcScanNote)
            m_pcScanNote->setText(pcScanNote());
    });
    connect(&m_s.pcScanner, &PcScanner::finished, this, [this] {
        if (m_pcScanNote)
            m_pcScanNote->setText(pcScanNote());
    });
    // held while the player is in the game and the launcher steps aside (QuietMode); caught up after
    auto* statsGate = new QuietGate(this, [this] { onStats(); });
    connect(&m_s.emulator, &EmulatorController::statsChanged, statsGate, &QuietGate::request);
    connect(&m_s.emulator, &EmulatorController::exited, this, &GameDetailsPage::onExit);
    connect(&m_s.emulator, &EmulatorController::coreSettingsChanged, this, [this] {
        if (m_game.isValid() && m_s.emulator.game().titleId() == m_game.titleId())
            refreshOverrides();
    });
    connect(&m_s.covers, &CoverArtService::artChanged, this, [this](const QString& id) {
        if (id == m_game.titleId())
            refresh();
    });
    connect(&m_s.settings, &AppSettings::changed, this, [this](const QString& key) {
        if (!m_game.isValid())
            return;
        if (key == QLatin1String(AppSettings::Key::RecentWarmups) || key == QLatin1String(AppSettings::Key::PlayStats)
            || key == QLatin1String(AppSettings::Key::SteamGridDbKey) || key == QLatin1String(AppSettings::Key::RunProfile)
            || key == QLatin1String(AppSettings::Key::GameOverrides))
            refresh();
        else if (key == QLatin1String(AppSettings::Key::DefaultDeviceType) || key == QLatin1String(AppSettings::Key::OverlayDefault)
                 || key == QLatin1String(AppSettings::Key::RunnerOptions) || key == QLatin1String(AppSettings::Key::CoreSettingsSchema))
            refreshOverrides();
    });
    connect(m_ownProfile, &Toggle::toggled, this, [this](bool on) {
        if (on)
            m_s.settings.setGameOverride(m_game.titleId(), QStringLiteral("runProfile"), m_s.settings.runProfile());
        else
            m_s.settings.clearGameOverride(m_game.titleId(), QStringLiteral("runProfile"));
    });
    connect(m_profileEditor, &RunProfileEditor::edited, this, [this](const QStringList& lines) {
        if (m_s.settings.gameRunProfile(m_game.titleId()))
            m_s.settings.setGameOverride(m_game.titleId(), QStringLiteral("runProfile"), lines);
    });
}

void GameDetailsPage::setGame(const Game& game)
{
    if (game.titleId() != m_game.titleId()) {
        m_scroll->verticalScrollBar()->setValue(0);
        m_overrideError.clear();
    }
    m_game = game;
    // XSEmu Reloaded: with the game closed, what larp's F10 menu left in its files (a run outside the
    // launcher too) shows here; a change made in the launcher since its last Play is kept
    if (!(m_s.emulator.isActive() && m_s.emulator.game().titleId() == game.titleId())) {
        if (const RunnerSpec* runner = m_s.emulator.runnerFor(game); runner && LarpSettingsSync::appliesTo(runner->id)) {
            const QString titleData = RunnerReports::titleDataDir(QDir(runner->homeDir()).filePath(QStringLiteral("data")), game.xboxTitleId);
            if (!titleData.isEmpty() && LarpSettingsSync::inEffect(m_s.settings, *runner, m_s.runners.status(runner->id).installedVersion, game.titleId()))
                LarpSettingsSync::adopt(m_s.settings, *runner, game.titleId(),
                                        LarpSettingsSync::readBack(*runner, m_s.runners.status(runner->id).installedVersion, titleData));
        }
    }
    m_runsWith->setGame(game);
    m_mods->setGame(game);
    refresh();
    if (!m_s.warmup.unwarmed(game.titleId()) && !m_s.warmup.asked(game.titleId()) && !m_s.emulator.isActive())
        m_s.warmup.check(game);
}

void GameDetailsPage::requestPlay()
{
    const Game g = m_game;
    LaunchErrors::confirmPlay(window(), m_s, g, [this, g] { emit playRequested(g); }, [this, g] { emit warmupRequested(g); });
}

void GameDetailsPage::onStats()
{
    const EmulatorController::State st = m_s.emulator.state();
    if (st != EmulatorController::State::Running && st != EmulatorController::State::Paused && st != EmulatorController::State::Booting)
        return;
    const QString id = m_s.emulator.game().titleId();
    if (id != m_runId) {
        m_runId = id;
        m_fpsSum = 0;
        m_fpsSamples = 0;
        m_stalls = 0;
        m_worstMs = 0;
        m_heldPeak = -1;
        m_freeMinMb = -1;
    }
    const EmulatorController::Stats s = m_s.emulator.stats();
    // statsChanged also fires for memory polls and the overlay: sum each protocol sample once
    if (s.sample != 0 && s.sample != m_lastSample) {
        m_lastSample = s.sample;
        if (st == EmulatorController::State::Running && s.fps) {
            m_fpsSum += *s.fps;
            ++m_fpsSamples;
        }
        if (s.stalls)
            m_stalls += *s.stalls;
    }
    if (s.worstMs)
        m_worstMs = qMax(m_worstMs, *s.worstMs);
    if (s.heldBytes > m_heldPeak)
        m_heldPeak = s.heldBytes;
    if (s.ramFreeMb && (m_freeMinMb < 0 || *s.ramFreeMb < m_freeMinMb))
        m_freeMinMb = *s.ramFreeMb;
}

void GameDetailsPage::onExit(const EmulatorController::ExitInfo& info)
{
    using K = EmulatorController::ExitInfo::Kind;
    const QString id = info.game.titleId();
    QString result;
    switch (info.kind) {
    case K::Stopped: result = info.killed ? XT("Stopped by you (forced after 5 s)") : XT("Stopped by you"); break;
    case K::TitleExit: result = XT("The game exited"); break;
    case K::Crash: result = XT("Crashed (exit code %1)").arg(Format::exitCode(info.exitCode)); break;
    case K::DeviceRemoved: result = XT("GPU device removed"); break;
    case K::Error: result = XT("Couldn't start"); break;
    }
    QVariantMap run{
        {QStringLiteral("result"), result},
        {QStringLiteral("at"), info.at.toUTC().toString(Qt::ISODate)},
        {QStringLiteral("seconds"), info.playedSeconds},
    };
    if (id == m_runId) {
        if (m_fpsSamples > 0)
            run.insert(QStringLiteral("fpsAverage"), m_fpsSum / m_fpsSamples);
        if (m_fpsSamples > 0 || m_stalls > 0)
            run.insert(QStringLiteral("stalls"), m_stalls);
        if (m_heldPeak > 0)
            run.insert(QStringLiteral("heldPeakBytes"), m_heldPeak);
        if (m_freeMinMb >= 0)
            run.insert(QStringLiteral("freeMinMb"), m_freeMinMb);
    }
    // a third-party runner's session (XSEmu Reloaded): its window title's rate and its stalls.log
    if (info.fpsAverage >= 0) {
        run.insert(QStringLiteral("fpsAverage"), info.fpsAverage);
        run.insert(QStringLiteral("fpsLow1"), info.fpsLow1);
        run.insert(QStringLiteral("dips"), info.dips);
        if (info.worstMs > 0)
            run.insert(QStringLiteral("worstMs"), info.worstMs);
    }
    if (info.stalls >= 0)
        run.insert(QStringLiteral("runnerStalls"), info.stalls);
    // XSEmu Reloaded: what larp loaded this session, so a crash with mods can be put down to them
    if (!info.loaded.isEmpty())
        run.insert(QStringLiteral("loaded"), info.loaded);
    // the crash doctor reads the code of the last crash (a removed device counts as its own code)
    if (info.kind == K::Crash)
        run.insert(QStringLiteral("exitCode"), info.exitCode);
    else if (info.kind == K::DeviceRemoved)
        run.insert(QStringLiteral("exitCode"), int(0x887A0005u));
    // XSEmu Reloaded: a run the game ended by itself is told apart, so one that ended at once can be
    // read like a crash when experimental switches were on (GameTuning::addRiskyOptions)
    if (info.kind == K::TitleExit)
        run.insert(QStringLiteral("ended"), QStringLiteral("byItself"));
    if (info.kind == K::Crash || info.kind == K::DeviceRemoved || info.kind == K::TitleExit)
        run.insert(QStringLiteral("runner"), m_s.emulator.runnerFor(info.game) ? m_s.emulator.runnerFor(info.game)->id : QString());
    m_runId.clear();
    m_s.settings.setLastRun(id, run);
}

void GameDetailsPage::refresh()
{
    if (!m_game.isValid())
        return;
    const Game& g = m_game;
    const QString id = g.titleId();
    const qint64 played = m_s.settings.playSeconds(id);
    const QDateTime last = m_s.settings.lastPlayed(id);
    QStringList meta;
    if (!g.publisher.isEmpty())
        meta << g.publisher;
    if (played > 0)
        meta << XT("%1 played").arg(Format::playTime(played)) << XT("last played %1").arg(lowerFirst(Format::ago(last)));
    else
        meta << XT("Not played");
    m_hero->set(g.title(), meta.join(QStringLiteral(" · ")), m_s.art(id, CoverCache::Kind::Grid), m_s.art(id, CoverCache::Kind::Hero),
                m_s.art(id, CoverCache::Kind::Logo), m_s.covers.canLookUp());
    m_artCard->setGame(g);

    // actions and the shader state
    const QList<WarmupRun> recent = m_s.settings.recentWarmups();
    const ShaderCacheInfo& cache = m_s.shaderCache.snapshot();
    const TitleShaderState state = shownShaderState(m_s.settings, id, recent, cache);
    std::optional<WarmupRun> lastWarmup;
    for (const WarmupRun& r : recent) {
        if (r.titleId == id) {
            lastWarmup = r;
            break;
        }
    }
    const bool playingThis = m_s.emulator.isActive() && m_s.emulator.game().titleId() == id;
    const bool cold = LaunchErrors::shadersCold(m_s, g);
    m_primary->setProperty("warmup", cold && !playingThis);
    m_secondary->setProperty("warmup", !cold || playingThis);
    if (playingThis) {
        m_primary->setText(XT("Return to game"));
        m_primary->setIconName(QStringLiteral("play"));
    } else if (cold) {
        m_primary->setText(XT("Warm up"));
        m_primary->setIconName(QStringLiteral("bolt"));
        m_secondary->setText(XT("Play anyway"));
        m_secondary->setIconName(QStringLiteral("play"));
    } else {
        m_primary->setText(XT("Play"));
        m_primary->setIconName(QStringLiteral("play"));
        m_secondary->setText(state == TitleShaderState::Ready ? XT("Warm up again") : XT("Warm up"));
        m_secondary->setIconName(QStringLiteral("bolt"));
    }
    m_secondary->setVisible(!playingThis && m_s.settings.xsemuWarmup());
    const RunnerSpec* runner = m_s.emulator.runnerFor(g);
    // the bar has one line: the runner's name lives in the tooltip, not in the button (a long
    // VIctory (DexNom) label pushed the badge and the runs-with picker out of the window)
    if (!runner) {
        m_secondary->setVisible(false);
    } else if (!runner->speaksCoreProtocol()) {
        m_secondary->setText(XT("Pre-cache"));
        m_secondary->setIconName(QStringLiteral("bolt"));
        m_secondary->setVisible(!playingThis && !runner->precache.isEmpty());
    }
    QString stateText;
    QString stateDetail; // what the short bar badge means, for its tooltip
    QString cacheState;
    Theme::Tone tone = Theme::Tone::Neutral;
    Theme::Role cacheRole = Theme::Role::Text2;
    switch (state) {
    case TitleShaderState::Ready: stateText = XT("Shaders ready"); cacheState = XT("Ready"); tone = Theme::Tone::Success; cacheRole = Theme::Role::Success; break;
    case TitleShaderState::NeverWarmed: stateText = XT("Never warmed up"); cacheState = XT("Empty"); cacheRole = Theme::Role::Text3; break;
    case TitleShaderState::LastRunIncomplete: stateText = XT("Warm-up needed"); cacheState = XT("Last warm-up stopped part way"); tone = Theme::Tone::Warning; cacheRole = Theme::Role::Warning; break;
    case TitleShaderState::LastRunFailed: stateText = XT("Warm-up failed"); cacheState = XT("Last warm-up failed"); tone = Theme::Tone::Danger; cacheRole = Theme::Role::Danger; break;
    case TitleShaderState::ProfileChanged: stateText = XT("Warm-up needed"); cacheState = XT("Run profile changed since the last warm-up"); tone = Theme::Tone::Warning; cacheRole = Theme::Role::Warning; break;
    case TitleShaderState::Unknown:
        if (m_s.settings.xsemuWarmup()) {
            stateText = XT("Not warmed up here");
            cacheState = XT("Not warmed up from this launcher");
        } else {
            cacheState = XT("Built while the game runs");
        }
        break;
    }
    if (!runner) {
        stateText = XT("No runner");
        stateDetail = XT("Pick a runner for this game in Runs with.");
        tone = Theme::Tone::Warning;
    } else if (!runner->speaksCoreProtocol()) {
        std::optional<WarmupRun> pre;
        for (const WarmupRun& r : recent) {
            if (r.titleId == id && r.runnerId == runner->id) {
                pre = r;
                break;
            }
        }
        const RunnerManager::State installState = m_s.runners.status(runner->id).state;
        if (installState == RunnerManager::State::Installing) {
            stateText = XT("Installing %1").arg(runner->name);
            tone = Theme::Tone::Accent;
        } else if (installState == RunnerManager::State::Failed) {
            stateText = XT("%1 install failed").arg(runner->name);
            tone = Theme::Tone::Danger;
        } else if (!m_s.runners.isRunnable(runner->id)) {
            stateText = XT("%1 not installed").arg(runner->name);
            tone = Theme::Tone::Warning;
        } else if (!runner->supportsPrecache()) {
            // the runner declares no shader pre-cache: say so in the summary badge and in the cache
            // card's State row rather than leaving unexplained gaps where XSEmu Core shows its own
            // warm-up state
            stateText = XT("Precaching unsupported");
            cacheState = XT("Precaching unsupported");
            tone = Theme::Tone::Neutral;
            cacheRole = Theme::Role::Text3;
        } else if (pre && pre->result == WarmupRun::Result::Finished && pre->total > 0) {
            stateText = XT("Cache ready");
            stateDetail = XT("%1 cache ready").arg(runner->name);
            tone = Theme::Tone::Success;
        } else if (pre && pre->result == WarmupRun::Result::Failed) {
            stateText = XT("Pre-cache failed");
            stateDetail = XT("%1 pre-cache failed").arg(runner->name);
            tone = Theme::Tone::Danger;
        } else {
            stateText = XT("Not pre-cached");
            stateDetail = XT("%1 keeps its own cache; run Pre-cache to build it.").arg(runner->name);
            tone = Theme::Tone::Neutral;
        }
    }
    // an older emulator build, or another emulator (or job) holding the PC: Play and Warm-up wait, saying why
    // shown from the gate's last look and the emulator's kept answer, so a refresh starts no process;
    // Play and Warm-up check again before they start anything
    QString heldReason;
    bool tooOld = false;
    if (!playingThis && m_s.gate.isFree()) {
        if (const ProcessGate::External& other = m_s.gate.lastExternal(); other.busy()) {
            heldReason = other.reason();
        } else if (runner && runner->speaksCoreProtocol()) {
            const EmulatorBuild build = EmulatorBuild::cached(m_s.settings.emulatorPath());
            tooOld = build.found && !build.capable;
            if (tooOld)
                heldReason = build.problem();
        }
    }
    const bool held = !heldReason.isEmpty();
    for (Button* b : {m_primary, m_secondary})
        b->setEnabled(!held);
    m_primary->setToolTip(held ? heldReason : QString());
    m_secondary->setToolTip(held ? heldReason
                          : !runner || runner->speaksCoreProtocol() ? QString()
                                                        : XT("Pre-cache with %1").arg(runner->name));
    if (held) {
        stateText = tooOld ? XT("XSEmu Core build too old") : XT("Emulator busy");
        tone = tooOld ? Theme::Tone::Danger : Theme::Tone::Warning;
    }
    m_state->setText(stateText);
    // below the compact width the bar drops the badge: the Shader cache card says the same thing
    applyBarStage(m_barStage); // the badge's text just changed, so its room did too
    m_state->setToolTip(!heldReason.isEmpty() ? heldReason
                          : !stateDetail.isEmpty() ? stateDetail
                          : runner && !runner->speaksCoreProtocol() && !runner->supportsPrecache() ? runner->precacheUnsupportedReason()
                                                                             : QString());
    m_state->setTone(tone);

    // GAME
    m_gameCard->begin();
    m_gameCard->addText(XT("Version"), g.version.isEmpty() ? XT("Unknown") : g.version);
    m_gameCard->addText(XT("Publisher"), g.publisher.isEmpty() ? XT("Unknown") : g.publisher);
    m_gameCard->addText(XT("Install size"), g.sizeBytes < 0 ? XT("Not measured") : Format::bytes(g.sizeBytes));
    if (!m_gameCard->reuse(XT("Folder"), {})) {
        auto* box = new QWidget;
        auto* h = new QHBoxLayout(box);
        h->setContentsMargins(0, 0, 0, 0);
        h->setSpacing(8);
        m_folderPath = new ElidedLabel({}, Label::Style::Mono, Theme::Role::Text);
        m_folderPath->setFont(Theme::mono(12));
        h->addWidget(m_folderPath, 1);
        auto* show = new Button(XT("Show"), Button::Variant::Ghost, Button::Size::Tiny);
        connect(show, &Button::clicked, this, [this] { QDesktopServices::openUrl(QUrl::fromLocalFile(m_game.folder)); });
        h->addWidget(show);
        m_gameCard->addRow(XT("Folder"), box);
    }
    m_folderPath->setFullText(QDir::toNativeSeparators(g.folder));
    m_gameCard->end();

    // SHADER CACHE (machine-wide; per title only what this launcher's warm-ups recorded)
    m_cacheCard->begin();
    m_cacheCard->addText(XT("State"), cacheState, cacheRole);
    if (lastWarmup && lastWarmup->total > 0)
        m_cacheCard->addText(XT("Pipelines"), XT("%1 of %2 built · %3 failed")
                                                              .arg(Format::count(lastWarmup->done - lastWarmup->failed), Format::count(lastWarmup->total), Format::count(lastWarmup->failed)));
    else
        m_cacheCard->addText(XT("Pipelines"), cache.pipelines >= 0 ? XT("%1 recorded on this PC").arg(Format::count(cache.pipelines)) : XT("0 cached"));
    m_cacheCard->addText(XT("Last warm-up"), lastWarmup ? QStringLiteral("%1 · %2").arg(when(lastWarmup->finishedAt), lastWarmup->tookS >= 60 ? minutes(qint64(lastWarmup->tookS)) : Format::shortDuration(lastWarmup->tookS))
                                                                   : XT("Never"));
    m_cacheCard->end();

    // LAST RUN
    m_runCard->begin();
    const QVariantMap run = m_s.settings.lastRun(id);
    const QString log = QFileInfo::exists(Paths::xclLog(id)) ? Paths::xclLog(id) : QString();
    if (log != m_runLog) {
        m_runLog = log;
        QList<QWidget*> trailing;
        if (!log.isEmpty()) {
            auto* open = new Button(XT("Open log"), Button::Variant::Link, Button::Size::Tiny);
            connect(open, &Button::clicked, this, [log] { QDesktopServices::openUrl(QUrl::fromLocalFile(log)); });
            trailing << open;
        }
        m_runCard->setTrailing(trailing);
    }
    if (run.isEmpty()) {
        m_runCard->addText(XT("Result"), played > 0 ? XT("Not recorded") : XT("Not played yet"), Theme::Role::Text3);
    } else {
        m_runCard->addText(QStringLiteral("Result"), run.value(QStringLiteral("result")).toString());
        const QDateTime at = QDateTime::fromString(run.value(QStringLiteral("at")).toString(), Qt::ISODate);
        const qint64 secs = run.value(QStringLiteral("seconds")).toLongLong();
        m_runCard->addText(XT("When"), secs > 0 ? XT("%1 · ran %2").arg(when(at), minutes(secs)) : when(at));
        if (run.contains(QStringLiteral("fpsLow1"))) {
            // a third-party runner's session: the rate its window showed, and larp's own stall record
            QStringList perf{XT("%1 fps average").arg(qRound(run.value(QStringLiteral("fpsAverage")).toDouble())),
                             XT("%1 fps at the slowest 1%").arg(qRound(run.value(QStringLiteral("fpsLow1")).toDouble()))};
            const int dips = run.value(QStringLiteral("dips")).toInt();
            perf << (dips == 1 ? XT("1 drop") : XT("%1 drops").arg(dips));
            m_runCard->addText(XT("Frame rate"), perf.join(QStringLiteral(" · ")));
            if (run.contains(QStringLiteral("runnerStalls"))) {
                const int stalls = run.value(QStringLiteral("runnerStalls")).toInt();
                m_runCard->addText(XT("Stutters"), stalls == 1 ? XT("1 stall in the runner's log") : XT("%1 stalls in the runner's log").arg(stalls));
            }
        } else if (run.contains(QStringLiteral("fpsAverage"))) {
            const qint64 stalls = run.value(QStringLiteral("stalls")).toLongLong();
            m_runCard->addText(XT("Frame rate"), XT("%1 fps average · %2")
                                                                 .arg(qRound(run.value(QStringLiteral("fpsAverage")).toDouble()))
                                                                 .arg(stalls == 1 ? XT("1 stall over 100 ms") : XT("%1 stalls over 100 ms").arg(stalls)));
        }
        QStringList ram;
        if (run.contains(QStringLiteral("heldPeakBytes")))
            ram << QStringLiteral("%1 held").arg(Format::gigabytes(run.value(QStringLiteral("heldPeakBytes")).toLongLong()));
        if (run.contains(QStringLiteral("freeMinMb")))
            ram << QStringLiteral("%1 free at lowest").arg(Format::gigabytesFromMb(run.value(QStringLiteral("freeMinMb")).toLongLong()));
        if (!ram.isEmpty())
            m_runCard->addText(XT("Peak RAM"), ram.join(QStringLiteral(" · ")));
    }
    m_runCard->end();

    refreshCrashes();
    refreshOverrides();
    refreshRunProfile();
}

void GameDetailsPage::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    // The bar keeps one line and nothing clips, whatever the font metrics: each control on it gives
    // up its label for its icon in turn until the bar's own minimum fits the width the page has, and
    // gets the labels back when there is room. The runs-with picker is the thing that needs the room.
    const int budget = qMin(width() - 2 * Metrics::PagePadding, Metrics::PageColumnWide);
    int stage = 0;
    applyBarStage(0);
    while (stage < 4 && m_bar->layout()->minimumSize().width() > budget)
        applyBarStage(++stage);
}

void GameDetailsPage::applyBarStage(int stage)
{
    m_barStage = stage;
    m_openFolder->setCompact(stage >= 1);
    m_secondary->setCompact(stage >= 2);
    m_bar->layout()->setSpacing(stage >= 3 ? 4 : 8);
    m_gapAfterActions->changeSize(stage >= 4 ? 0 : 12, 0, QSizePolicy::Fixed, QSizePolicy::Minimum);
    m_gapBeforeFolder->changeSize(stage >= 4 ? 0 : 4, 0, QSizePolicy::Fixed, QSizePolicy::Minimum);
    // The state badge is the page's summary of the game, so it goes only on a page narrow enough
    // that the bar cannot hold it — its own rule, not one of the stages above.
    m_state->setVisible(!m_state->text().isEmpty() && width() >= 900);
    m_bar->layout()->invalidate();
    m_bar->layout()->activate();
}

void GameDetailsPage::refreshRunProfile()
{
    if (!m_game.isValid())
        return;
    const std::optional<QStringList> own = m_s.settings.gameRunProfile(m_game.titleId());
    {
        const QSignalBlocker quiet(m_ownProfile);
        m_ownProfile->setChecked(own.has_value());
    }
    m_profileEditor->setVisible(own.has_value());
    if (own)
        m_profileEditor->setLines(*own);
    const qsizetype global = m_s.settings.runProfile().size();
    const RunnerSpec* runner = m_s.emulator.runnerFor(m_game);
    const QString applies = own ? XT("Play and Warm-up for %1 use this profile instead of the one in Settings.").arg(m_game.title())
                                : XT("Play and Warm-up use the profile in Settings, Run profile (%1).")
                                      .arg(global == 1 ? XT("1 variable") : XT("%1 variables").arg(global));
    m_profileNote->setText(runner && runner->speaksCoreProtocol() ? applies : applies + XT(" Runners keep their own environment, so it does not apply to them."));
}

namespace {

QString overrideObjectName(const GameOverrides::Row& row)
{
    switch (row.kind) {
    case GameOverrides::Kind::RunnerSetting: return QStringLiteral("runnerSetting-") + row.key;
    case GameOverrides::Kind::RunnerOption: return QStringLiteral("runnerOption-") + row.key.section(QLatin1Char('/'), 2);
    case GameOverrides::Kind::Core: return QStringLiteral("coreSetting-") + row.key;
    case GameOverrides::Kind::Console:
    case GameOverrides::Kind::Launcher: break;
    }
    return QStringLiteral("override-") + row.key;
}

QString numberText(const QVariant& value, bool integer)
{
    if (!value.isValid())
        return {};
    return integer ? QString::number(value.toLongLong()) : QString::number(value.toDouble());
}

}

// The card's rows come from GameOverrides::rows for the game's runner; a refresh sets each control's
// labels and choice.
void GameDetailsPage::refreshOverrides()
{
    if (!m_game.isValid())
        return;
    using GameOverrides::Kind;
    const QString id = m_game.titleId();
    const RunnerSpec* runner = m_s.emulator.runnerFor(m_game);
    const QList<GameOverrides::Row> rows = GameOverrides::rows(m_s.settings, id, runner);
    // XSEmu Reloaded: the ones larp's settings files hold, which its F10 menu changes too
    const QSet<QString> f10 = runner && LarpSettingsSync::inEffect(m_s.settings, *runner, m_s.runners.status(runner->id).installedVersion, id)
                                  ? LarpSettingsSync::covered(*runner, m_s.runners.status(runner->id).installedVersion)
                                  : QSet<QString>();

    // rows are kept while they stay the same from the top (InfoCard::reuse); from the first one that
    // changed on, they are built again
    Label* const consoleNote = m_consoleNote;
    Label* const presetNote = m_presetNote;
    m_consoleNote = nullptr;
    m_presetNote = nullptr;
    QList<QWidget*> controls;
    m_overrides->begin();
    QString group;
    for (int i = 0; i < rows.size(); ++i) {
        const GameOverrides::Row& row = rows[i];
        if (!row.group.isEmpty() && row.group != group && !m_overrides->reuse(row.group, QStringLiteral("#heading")))
            m_overrides->addHeading(row.group);
        group = row.group;
        const QString rowKey = row.key + (row.isNumber ? QStringLiteral("#number") : QString());
        const bool isConsole = row.kind == Kind::Console;
        const bool isPreset = row.key == QLatin1String("qualityPreset");
        if (i < m_overrideControls.size() && m_overrides->reuse(row.label, rowKey)) {
            controls << m_overrideControls[i];
            if (isConsole)
                m_consoleNote = consoleNote;
            if (isPreset)
                m_presetNote = presetNote;
            continue;
        }
        QWidget* control = nullptr;
        if (row.isNumber) {
            auto* field = new QLineEdit;
            field->setProperty("framed", true);
            field->setFixedWidth(170);
            connect(field, &QLineEdit::editingFinished, this, [this, i, field] {
                const QString text = field->text().trimmed();
                bool ok = true;
                const double n = QLocale::c().toDouble(text, &ok);
                if (text.isEmpty())
                    chooseOverride(i, {});
                else if (ok)
                    chooseOverride(i, n);
                else
                    QTimer::singleShot(0, this, &GameDetailsPage::refreshOverrides);
            });
            control = field;
        } else {
            auto* seg = new SegmentedControl(row.labels);
            connect(seg, &SegmentedControl::currentChanged, this, [this, i](int index) {
                if (i < m_overrideRows.size() && index >= 0 && index < m_overrideRows[i].values.size())
                    chooseOverride(i, QVariant(m_overrideRows[i].values[index]));
            });
            control = seg;
        }
        control->setObjectName(overrideObjectName(row));
        control->setToolTip(row.help);
        Label* note = nullptr;
        if (isConsole || isPreset) {
            note = new Label({}, Label::Style::Caption, Theme::Role::Text3);
            note->setWordWrap(true);
            (isConsole ? m_consoleNote : m_presetNote) = note;
        } else if ((row.kind == Kind::RunnerSetting && f10.contains(row.key))
                   || (row.kind == Kind::RunnerOption && f10.contains(row.key.section(QLatin1Char('/'), 2)))) {
            note = new Label(XT("Also changed in the F10 menu."), Label::Style::Caption, Theme::Role::Text3);
            note->setObjectName(QStringLiteral("f10Note"));
        }
        m_overrides->addRow(row.label, control, note, rowKey, Qt::AlignLeft)->setToolTip(row.help);
        controls << control;
    }
    addMemoryAssistant(runner);
    addLarpSyncNotice(runner);
    addStreamlineOffer(runner);
    addPcScan(runner);
    m_overrides->end();
    m_overrideControls = controls;
    m_overrideRows = rows;

    int count = 0;
    for (int i = 0; i < rows.size() && i < m_overrideControls.size(); ++i) {
        const GameOverrides::Row& row = rows[i];
        count += row.overridden() ? 1 : 0;
        if (auto* field = qobject_cast<QLineEdit*>(m_overrideControls[i])) {
            field->setPlaceholderText(row.numberDefault);
            if (!field->hasFocus())
                field->setText(numberText(row.number, row.integer));
            continue;
        }
        auto* seg = static_cast<SegmentedControl*>(m_overrideControls[i]);
        const QSignalBlocker quiet(seg);
        if (seg->items() != row.labels)
            seg->setItems(row.labels);
        seg->setCurrentIndex(row.current);
        seg->setEnabled(row.enabled);
        if (row.kind == Kind::Console) {
            const bool pinned = runner && runner->pinsConsole();
            const int pinnedIndex = pinned ? int(row.values.indexOf(QVariant(runner->consoleOnly))) : -1;
            for (int v = 0; v < row.values.size(); ++v)
                seg->setItemEnabled(v, !pinned || v == pinnedIndex);
            if (pinned && pinnedIndex > 0)
                seg->setCurrentIndex(pinnedIndex);
            m_consoleNote->setText(pinned ? XT("%1 supports %2 only, so this game always starts as %2.")
                                                .arg(runner->name, LaunchConfig::consoleLabel(runner->consoleOnly))
                                          : QString());
            m_consoleNote->setVisible(pinned);
        }
    }

    if (m_presetNote && !GraphicsPreset::supported()) {
        m_presetNote->setText(XT("Not in this XSEmu Core build yet"));
    } else if (m_presetNote) {
        if (const GraphicsPreset::Preset* preset = GraphicsPreset::find(m_s.settings.gameOverrides(id).value(QStringLiteral("qualityPreset")).toString()))
            m_presetNote->setText(XT("XCL_UPSCALER=dlss · XCL_DLSS_MODE=%1 · title memory %2 MB").arg(preset->dlssMode).arg(preset->titleMemoryMb));
        else
            m_presetNote->setText(XT("XCL_UPSCALER and XCL_DLSS_MODE unset"));
    }

    if (!m_overrideCount) {
        m_overrideCount = new Label({}, Label::Style::Caption, Theme::Role::Text3);
        m_overrideReset = new Button(XT("Use defaults"), Button::Variant::Link, Button::Size::Tiny);
        connect(m_overrideReset, &Button::clicked, this, [this] {
            // a choice stored refreshes the card, which replaces m_overrideRows: walk a copy
            const QList<GameOverrides::Row> shown = m_overrideRows;
            QStringList failed;
            for (const GameOverrides::Row& row : shown) {
                if (row.overridden() && !GameOverrides::choose(m_s.settings, m_game.titleId(), row, {}))
                    failed << row.label;
            }
            m_overrideError = failed.isEmpty() ? QString()
                                               : XT("Could not reset %1 in %2.")
                                                     .arg(failed.join(QStringLiteral(", ")), QDir::toNativeSeparators(Paths::coreSettingsToml(m_game.titleId())));
            QTimer::singleShot(0, this, &GameDetailsPage::refreshOverrides);
        });
        m_overrides->setTrailing({m_overrideCount, m_overrideReset});
    }
    m_overrideCount->setText(count == 0 ? XT("None") : count == 1 ? XT("1 override") : XT("%1 overrides").arg(count));
    m_overrideReset->setVisible(count > 0);

    const bool playingThis = m_s.emulator.isActive() && m_s.emulator.game().titleId() == id;
    QString note;
    if (playingThis)
        note = XT("Changes apply the next time %1 starts.").arg(m_game.title());
    else if (runner && runner->speaksCoreProtocol())
        note = XT("These choices apply when the game starts. The XSEmu Core reads its settings from %1, where changes made in F3 land too; Default leaves a setting at the Core's own value. The console goes there as console.profile.%2")
                   .arg(QDir::toNativeSeparators(Paths::coreSettingsToml(id)),
                        m_s.settings.coreSettingsSchema().isEmpty() ? XT(" The Core's other settings show here once it has started a game.") : QString());
    else if (runner && (!runner->options.isEmpty() || !runner->settings.isEmpty()))
        note = XT("%1 gets the console and these choices when the game starts. Default is %1's own value, or for a switch its setting on the Runners page.").arg(runner->name);
    else if (runner)
        note = XT("%1 gets the console when the game starts; it has no other choices to make per game.").arg(runner->name);
    else
        note = XT("Pick a runner for this game to start it; the runner gets the console when the game starts.");
    m_overridesNote->setText(m_overrideError.isEmpty() ? note : m_overrideError + QLatin1Char(' ') + note);
}

void GameDetailsPage::chooseOverride(int index, const QVariant& value)
{
    if (index < 0 || index >= m_overrideRows.size() || !m_game.isValid())
        return;
    const GameOverrides::Row row = m_overrideRows[index]; // storing it refreshes the card
    if (GameOverrides::choose(m_s.settings, m_game.titleId(), row, value)) {
        m_overrideError.clear();
    } else {
        m_overrideError = XT("Could not save %1 to %2.").arg(row.label, QDir::toNativeSeparators(Paths::coreSettingsToml(m_game.titleId())));
        if (index < m_overrideControls.size())
            m_overrideControls[index]->clearFocus(); // so the refresh puts the stored value back in a field
    }
    QTimer::singleShot(0, this, &GameDetailsPage::refreshOverrides);
}

// CRASHES (XSEmu Reloaded): what a third-party runner keeps about the game's crashes: larp's own
// record (crashes.log), the game's crash logs and the crash dumps beside them (RunnerReports).
void GameDetailsPage::refreshCrashes()
{
    const RunnerSpec* runner = m_game.isValid() ? m_s.emulator.runnerFor(m_game) : nullptr;
    const QString dir = runner && !runner->speaksCoreProtocol()
                            ? RunnerReports::titleDataDir(QDir(runner->homeDir()).filePath(QStringLiteral("data")), m_game.xboxTitleId)
                            : QString();
    // XSEmu Reloaded, plan 3: the last larp session's report (SessionReport), read from its logs at its end
    const QJsonObject report = runner && !runner->speaksCoreProtocol() ? SessionReport::load(Paths::launcherDataDir(), m_game.titleId()) : QJsonObject();
    m_crashCard->setVisible(!dir.isEmpty() || !report.isEmpty());
    if (dir.isEmpty() && report.isEmpty())
        return;
    const RunnerReports::CrashReport r = dir.isEmpty() ? RunnerReports::CrashReport() : RunnerReports::crashes(dir);
    // the crash doctor: the last run's exit code, its likely cause and a remedy that can be taken back
    const QVariantMap lastRun = m_s.settings.lastRun(m_game.titleId());
    const HardwareInfo& hw = m_s.hardware.info();
    GameTuning::Diagnosis diag;
    if (lastRun.contains(QStringLiteral("exitCode")))
        diag = GameTuning::diagnose(lastRun.value(QStringLiteral("exitCode")).toInt(), lastRun.value(QStringLiteral("runner"), runner->id).toString(),
                                    hw.gpuVendorId, hw.dedicatedVramBytes);
    // XSEmu Reloaded: experimental switches on during a crash, or a run that ended by itself at once
    if (lastRun.value(QStringLiteral("runner"), runner->id).toString() == runner->id)
        GameTuning::addRiskyOptions(diag, *runner, m_s.settings.runnerOptions(runner->id, m_game.titleId()), GameTuning::suspiciousRun(lastRun));
    const bool remedyApplied = GameTuning::applied(m_s.settings, m_game.titleId(), QStringLiteral("crash"));
    m_crashCard->begin();
    addSessionReport(report);
    addDeepDiagnosis(report);
    if (r.total == 0 && r.gameLogs.isEmpty() && r.dumps.isEmpty() && !diag.known() && !remedyApplied && report.isEmpty()) {
        m_crashCard->addText(XT("Recorded"), XT("None"), Theme::Role::Text3);
        QList<QWidget*> only;
        if (QWidget* back = undoSessionButton())
            only << back;
        m_crashCard->setTrailing(only);
        m_crashCard->end();
        return;
    }
    if (r.total > 0) {
        m_crashCard->addText(XT("Recorded"), r.lastLogged.isValid() ? XT("%1 in %2's record · last %3").arg(r.total).arg(runner->name, when(r.lastLogged))
                                                                   : XT("%1 in %2's record").arg(r.total).arg(runner->name));
        for (int i = 0; i < qMin<qsizetype>(3, r.kinds.size()); ++i)
            m_crashCard->addText(i == 0 ? XT("Most often") : QStringLiteral(" "), QStringLiteral("%1× %2").arg(r.kinds.at(i).count).arg(r.kinds.at(i).summary));
    }
    if (!r.gameLogs.isEmpty()) {
        const RunnerReports::GameLog& last = r.gameLogs.first();
        QString text = XT("%1 · newest %2").arg(r.gameLogs.size()).arg(when(last.at));
        if (!last.runningTime.isEmpty())
            text += QStringLiteral(" · ") + XT("after %1 of play").arg(last.runningTime);
        m_crashCard->addText(XT("Game's crash logs"), text);
    }
    if (!r.dumps.isEmpty())
        m_crashCard->addText(XT("Crash dumps"), XT("%1 files · %2").arg(r.dumps.size()).arg(Format::bytes(r.dumps.size() > 0 ? r.dumpBytes : 0)));
    if (diag.known() || remedyApplied)
        addCrashDoctor(diag, *runner, remedyApplied);
    // XSEmu Reloaded: what larp loaded in that session (mod menu, plugins, winmm.dll, the global folder)
    if (const QStringList loaded = lastRun.value(QStringLiteral("loaded")).toStringList(); !loaded.isEmpty() && (diag.known() || GameTuning::suspiciousRun(lastRun)))
        m_crashCard->addText(XT("Loaded that session"), loaded.join(QStringLiteral(" \u00B7 ")), Theme::Role::Text2);
    m_crashCard->end();

    QList<QWidget*> trailing;
    if (!report.isEmpty()) {
        // the report with the logs in a ZIP, as "Report a problem" makes it (nothing is sent)
        auto* save = new Button(XT("Save report"), Button::Variant::Link, Button::Size::Tiny);
        save->setObjectName(QStringLiteral("saveReport"));
        connect(save, &Button::clicked, this, &GameDetailsPage::reportProblem);
        trailing << save;
    }
    auto* open = new Button(XT("Open folder"), Button::Variant::Link, Button::Size::Tiny);
    open->setVisible(!dir.isEmpty());
    connect(open, &Button::clicked, this, [dir] {
        const QString temp = QDir(dir).filePath(QStringLiteral("temp"));
        QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(temp).isDir() ? temp : dir));
    });
    trailing << open;
    if (r.dumps.size() > 1) {
        auto* clean = new Button(XT("Clean up dumps"), Button::Variant::Link, Button::Size::Tiny);
        clean->setObjectName(QStringLiteral("cleanDumps"));
        const qint64 old = r.dumpBytes - r.dumps.first().bytes;
        const int count = int(r.dumps.size()) - 1;
        connect(clean, &Button::clicked, this, [this, dir, old, count] {
            auto* d = new Dialog(window(), 460);
            d->setObjectName(QStringLiteral("cleanDumpsDialog"));
            d->setTitle(XT("Clean up crash dumps"));
            auto* lead = new Label(XT("%1 older crash dumps (%2) go to the Recycle Bin. The newest stays, and the crash logs are kept.")
                                       .arg(count).arg(Format::bytes(old)),
                                   Label::Style::Small, Theme::Role::Text2);
            lead->setWordWrap(true);
            d->body()->addWidget(lead);
            auto* go = new Button(XT("Move to Recycle Bin"), Button::Variant::Primary, Button::Size::Small);
            auto* cancel = new Button(XT("Cancel"), Button::Variant::Secondary, Button::Size::Small);
            connect(cancel, &Button::clicked, d, &Dialog::dismiss);
            connect(go, &Button::clicked, d, [this, d, dir, lead] {
                qint64 freed = 0;
                QString error;
                if (RunnerReports::deleteOldDumps(dir, 1, &freed, &error)) {
                    d->dismiss();
                    refreshCrashes();
                } else {
                    lead->setText(error);
                    lead->setRole(Theme::Role::Danger);
                    refreshCrashes();
                }
            });
            d->addButton(cancel);
            d->addButton(go);
            d->open();
        });
        trailing << clean;
    }
    if (QWidget* back = undoSessionButton())
        trailing << back;
    m_crashCard->setTrailing(trailing);
}

// XSEmu Reloaded, plan 3: the rows of the last session's report on the "What happened" card: how it
// ended, the cause and how sure, the evidence read from larp's logs, and what to try. The remedies that
// change settings are the crash doctor's below (GameTuning), so they can be taken back.
void GameDetailsPage::addSessionReport(const QJsonObject& report)
{
    const SessionReport::Description d = SessionReport::describe(report);
    if (d.ended.isEmpty())
        return;
    const QDateTime at = QDateTime::fromString(report.value(QStringLiteral("at")).toString(), Qt::ISODate).toLocalTime();
    m_crashCard->addText(XT("Last session"), at.isValid() ? QStringLiteral("%1 \u00B7 %2").arg(when(at), d.ended) : d.ended);
    if (!d.cause.isEmpty()) {
        Label* cause = m_crashCard->addText(XT("Cause"), d.sure ? d.cause : XT("%1 (possible)").arg(d.cause), d.sure ? Theme::Role::Text : Theme::Role::Text2);
        cause->setToolTip(XT("Where this comes from: %1").arg(d.source));
    }
    for (int i = 0; i < d.evidence.size(); ++i)
        m_crashCard->addText(i == 0 ? XT("Evidence") : QStringLiteral(" "), d.evidence.at(i), Theme::Role::Text2);
    for (int i = 0; i < d.tries.size(); ++i)
        m_crashCard->addText(i == 0 ? XT("What to try") : QStringLiteral(" "), d.tries.at(i), Theme::Role::Text2);
    for (int i = 0; i < d.deep.size(); ++i)
        m_crashCard->addText(i == 0 ? XT("Deep diagnosis") : QStringLiteral(" "), d.deep.at(i), Theme::Role::Text2);
}

// XSEmu Reloaded, plan 6: the deep diagnosis of one session, offered after a crash with no clear cause or
// after stalls in two sessions in a row (DeepDiagnosis). Armed, it says so and can be called off.
void GameDetailsPage::addDeepDiagnosis(const QJsonObject& report)
{
    const QString id = m_game.titleId();
    if (DeepDiagnosis::armed(m_s.settings, id)) {
        auto* off = new Button(XT("Call it off"), Button::Variant::Link, Button::Size::Tiny);
        off->setObjectName(QStringLiteral("deepDiagnosisOff"));
        connect(off, &Button::clicked, this, [this, id] {
            DeepDiagnosis::disarm(m_s.settings, id);
            QTimer::singleShot(0, this, &GameDetailsPage::refreshCrashes);
        });
        auto* what = new Label(XT("On for the next session; it turns itself off when the session ends."), Label::Style::Caption, Theme::Role::Text3);
        what->setWordWrap(true);
        m_crashCard->addRow(XT("Deep diagnosis"), off, what, QStringLiteral("#deepArmed"), Qt::AlignLeft);
        return;
    }
    const QJsonObject previous = SessionReport::load(Paths::launcherDataDir(), id, true);
    const DeepDiagnosis::Offer offer = DeepDiagnosis::pending(m_s.settings, id, report, previous);
    if (offer == DeepDiagnosis::Offer::None)
        return;
    auto* buttons = new QWidget;
    auto* row = new QHBoxLayout(buttons);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(8);
    auto* go = new Button(XT("Diagnose the next session"), Button::Variant::Secondary, Button::Size::Small);
    go->setObjectName(QStringLiteral("deepDiagnosisOn"));
    go->setToolTip(DeepDiagnosis::costText());
    connect(go, &Button::clicked, this, [this, id] {
        DeepDiagnosis::arm(m_s.settings, id);
        if (DeepDiagnosis::offerPermission(m_s.settings, PerfLogGroup::membership()))
            offerPerfLogGroup();
        QTimer::singleShot(0, this, &GameDetailsPage::refreshCrashes);
    });
    auto* later = new Button(XT("Not now"), Button::Variant::Link, Button::Size::Tiny);
    later->setObjectName(QStringLiteral("deepDiagnosisLater"));
    connect(later, &Button::clicked, this, [this, id, report] {
        DeepDiagnosis::decline(m_s.settings, id, report);
        QTimer::singleShot(0, this, &GameDetailsPage::refreshCrashes);
    });
    row->addWidget(go);
    row->addWidget(later);
    row->addStretch(1);
    auto* what = new Label(DeepDiagnosis::offerText(offer) + QLatin1Char(' ') + DeepDiagnosis::costText(), Label::Style::Caption, Theme::Role::Text3);
    what->setWordWrap(true);
    m_crashCard->addRow(XT("Deep diagnosis"), buttons, what, QStringLiteral("#deepOffer"), Qt::AlignLeft);
}

// The first time: Performance Log Users, so the diagnosis can see how the frames reach the screen. Said
// in full before Windows asks; asked once, and the diagnosis runs without it too.
void GameDetailsPage::offerPerfLogGroup()
{
    m_s.settings.setPerfLogOffered(true);
    auto* d = new Dialog(window(), 520);
    d->setObjectName(QStringLiteral("perfLogDialog"));
    d->setTitle(XT("See how the frames reach the screen?"));
    auto* lead = new Label(DeepDiagnosis::permissionText(), Label::Style::Small, Theme::Role::Text2);
    lead->setWordWrap(true);
    d->body()->addWidget(lead);
    auto* add = new Button(XT("Add me (Windows asks)"), Button::Variant::Primary, Button::Size::Small);
    add->setObjectName(QStringLiteral("perfLogAdd"));
    auto* skip = new Button(XT("Not now"), Button::Variant::Secondary, Button::Size::Small);
    connect(skip, &Button::clicked, d, &Dialog::dismiss);
    const QString id = m_game.titleId();
    connect(add, &Button::clicked, d, [this, d, lead, add, skip, id] {
        add->setEnabled(false);
        lead->setText(XT("Waiting for Windows' permission prompt…"));
        QPointer<Dialog> dialog(d);
        DeepDiagnosis::joinPerfLog(m_s.runnerSetup.elevator(), QCoreApplication::applicationFilePath(), tuningLog(), id, d,
                                   [dialog, lead, add, skip](bool ok, const QString& error) {
                                       if (!dialog)
                                           return;
                                       lead->setText(ok ? XT("Done. It works from your next sign-in to Windows; until then the diagnosis runs without that measurement.")
                                                        : XT("Not added: %1. The diagnosis runs without that measurement.").arg(error));
                                       lead->setRole(ok ? Theme::Role::Text2 : Theme::Role::Danger);
                                       add->hide();
                                       skip->setText(XT("Close"));
                                   });
    });
    d->addButton(skip);
    d->addButton(add);
    d->open();
}

// XSEmu Reloaded: "Back to before the last session" (SessionCheckpoint): the per-game settings, the
// mods and the saves as they were when the last Play started. Shown while there is a note of it.
QWidget* GameDetailsPage::undoSessionButton()
{
    const SessionCheckpoint::Checkpoint c = SessionCheckpoint::load(Paths::launcherDataDir(), m_game.titleId());
    if (!c.valid())
        return nullptr;
    auto* back = new Button(XT("Back to before the last session"), Button::Variant::Link, Button::Size::Tiny);
    back->setObjectName(QStringLiteral("undoSession"));
    back->setToolTip(XT("Puts this game's settings, its mods and its saves back as they were when the session of %1 started.")
                         .arg(QLocale().toString(c.at, QLocale::ShortFormat)));
    connect(back, &Button::clicked, this, [this, c] {
        auto* d = new Dialog(window(), 500);
        d->setObjectName(QStringLiteral("undoSessionDialog"));
        d->setTitle(XT("Back to before the last session"));
        auto* lead = new Label(XT("This game's settings, its mods (which are on and their order) and its saves go back to how they were when the session of %1 started. "
                                  "The saves as they are now are copied to the save history first, so this can be undone from the Saves page. "
                                  "The runner's NVIDIA driver profile is not changed.")
                                   .arg(QLocale().toString(c.at, QLocale::ShortFormat)),
                               Label::Style::Small, Theme::Role::Text2);
        lead->setWordWrap(true);
        d->body()->addWidget(lead);
        if (c.saveSnapshot.isEmpty()) {
            auto* none = new Label(XT("No copy of the saves was taken before that session, so the saves stay as they are."), Label::Style::Small, Theme::Role::Text3);
            none->setWordWrap(true);
            d->body()->addWidget(none);
        }
        auto* go = new Button(XT("Put it back"), Button::Variant::Primary, Button::Size::Small);
        auto* cancel = new Button(XT("Cancel"), Button::Variant::Secondary, Button::Size::Small);
        connect(cancel, &Button::clicked, d, &Dialog::dismiss);
        connect(go, &Button::clicked, d, [this, d, c, lead, go] {
            if (m_s.emulator.isActive() && m_s.emulator.game().titleId() == m_game.titleId()) {
                lead->setText(XT("Close the game first."));
                lead->setRole(Theme::Role::Danger);
                return;
            }
            QString error;
            SessionCheckpoint::Result result;
            const bool ok = SessionCheckpoint::restore(m_s.settings, ModLibrary(Paths::modsDir()), Paths::launcherDataDir(), m_game.titleId(), c, &result, &error);
            if (ok) {
                d->dismiss();
            } else {
                lead->setText(error);
                lead->setRole(Theme::Role::Danger);
                go->setEnabled(false);
            }
            QTimer::singleShot(0, this, [this] { refreshCrashes(); refreshOverrides(); });
        });
        d->addButton(cancel);
        d->addButton(go);
        d->open();
    });
    return back;
}

// XSEmu Reloaded: the crash doctor's rows on the Crashes card: the cause of the last crash, what the
// remedy changes, and its buttons (apply or take back the per-game changes, the NVIDIA driver profile).
void GameDetailsPage::addCrashDoctor(const GameTuning::Diagnosis& diag, const RunnerSpec& runner, bool applied)
{
    const QString id = m_game.titleId();
    if (diag.known()) {
        if (diag.cause == GameTuning::Cause::RiskyOptions)
            m_crashCard->addText(XT("Last run"), diag.exitCode == 0 ? XT("%1: the game closed soon after it started").arg(diag.title)
                                                                    : QStringLiteral("%1 (%2)").arg(diag.title, Format::exitCode(diag.exitCode)));
        else
            m_crashCard->addText(XT("Last crash"), QStringLiteral("%1 (%2)").arg(diag.title, Format::exitCode(diag.exitCode)));
        m_crashCard->addText(XT("Likely cause"), diag.explanation, Theme::Role::Text2);
    }
    if (diag.checkGraphicsFile) {
        const GameTuning::GraphicsFile f = GameTuning::graphicsFile(m_game.folder);
        using S = GameTuning::GraphicsFile::State;
        m_crashCard->addText(QString::fromLatin1(GameTuning::kGraphicsFileName),
                             f.state == S::Right       ? XT("Found, and the size is right")
                             : f.state == S::WrongSize ? XT("%1 bytes: it must be %2").arg(QLocale::c().toString(f.bytes), QLocale::c().toString(GameTuning::kGraphicsFileBytes))
                                                       : XT("Not found in the game folder"),
                             f.state == S::Right ? Theme::Role::Text : Theme::Role::Danger);
    }
    if (diag.clearCache)
        m_crashCard->addText(XT("Cache"), XT("Clear %1's cache on the Runners page: a backup is made first, and the next start builds the shaders again.").arg(runner.name),
                             Theme::Role::Text2);

    QList<GameTuning::Change> changes = diag.changes;
    if (!diag.otherRunner.isEmpty() && m_s.runners.isRunnable(diag.otherRunner))
        changes << GameTuning::Change{QStringLiteral("runner"), diag.otherRunner};
    else if (!diag.otherRunner.isEmpty())
        m_crashCard->addText(XT("Runner"), XT("Install %1 on the Runners page: LarpCity's build for AMD cards.").arg(Runners::find(diag.otherRunner) ? Runners::find(diag.otherRunner)->name : diag.otherRunner),
                             Theme::Role::Text2);

    auto* buttons = new QWidget;
    auto* row = new QHBoxLayout(buttons);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(8);
    if (applied) {
        auto* undo = new Button(XT("Undo the remedy"), Button::Variant::Secondary, Button::Size::Small);
        undo->setObjectName(QStringLiteral("undoRemedy"));
        connect(undo, &Button::clicked, this, [this, id] {
            QStringList kept;
            GameTuning::undo(m_s.settings, id, QStringLiteral("crash"), &kept);
            QTimer::singleShot(0, this, [this] { refreshCrashes(); refreshOverrides(); });
        });
        row->addWidget(undo);
    } else if (!changes.isEmpty() && !GameTuning::inEffect(m_s.settings, id, changes)) {
        auto* go = new Button(XT("Apply the remedy"), Button::Variant::Primary, Button::Size::Small);
        go->setObjectName(QStringLiteral("applyRemedy"));
        go->setToolTip(remedyText(changes));
        connect(go, &Button::clicked, this, [this, id, changes] {
            GameTuning::apply(m_s.settings, id, QStringLiteral("crash"), changes);
            QTimer::singleShot(0, this, [this] { refreshCrashes(); refreshOverrides(); });
        });
        row->addWidget(go);
    }
    if (diag.nvidiaProfile) {
        for (const RunnerSpec::SetupStep& step : runner.setup) {
            if (step.gpu != RunnerSpec::Vendor::Nvidia || m_s.runnerSetup.state(runner.id, step.key).settled())
                continue;
            auto* set = new Button(step.action, Button::Variant::Secondary, Button::Size::Small);
            set->setObjectName(QStringLiteral("remedySetup"));
            connect(set, &Button::clicked, this, [this, runner, step] {
                m_s.runnerSetup.run(runner, step, RunnerSetup::Mode::Apply, true, [this](const RunnerSetup::Result&) { refreshCrashes(); });
            });
            row->addWidget(set);
        }
    }
    row->addStretch(1);
    const QList<GameTuning::Change> shown = applied ? GameTuning::appliedChanges(m_s.settings, id, QStringLiteral("crash")) : changes;
    auto* what = new Label(shown.isEmpty() ? QString() : (applied ? XT("In effect: %1") : XT("Changes: %1")).arg(remedyText(shown)), Label::Style::Caption, Theme::Role::Text3);
    what->setWordWrap(true);
    m_crashCard->addRow(XT("Remedy"), buttons, what, QStringLiteral("#doctor"), Qt::AlignLeft);
}

// "Series S, lower stream budget, texture memory kept 512 MB"
QString GameDetailsPage::remedyText(const QList<GameTuning::Change>& changes) const
{
    QStringList out;
    for (const GameTuning::Change& c : changes) {
        if (c.key == QLatin1String("device_type"))
            out << (c.value.toString() == QLatin1String("lockhart") ? QStringLiteral("Series S") : XT("Series X"));
        else if (c.key == QLatin1String("keptMips"))
            out << XT("texture memory kept %1 MB").arg(c.value.toString());
        else if (c.key == QLatin1String("runner"))
            out << XT("runs with %1").arg(Runners::find(c.value.toString()) ? Runners::find(c.value.toString())->name : c.value.toString());
        else if (c.key.endsWith(QLatin1String("/streamBudget")))
            out << XT("lower stream budget (2000 MB)");
        else if (c.key.endsWith(QLatin1String("/compilerGuard")))
            out << XT("shader compiler guard");
        else
            out << c.key;
    }
    return out.join(QStringLiteral(", "));
}

// XSEmu Reloaded: the memory assistant's row at the end of the Per-game overrides card: what the card's
// video memory suggests, applied as one change that can be taken back.
void GameDetailsPage::addMemoryAssistant(const RunnerSpec* runner)
{
    if (!runner || runner->speaksCoreProtocol() || !m_s.hardware.ready())
        return;
    const QString id = m_game.titleId();
    // a game that runs as a Series X gets the Series X balance at its start instead of a move to Series S
    if (m_s.settings.seriesXBalance() && LaunchConfig::deviceType(m_s.settings, id, *runner) == QLatin1String("anaconda")
        && !GameTuning::applied(m_s.settings, id, QStringLiteral("vram"))) {
        GameTuning::SeriesXPc pc{m_s.hardware.info().dedicatedVramBytes, m_s.hardware.info().totalRamBytes, 0, 0};
        if (PcScan::Result scan; PcScan::load(Paths::launcherDataDir(), &scan)) {
            pc.displayWidth = scan.display.width;
            pc.displayHeight = scan.display.height;
        }
        const QString source = QString::fromLatin1(GameTuning::kSeriesXSource);
        const bool inEffect = GameTuning::applied(m_s.settings, id, source);
        const GameTuning::VramAdvice balance = GameTuning::seriesXBalance(*runner, pc, m_s.settings.runnerOptions(runner->id, id));
        if (!inEffect && !balance.any())
            return;
        auto* note = new Label(inEffect ? XT("In effect: %1").arg(remedyText(GameTuning::appliedChanges(m_s.settings, id, source)))
                                        : balance.summary + QLatin1Char(' ') + XT("Applied when the game starts; a value you choose yourself stays."),
                               Label::Style::Caption, Theme::Role::Text3);
        note->setWordWrap(true);
        m_overrides->addRow(XT("Series X balance"), new QWidget, note, QStringLiteral("#seriesx"), Qt::AlignLeft);
        return;
    }
    const GameTuning::VramAdvice advice = GameTuning::vramAdvice(m_s.hardware.info().dedicatedVramBytes, runner->id);
    const bool applied = GameTuning::applied(m_s.settings, id, QStringLiteral("vram"));
    if (!advice.any() && !applied)
        return;
    auto* box = new QWidget;
    auto* row = new QHBoxLayout(box);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(8);
    Button* b = nullptr;
    if (applied) {
        b = new Button(XT("Undo"), Button::Variant::Secondary, Button::Size::Small);
        connect(b, &Button::clicked, this, [this, id] {
            GameTuning::undo(m_s.settings, id, QStringLiteral("vram"));
            QTimer::singleShot(0, this, &GameDetailsPage::refreshOverrides);
        });
    } else if (!GameTuning::inEffect(m_s.settings, id, advice.changes)) {
        b = new Button(XT("Apply"), Button::Variant::Secondary, Button::Size::Small);
        const QList<GameTuning::Change> changes = advice.changes;
        connect(b, &Button::clicked, this, [this, id, changes] {
            GameTuning::apply(m_s.settings, id, QStringLiteral("vram"), changes);
            QTimer::singleShot(0, this, &GameDetailsPage::refreshOverrides);
        });
    }
    if (b) {
        b->setObjectName(QStringLiteral("memoryAssistant"));
        row->addWidget(b);
    }
    row->addStretch(1);
    auto* note = new Label(applied ? XT("In effect: %1").arg(remedyText(GameTuning::appliedChanges(m_s.settings, id, QStringLiteral("vram")))) : advice.summary,
                           Label::Style::Caption, Theme::Role::Text3);
    note->setWordWrap(true);
    m_overrides->addRow(XT("Memory assistant"), box, note, QStringLiteral("#vram"), Qt::AlignLeft);
}

// XSEmu Reloaded, plan 4: the This PC row at the end of the Per-game overrides card. Opening a larp
// game's details looks, in the background, whether the PC changed since its last scan (the GPU, its
// driver, the RAM or the monitor) and scans it again only then; "Analyze my PC" scans now and shows it.
void GameDetailsPage::addPcScan(const RunnerSpec* runner)
{
    m_pcScanNote = nullptr;
    if (!runner || runner->speaksCoreProtocol() || !m_s.hardware.ready())
        return;
    if (m_pcScanFor != m_game.titleId() && !m_s.pcScanner.scanning()) {
        const PcScan::Where where{m_game.folder, m_s.runners.cachePath(runner->id)};
        if (m_s.pcScanner.start(m_s.hardware.info(), where, false))
            m_pcScanFor = m_game.titleId();
    }
    auto* box = new QWidget;
    auto* row = new QHBoxLayout(box);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(8);
    auto* b = new Button(XT("Analyze my PC"), Button::Variant::Secondary, Button::Size::Small);
    b->setObjectName(QStringLiteral("analyzePc"));
    connect(b, &Button::clicked, this, [this] { openPcScan(true); });
    row->addWidget(b);
    row->addStretch(1);
    m_pcScanNote = new Label(pcScanNote(), Label::Style::Caption, Theme::Role::Text3);
    m_pcScanNote->setObjectName(QStringLiteral("pcScanNote"));
    m_pcScanNote->setWordWrap(true);
    m_overrides->addRow(XT("This PC"), box, m_pcScanNote, QStringLiteral("#pcscan"), Qt::AlignLeft);
}

QString GameDetailsPage::pcScanNote() const
{
    if (m_s.pcScanner.scanning())
        return XT("Analyzing this PC…");
    if (m_s.pcScanner.hasResult() && m_s.pcScanner.result().scannedAt.isValid()) {
        QString note = XT("Analyzed %1").arg(lowerFirst(Format::ago(m_s.pcScanner.result().scannedAt.toLocalTime())));
        int n = 0;
        const RunnerSpec* runner = m_s.emulator.runnerFor(m_game);
        if (runner && !runner->speaksCoreProtocol()) {
            const auto ps = TuningRules::propose(TuningRules::builtIn(), tuningInputs(runner),
                                                 const_cast<GameDetailsPage*>(this)->tuningLog().dismissed(m_game.titleId()));
            for (const TuningRules::Proposal& p : ps)
                n += p.advice() ? 0 : 1;
        }
        if (n)
            note += QStringLiteral(" · ") + (n == 1 ? XT("1 suggested change") : XT("%1 suggested changes").arg(n));
        return note;
    }
    return XT("The monitor, CPU, memory, disks, power plan and Windows' gaming settings, read without changing anything.");
}

TuningLog::Log& GameDetailsPage::tuningLog()
{
    if (!m_tuningLog)
        m_tuningLog = std::make_unique<TuningLog::Log>(TuningLog::defaultPath());
    return *m_tuningLog;
}

TuningRules::Inputs GameDetailsPage::tuningInputs(const RunnerSpec* runner) const
{
    TuningRules::Inputs in;
    const HardwareInfo hw = m_s.hardware.info();
    in.gpuVendorId = hw.gpuVendorId;
    in.vramBytes = hw.dedicatedVramBytes;
    in.ramBytes = hw.totalRamBytes;
    if (m_s.pcScanner.hasResult()) {
        in.scan = m_s.pcScanner.result();
        in.scanned = in.scan.scannedAt.isValid();
    }
    in.runner = runner;
    const QString id = m_game.titleId();
    if (runner)
        in.options = m_s.settings.runnerOptions(runner->id, id);
    in.overrides = m_s.settings.gameOverrides(id);
    in.defaultConsole = m_s.settings.defaultDeviceType();
    in.barAutoHide = m_s.settings.windowGameBarAutoHide();
    for (bool previous : {false, true}) {
        const QJsonObject r = SessionReport::load(Paths::launcherDataDir(), id, previous);
        if (!r.isEmpty())
            in.reports << r;
    }
    return in;
}

void GameDetailsPage::openPcScan(bool asked)
{
    const RunnerSpec* runner = m_s.emulator.runnerFor(m_game);
    auto* d = new Dialog(window(), 620);
    d->setObjectName(QStringLiteral("pcScanDialog"));
    d->setTitle(XT("This PC"));
    auto* lines = new QVBoxLayout;
    lines->setSpacing(8);
    d->body()->addLayout(lines);
    const auto fill = [this, lines] {
        while (QLayoutItem* item = lines->takeAt(0)) {
            delete item->widget();
            delete item;
        }
        if (m_s.pcScanner.scanning() || !m_s.pcScanner.hasResult()) {
            lines->addWidget(new Label(m_s.pcScanner.scanning() ? XT("Analyzing this PC…") : XT("Close the game first."),
                                       Label::Style::Small, Theme::Role::Text3));
            return;
        }
        QList<PcCheck::Item> items = PcCheck::check(m_s.hardware.info(), PcCheck::current());
        items += PcCheck::scanItems(m_s.pcScanner.result());
        for (const PcCheck::Item& item : items) {
            auto* line = new QWidget;
            auto* lv = new QVBoxLayout(line);
            lv->setContentsMargins(0, 0, 0, 0);
            lv->setSpacing(2);
            const Theme::Role role = item.level == PcCheck::Item::Level::Warn ? Theme::Role::Warning
                                   : item.level == PcCheck::Item::Level::Note ? Theme::Role::Text
                                                                              : Theme::Role::Success;
            lv->addWidget(new Label(item.title, Label::Style::SmallMedium, role));
            if (!item.detail.isEmpty()) {
                auto* detail = new Label(item.detail, Label::Style::Caption, Theme::Role::Text3);
                detail->setWordWrap(true);
                lv->addWidget(detail);
            }
            lines->addWidget(line);
        }
        // XSEmu Reloaded, plan 5: what Reloaded proposes for this game, and what it changed
        const RunnerSpec* r = m_s.emulator.runnerFor(m_game);
        if (r && !r->speaksCoreProtocol()) {
            auto* panel = new TuningPanel(m_s.settings, m_s.runnerSetup, tuningLog(), m_game.titleId(),
                                          [this, r] { return tuningInputs(r); });
            connect(panel, &TuningPanel::changed, this, [this] {
                if (m_pcScanNote)
                    m_pcScanNote->setText(pcScanNote());
                QTimer::singleShot(0, this, &GameDetailsPage::refreshOverrides);
            });
            lines->addSpacing(8);
            lines->addWidget(panel);
        }
    };
    if (asked && runner && m_s.hardware.ready())
        m_s.pcScanner.start(m_s.hardware.info(), {m_game.folder, m_s.runners.cachePath(runner->id)}, true);
    fill();
    connect(&m_s.pcScanner, &PcScanner::finished, d, fill);
    auto* close = new Button(XT("Close"), Button::Variant::Secondary, Button::Size::Small);
    connect(close, &Button::clicked, d, &Dialog::dismiss);
    d->addButton(close);
    d->open();
}

// XSEmu Reloaded: once larp's settings moved into its own files (LarpSettingsSync::migrateOnce), a
// row says so, with Undo (the files and the game's choices as they were) until the player hides it.
// XSEmu Reloaded: larp's Streamline frame generation and its MFG unlocker need NVIDIA Streamline, which
// no larp package carries. While this game's choices need it and larp lacks it, on an NVIDIA card only,
// one line offers it with its size; nothing is fetched without that yes (Streamline.h).
void GameDetailsPage::addStreamlineOffer(const RunnerSpec* runner)
{
    if (!runner || !runner->streamline.present())
        return;
    const QString id = m_game.titleId();
    const QString exe = m_s.runners.status(runner->id).executable;
    const bool downloading = m_streamline && m_streamline->running();
    if (!downloading && m_streamlineDeclined.contains(id))
        return;
    if (!downloading
        && !Streamline::shouldOffer(*runner, exe, m_s.hardware.info().gpuVendorId, m_s.settings.runnerOptions(runner->id, id), m_s.settings.gameOverrides(id)))
        return;
    const RunnerSpec::StreamlinePin pin = runner->streamline;
    const QString rowKey = QStringLiteral("#streamline");
    if (downloading) {
        auto* box = new QWidget;
        auto* row = new QHBoxLayout(box);
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(8);
        auto* text = new Label(XT("Downloading NVIDIA Streamline… %1%").arg(m_streamlinePercent), Label::Style::Small, Theme::Role::Text2);
        text->setObjectName(QStringLiteral("streamlineProgress"));
        row->addWidget(text, 1);
        auto* cancel = new Button(XT("Cancel"), Button::Variant::Link, Button::Size::Small);
        cancel->setObjectName(QStringLiteral("streamlineCancel"));
        connect(cancel, &Button::clicked, this, [this] {
            if (m_streamline)
                m_streamline->cancel();
        });
        row->addWidget(cancel);
        m_overrides->addRow(XT("NVIDIA Streamline"), box, nullptr, rowKey + QStringLiteral("#downloading"), Qt::AlignLeft);
        return;
    }
    const QString sizeMb = QString::number(qRound(double(pin.size) / (1024.0 * 1024.0)));
    auto* offer = new OfferLine(XT("Needs NVIDIA Streamline (%1 MB, from NVIDIA). Download it?").arg(sizeMb), XT("Download"));
    offer->setObjectName(QStringLiteral("streamlineOffer"));
    offer->noButton()->setText(XT("Not now"));
    Label* note = nullptr;
    if (!m_streamlineResult.isEmpty()) {
        note = new Label(m_streamlineResult, Label::Style::Caption, Theme::Role::Text3);
        note->setObjectName(QStringLiteral("streamlineError"));
        note->setWordWrap(true);
    } else {
        note = new Label(XT("larp's Streamline frame generation and the MFG unlocker need it; larp's package does not include it."),
                         Label::Style::Caption, Theme::Role::Text3);
        note->setWordWrap(true);
    }
    const QString runnerId = runner->id;
    connect(offer, &OfferLine::accepted, this, [this, pin, exe, runnerId] {
        if (m_s.emulator.isActive()) {
            m_streamlineResult = XT("Close the game first: larp uses these files while it runs.");
            QTimer::singleShot(0, this, &GameDetailsPage::refreshOverrides);
            return;
        }
        m_streamlineResult.clear();
        m_streamlinePercent = 0;
        auto* install = new StreamlineInstall(pin, Streamline::folderFor(exe), Paths::runnerDir(runnerId), this);
        m_streamline = install;
        connect(install, &StreamlineInstall::progress, this, [this](qint64 done, qint64 total) {
            const int percent = total > 0 ? int(done * 100 / total) : 0;
            if (percent == m_streamlinePercent)
                return;
            m_streamlinePercent = percent;
            if (auto* text = findChild<Label*>(QStringLiteral("streamlineProgress")))
                text->setText(XT("Downloading NVIDIA Streamline… %1%").arg(percent));
        });
        connect(install, &StreamlineInstall::finished, this, [this, install](bool ok, const QString& error) {
            m_streamlineResult = ok ? QString() : error;
            install->deleteLater();
            QTimer::singleShot(0, this, &GameDetailsPage::refreshOverrides);
        });
        install->start();
        QTimer::singleShot(0, this, &GameDetailsPage::refreshOverrides);
    });
    // "Not now": not again for this game until the launcher starts again; the choice that needs it stays
    connect(offer, &OfferLine::declined, this, [this, id] {
        m_streamlineDeclined.insert(id);
        QTimer::singleShot(0, this, &GameDetailsPage::refreshOverrides);
    });
    m_overrides->addRow(XT("NVIDIA Streamline"), offer, note, rowKey, Qt::AlignLeft);
}

void GameDetailsPage::addLarpSyncNotice(const RunnerSpec* runner)
{
    if (!runner || !LarpSettingsSync::appliesTo(runner->id))
        return;
    const QString id = m_game.titleId();
    const QString runnerId = runner->id;
    QVariantMap state = m_s.settings.larpFileSync(runnerId, id);
    if (state.value(QStringLiteral("declined")).toBool()) {
        // after Undo: as before, with a quiet way back
        auto* back = new Button(XT("Keep them in larp's files from the next Play"), Button::Variant::Link, Button::Size::Small);
        back->setObjectName(QStringLiteral("reactivateLarpSync"));
        connect(back, &Button::clicked, this, [this, runnerId, id] {
            LarpSettingsSync::reactivate(m_s.settings, runnerId, id);
            QTimer::singleShot(0, this, &GameDetailsPage::refreshOverrides);
        });
        auto* note = new Label(XT("This game's larp settings go as environment variables, as before: the F10 menu does not see the launcher's choices."),
                               Label::Style::Caption, Theme::Role::Text3);
        note->setWordWrap(true);
        m_overrides->addRow(XT("larp's settings"), back, note, QStringLiteral("#larpSyncOff"), Qt::AlignLeft);
        return;
    }
    if (!state.value(QStringLiteral("notice")).toBool())
        return;
    const QString titleData = RunnerReports::titleDataDir(QDir(runner->homeDir()).filePath(QStringLiteral("data")), m_game.xboxTitleId);
    auto* box = new QWidget;
    auto* row = new QHBoxLayout(box);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(8);
    const bool playing = m_s.emulator.isActive() && m_s.emulator.game().titleId() == id;
    if (!titleData.isEmpty()) {
        auto* undo = new Button(XT("Undo"), Button::Variant::Secondary, Button::Size::Small);
        undo->setObjectName(QStringLiteral("undoLarpSync"));
        undo->setEnabled(!playing); // the files are written only with the game closed
        connect(undo, &Button::clicked, this, [this, runnerId, id, titleData] {
            QString why;
            if (!LarpSettingsSync::undoMigration(m_s.settings, runnerId, id, titleData, &why))
                m_overrideError = why;
            QTimer::singleShot(0, this, &GameDetailsPage::refreshOverrides);
        });
        row->addWidget(undo);
    }
    auto* hide = new Button(XT("Got it"), Button::Variant::Link, Button::Size::Small);
    hide->setObjectName(QStringLiteral("hideLarpSync"));
    connect(hide, &Button::clicked, this, [this, runnerId, id] {
        QVariantMap s = m_s.settings.larpFileSync(runnerId, id);
        s.insert(QStringLiteral("notice"), false);
        m_s.settings.setLarpFileSync(runnerId, id, s);
        QTimer::singleShot(0, this, &GameDetailsPage::refreshOverrides);
    });
    row->addWidget(hide);
    row->addStretch(1);
    auto* note = new Label(XT("larp's settings are now kept in one place: what you change in the F10 menu shows here, and the other way round."),
                           Label::Style::Caption, Theme::Role::Text3);
    note->setWordWrap(true);
    m_overrides->addRow(XT("larp's settings"), box, note, QStringLiteral("#larpSync"), Qt::AlignLeft);
}

// XSEmu Reloaded: the game as a non-Steam shortcut that starts this launcher with --play <title id>
// (SteamShortcuts.h). Nothing is written while Steam is open, and only after the player confirmed.
void GameDetailsPage::addToSteam()
{
    const Game game = m_game;
    const QString steam = SteamShortcuts::steamDir();
    const QStringList users = SteamShortcuts::users(steam);
    auto* d = new Dialog(window(), 520);
    d->setObjectName(QStringLiteral("addToSteamDialog"));
    d->setTitle(XT("Add %1 to Steam").arg(game.title()));
    const auto text = [d](const QString& t, Theme::Role role = Theme::Role::Text2) {
        auto* l = new Label(t, Label::Style::Small, role);
        l->setWordWrap(true);
        d->body()->addWidget(l);
        return l;
    };
    auto* cancel = new Button(XT("Cancel"), Button::Variant::Secondary, Button::Size::Small);
    connect(cancel, &Button::clicked, d, &Dialog::dismiss);
    d->addButton(cancel);
    if (users.isEmpty()) {
        text(steam.isEmpty() ? XT("Steam is not installed on this PC, or it has not been opened yet.")
                             : XT("Steam has no signed-in user on this PC yet. Open Steam and sign in once, then try again."));
        d->open();
        return;
    }
    const QString userDir = users.first();
    text(XT("Steam gets a shortcut named %1 that opens XSEmu Reloaded and plays this game, with its artwork. It goes into %2, and the file as it was is kept beside it as shortcuts.vdf.xsemu.bak.")
             .arg(game.title(), QDir::toNativeSeparators(QDir(userDir).filePath(QStringLiteral("config/shortcuts.vdf")))));
    if (users.size() > 1)
        text(XT("This PC has %1 Steam users; the shortcut goes to the one signed in last.").arg(users.size()), Theme::Role::Text3);
    auto* status = text(QString(), Theme::Role::Warning);
    auto* add = new Button(XT("Add to Steam"), Button::Variant::Primary, Button::Size::Small);
    add->setObjectName(QStringLiteral("addToSteam"));
    const auto checkSteam = [status, add] {
        const bool open = SteamShortcuts::steamRunning();
        status->setText(open ? XT("Steam is open. Close it (Steam → Exit) first: Steam rewrites its shortcuts when it quits.") : QString());
        status->setVisible(open);
        add->setEnabled(!open);
    };
    checkSteam();
    // Steam closing is noticed while the dialog is open, once every two seconds
    auto* poll = new QTimer(d);
    poll->setInterval(2000);
    connect(poll, &QTimer::timeout, d, checkSteam);
    poll->start();
    connect(add, &Button::clicked, d, [this, game, userDir, status, poll, add, cancel] {
        const QString exe = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
        SteamShortcuts::Shortcut sc;
        sc.appName = game.title();
        sc.exe = QLatin1Char('"') + exe + QLatin1Char('"');
        sc.startDir = QLatin1Char('"') + QDir::toNativeSeparators(QCoreApplication::applicationDirPath()) + QLatin1Char('"');
        sc.icon = QDir::toNativeSeparators(m_s.covers.artPath(game.titleId(), CoverCache::Kind::Icon));
        sc.launchOptions = QStringLiteral("%1 %2").arg(QLatin1String(SteamShortcuts::kPlay), game.titleId());
        SteamShortcuts::Art art;
        art.grid = m_s.covers.artPath(game.titleId(), CoverCache::Kind::Grid);
        art.hero = m_s.covers.artPath(game.titleId(), CoverCache::Kind::Hero);
        art.logo = m_s.covers.artPath(game.titleId(), CoverCache::Kind::Logo);
        SteamShortcuts::Export done;
        QString error;
        if (!SteamShortcuts::exportGame(userDir, sc, art, &done, &error)) {
            status->setText(error);
            status->show();
            return;
        }
        // XSEmu Reloaded: the result in the same dialog, not a second one on top
        poll->stop();
        status->setRole(Theme::Role::Success);
        status->setText(XT("Open Steam: %1 is in your library with %2 artwork file(s).").arg(game.title()).arg(done.art));
        status->show();
        add->hide();
        cancel->setText(XT("Close"));
        cancel->setVariant(Button::Variant::Primary);
        cancel->setFocus(Qt::OtherFocusReason);
    });
    d->addButton(add);
    d->open();
}

// XSEmu Reloaded: this game's own start and end scripts (SessionScripts), before the ones for every game
void GameDetailsPage::gameScripts()
{
    const QString titleId = m_game.titleId();
    auto* d = new Dialog(window(), 520);
    d->setObjectName(QStringLiteral("gameScriptsDialog"));
    d->setTitle(XT("Scripts for %1").arg(m_game.title()));
    auto* intro = new Label(XT("A program or script of your own, run beside the game when it starts and after it ends. These go instead of the ones in Settings → While playing, for this game only."),
                            Label::Style::Small, Theme::Role::Text2);
    intro->setWordWrap(true);
    d->body()->addWidget(intro);
    for (const auto& [event, title] : {std::pair{QStringLiteral("start"), XT("When the game starts")}, std::pair{QStringLiteral("end"), XT("When the game ends")}}) {
        const QString key = QStringLiteral("script/") + event;
        const QString now = m_s.settings.gameOverrides(titleId).value(key).toString();
        auto* row = new QHBoxLayout;
        auto* text = new QVBoxLayout;
        text->addWidget(new Label(title, Label::Style::SmallMedium, Theme::Role::Text));
        auto* file = new Label(now.isEmpty() ? XT("None: the one for every game, if any") : QDir::toNativeSeparators(now), Label::Style::Caption, Theme::Role::Text3);
        file->setWordWrap(true);
        text->addWidget(file);
        row->addLayout(text, 1);
        auto* pick = new Button(XT("Choose"), Button::Variant::Secondary, Button::Size::Small);
        auto* clear = new Button(XT("Clear"), Button::Variant::Ghost, Button::Size::Small);
        clear->setVisible(!now.isEmpty());
        row->addWidget(pick, 0, Qt::AlignVCenter);
        row->addWidget(clear, 0, Qt::AlignVCenter);
        d->body()->addLayout(row);
        connect(pick, &Button::clicked, d, [this, d, titleId, key, title, file, clear] {
            const QString path = QFileDialog::getOpenFileName(d, title, m_s.settings.gameOverrides(titleId).value(key).toString(),
                                                              XT("Scripts and programs (*.ps1 *.cmd *.bat *.exe *.sh);;All files (*)"));
            if (path.isEmpty())
                return;
            m_s.settings.setGameOverride(titleId, key, path);
            file->setText(QDir::toNativeSeparators(path));
            clear->show();
        });
        connect(clear, &Button::clicked, d, [this, titleId, key, file, clear] {
            m_s.settings.clearGameOverride(titleId, key);
            file->setText(XT("None: the one for every game, if any"));
            clear->hide();
        });
    }
    auto* close = new Button(XT("Close"), Button::Variant::Primary, Button::Size::Small);
    connect(close, &Button::clicked, d, &Dialog::dismiss);
    d->addButton(close);
    d->open();
}

// XSEmu Reloaded: a problem report for LarpCity (BugReport.h): the text for the issue on the clipboard,
// the logs in a ZIP without the player's folder or name, and larp's own package when asked. Nothing is
// sent anywhere: the issue page opens with no data in its address, for the player to fill in.
void GameDetailsPage::reportProblem()
{
    const RunnerSpec* runner = m_s.emulator.runnerFor(m_game);
    if (!runner)
        return;
    const RunnerSpec spec = *runner;
    const Game game = m_game;
    auto* d = new Dialog(window(), 540);
    d->setObjectName(QStringLiteral("reportProblemDialog"));
    d->setTitle(XT("Report a problem to LarpCity"));
    const auto text = [d](const QString& t, Theme::Role role = Theme::Role::Text2) {
        auto* l = new Label(t, Label::Style::Small, role);
        l->setWordWrap(true);
        d->body()->addWidget(l);
        return l;
    };
    text(XT("LarpCity's issue form asks for larp's version, your card, its driver, the CPU and the logs. This makes them: the text for the issue goes to the clipboard, and the logs go into a ZIP without your user folder or name, and without crash dumps. Nothing is sent: you read it, open the issue page and attach the ZIP yourself."));
    auto* status = text(QString(), Theme::Role::Text3);
    status->hide();
    auto* larpZip = new QHBoxLayout;
    larpZip->addWidget(new Label(XT("Also make larp's own log package (larp.exe zip-logs)"), Label::Style::Small, Theme::Role::Text2), 1);
    auto* withLarp = new Toggle;
    withLarp->setChecked(true);
    larpZip->addWidget(withLarp);
    d->body()->addLayout(larpZip);

    auto* cancel = new Button(XT("Close"), Button::Variant::Secondary, Button::Size::Small);
    connect(cancel, &Button::clicked, d, &Dialog::dismiss);
    auto* openPage = new Button(XT("Open the issue page"), Button::Variant::Secondary, Button::Size::Small);
    openPage->hide();
    connect(openPage, &Button::clicked, d, [] { QDesktopServices::openUrl(QUrl(QString::fromLatin1(BugReport::kIssuePage))); });
    auto* make = new Button(XT("Make the report"), Button::Variant::Primary, Button::Size::Small);
    make->setObjectName(QStringLiteral("makeReport"));
    connect(make, &Button::clicked, d, [this, d, spec, game, status, withLarp, make, openPage] {
        const HardwareInfo& hw = m_s.hardware.info();
        const QString titleId = game.titleId();
        const QString device = LaunchConfig::deviceType(m_s.settings, titleId, spec);
        const QVariantMap overrides = m_s.settings.gameOverrides(titleId);
        const auto tokens = spec.tokens(game.folder, QDir(game.folder).filePath(game.exe), titleId, device, 0);
        const QProcessEnvironment env = spec.processEnvironment(tokens, m_s.settings.runnerOptions(spec.id, titleId), false, overrides);

        BugReport::Info info;
        info.launcherVersion = QStringLiteral(XSEMU_VERSION);
        info.runnerName = spec.name;
        info.runnerVersion = m_s.runners.status(spec.id).installedVersion;
        info.gpu = hw.gpuName;
        info.driver = hw.driverVersion;
        info.vramBytes = hw.dedicatedVramBytes;
        info.ramBytes = hw.totalRamBytes;
        info.cpu = BugReport::cpuName();
        info.os = QSysInfo::prettyProductName() + QStringLiteral(" (") + QSysInfo::kernelVersion() + QLatin1Char(')');
        info.console = LaunchConfig::consoleLabel(device);
        info.variables = BugReport::reportedVariables(env.toStringList());
        info.mods = ModDeploy::plan(ModLibrary(Paths::modsDir()), titleId).mods;
        const QVariantMap run = m_s.settings.lastRun(titleId);
        if (run.contains(QStringLiteral("exitCode"))) {
            info.exited = true;
            info.exitCode = run.value(QStringLiteral("exitCode")).toInt();
            info.cause = GameTuning::diagnose(info.exitCode, spec.id, hw.gpuVendorId, hw.dedicatedVramBytes).title;
        }
        // XSEmu Reloaded: the experimental switches that were on, and a run that ended by itself at once
        info.experimental = GameTuning::riskyOptionsOn(spec, m_s.settings.runnerOptions(spec.id, titleId));
        info.loaded = run.value(QStringLiteral("loaded")).toStringList();
        if (run.value(QStringLiteral("ended")).toString() == QLatin1String("byItself"))
            info.endedBySelfAfter = run.value(QStringLiteral("seconds")).toLongLong();
        QGuiApplication::clipboard()->setText(BugReport::markdown(info));

        // the text logs, without dumps, each one's last part
        QList<BugReport::File> files;
        files.append({QStringLiteral("launcher.log"), QDir(Paths::logsDir(titleId)).filePath(QStringLiteral("launcher.log"))});
        files.append({QStringLiteral("report.json"), Paths::reportJson(titleId)});
        // XSEmu Reloaded, plan 3: the last two larp sessions' reports (SessionReport)
        files.append({QStringLiteral("session-report.json"), SessionReport::reportPath(Paths::launcherDataDir(), titleId)});
        files.append({QStringLiteral("session-report.prev.json"), SessionReport::reportPath(Paths::launcherDataDir(), titleId, true)});
        files.append({QStringLiteral("stalls.log"), QDir(spec.homeDir()).filePath(QStringLiteral("data/stalls.log"))});
        const QString titleData = RunnerReports::titleDataDir(QDir(spec.homeDir()).filePath(QStringLiteral("data")), game.xboxTitleId);
        if (!titleData.isEmpty()) {
            files.append({QStringLiteral("crashes.log"), QDir(titleData).filePath(QStringLiteral("crashes.log"))});
            const RunnerReports::CrashReport crashes = RunnerReports::crashes(titleData);
            for (int i = 0; i < qMin(3, int(crashes.gameLogs.size())); ++i)
                files.append({QFileInfo(crashes.gameLogs.at(i).path).fileName(), crashes.gameLogs.at(i).path});
        }
        const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
        const QString zip = QDir(Paths::logsDir(titleId)).filePath(QStringLiteral("report-%1.zip").arg(stamp));
        int added = 0;
        QString error;
        const bool ok = BugReport::writeZip(zip, files, QDir::homePath(), qEnvironmentVariable("USERNAME", qEnvironmentVariable("USER")), &added, &error);
        status->setText(ok ? XT("The text for the issue is on the clipboard. The ZIP has %1 log file(s): %2").arg(added).arg(QDir::toNativeSeparators(zip))
                           : error);
        status->show();
        openPage->show();
        if (ok)
            QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(zip).absolutePath()));

        // larp's own package, by its own command, beside the game's files it knows
        const QString program = m_s.runners.status(spec.id).executable;
        if (!withLarp->isChecked() || program.isEmpty())
            return;
        make->setEnabled(false);
        auto* p = new QProcess(d);
        p->setProcessEnvironment(env);
        p->setWorkingDirectory(QFileInfo(program).absolutePath());
        auto* stop = new QTimer(p);
        stop->setSingleShot(true);
        connect(stop, &QTimer::timeout, p, &QProcess::kill);
        const QDateTime started = QDateTime::currentDateTime().addSecs(-2);
        connect(p, &QProcess::finished, d, [p, status, make, spec, started, program](int code) {
            make->setEnabled(true);
            // the newest ZIP it made, in its folders
            QString newest;
            QDateTime at;
            for (const QString& root : {spec.homeDir(), spec.installDir(), QFileInfo(program).absolutePath()}) {
                QDirIterator it(root, {QStringLiteral("*.zip")}, QDir::Files, QDirIterator::Subdirectories);
                while (it.hasNext()) {
                    const QFileInfo f(it.next());
                    if (f.lastModified() >= started && QDir(root).relativeFilePath(f.absoluteFilePath()).count(QLatin1Char('/')) <= 3
                        && (newest.isEmpty() || f.lastModified() > at)) {
                        newest = f.absoluteFilePath();
                        at = f.lastModified();
                    }
                }
            }
            status->setText(status->text() + QLatin1Char('\n')
                            + (newest.isEmpty() ? XT("larp.exe zip-logs made no package (it ended with code %1).").arg(code)
                                                : XT("larp's own package: %1. It is larp's, as larp makes it: look inside before you attach it.").arg(QDir::toNativeSeparators(newest))));
            if (!newest.isEmpty())
                QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(newest).absolutePath()));
            p->deleteLater();
        });
        p->start(program, {QStringLiteral("zip-logs")});
        stop->start(60000);
    });
    d->addButton(cancel);
    d->addButton(openPage);
    d->addButton(make);
    d->open();
}
