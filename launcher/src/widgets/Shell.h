#pragma once

#include "theme/Theme.h"

#include <QWidget>

class IconView;
class ElidedLabel;
class Label;
class Panel;
class QHBoxLayout;
class QVBoxLayout;

// The inner panel of a shell, or a panel on its own: the well colour, a hairline ring and 13 px
// corners. Children that paint to the edge are clipped to the corners by their own painting; rows
// are separated with Panel::rule().
class Panel : public QWidget {
    Q_OBJECT
public:
    explicit Panel(QWidget* parent = nullptr, int radius = Metrics::ShellRadius - 1);
    QVBoxLayout* body() const { return m_body; }
    // A 1 px divider for between rows (the --row hairline).
    static QWidget* rule();
    int radius() const { return m_radius; }
    void setPlain(bool on); // no well and no ring: the rows sit on the card itself (Shell::setCard)

protected:
    void paintEvent(QPaintEvent*) override;

private:
    QVBoxLayout* m_body;
    int m_radius;
    bool m_plain = false;
};

// A titled frame (the design's "shell"): the lighter frame with a 40 px title strip (icon, title and
// trailing widgets such as a chip), the panel inside it, and an optional 40 px footer with an icon,
// a note and trailing links.
//   auto* s = new Shell(QStringLiteral("Recent runs"), QStringLiteral("clock-bold"));
//   s->addHeaderWidget(new Badge(QStringLiteral("Last 20 kept"), Theme::Tone::Neutral, Badge::Kind::Chip));
//   s->body()->addWidget(table);
class Shell : public QWidget {
    Q_OBJECT
public:
    explicit Shell(const QString& title = {}, const QString& icon = {}, QWidget* parent = nullptr);

    void setTitle(const QString& title);
    void setIcon(const QString& icon, Theme::Role role = Theme::Role::Text2);
    void addHeaderWidget(QWidget* w);
    void addHeaderLeading(QWidget* w); // in place of the icon (a spinner)
    void addHeaderAfterTitle(QWidget* w); // right after the title ("by DexNom")
    void setHeaderVisible(bool on);
    // "Trama + Carril": the mock-up's card (c-card): the surface at 8 px corners, the title in
    // Bahnschrift 18 with the red strip of cells under it, and the rows on the card with no well.
    void setCard(bool on);
    bool isCard() const { return m_card; }
    QWidget* iconView() const;
    QWidget* header() const { return m_header; }
    ElidedLabel* titleLabel() const { return m_title; }

    Panel* panel() const { return m_panel; }
    QVBoxLayout* body() const;

    void setFooter(const QString& text, const QString& icon = QStringLiteral("info"));
    void addFooterWidget(QWidget* w);
    Label* footerLabel() const { return m_footerText; }

protected:
    void paintEvent(QPaintEvent*) override;

private:
    QWidget* m_header;
    QHBoxLayout* m_headerRow;
    IconView* m_icon;
    ElidedLabel* m_title;
    Panel* m_panel;
    QWidget* m_footer;
    QHBoxLayout* m_footerRow;
    IconView* m_footerIcon;
    Label* m_footerText;
    int m_footerWidgets = 0;
    bool m_card = false;
    QWidget* m_strip = nullptr;
};
