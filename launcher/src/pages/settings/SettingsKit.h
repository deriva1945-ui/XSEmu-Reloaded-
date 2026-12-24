#pragma once

#include "theme/Theme.h"

#include <QComboBox>

#include <functional>
#include <QWidget>

class Label;
class QHBoxLayout;
class QVBoxLayout;

// The pieces every Settings section is made of (Settings pages): the section title and description,
// CAPS group labels, and rows with a label, help text and a control on the right over a hairline.
namespace SettingsKit {

// The copy for anything the emulator cannot do yet.
QString notInBuild();

class Row : public QWidget {
    Q_OBJECT
public:
    Row(const QString& label, const QString& help = {}, QWidget* parent = nullptr);
    void addControl(QWidget* w);        // right-aligned, in order
    void setHelp(const QString& help);
    // Disable the controls and say why under the help ("Not in this XSEmu build yet.").
    void setUnavailable(const QString& why = notInBuild());
    void setAvailable(); // undoes setUnavailable
    void setBorder(bool on);
    Label* helpLabel() const { return m_help; }
    // Block 6: the title the row was made with (before translation), and whether it is switched off for lack of the feature.
    const QString& sourceTitle() const { return m_source; }
    bool isUnavailable() const { return m_unavailable; }
    // The mark at the row's left: a filled square when the setting is not as it comes (with a Reset link
    // under the words), a hollow one when it is. Rows nobody can reset carry none.
    void setChanged(bool changed);
    bool isChanged() const { return m_mark == Mark::Changed; }
    // Tints the row for a second: where a search result is.
    void flash();

signals:
    void resetRequested();

protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;

private:
    void fit(int width);
    QHBoxLayout* m_row;
    QHBoxLayout* m_controls; // the controls, beside the words or, when the words would get too narrow, under them
    QString m_title;
    QString m_source;
    Label* m_help;
    Label* m_why;
    bool m_border = true;
    bool m_unavailable = false;
    enum class Mark { None, AsItComes, Changed };
    Mark m_mark = Mark::None;
    bool m_flash = false;
    QVBoxLayout* m_text;
    QWidget* m_reset = nullptr;
};

// A Settings section: a column of shells, one per group. caps() starts a group (a shell titled with
// it); row() and add() go into the open group's panel, rows over hairlines and anything else padded;
// an InfoNote added to a group becomes the shell's footer. Widgets added to body directly sit
// between the shells.
struct Section {
    QWidget* page;
    QVBoxLayout* body;
    QVBoxLayout** group; // the open group's panel, or null before the first caps()

    void caps(const QString& text) const;   // "Connection"
    Row* row(const QString& label, const QString& help = {}, QWidget* control = nullptr) const;
    void add(QWidget* w, int spacingBefore = 0) const;
    void finish() const; // stretch below
    QVBoxLayout* panel() const; // the open group's panel (opens an untitled one when none is)
};

// The glyph of a section, shared by the sub-navigation and the section's heading ("Console" -> gamepad).
QString sectionIcon(const QString& title);

// An empty title leaves the heading out (About draws its own).
Section makeSection(const QString& title, const QString& description);

// The design's 32 px select: surface, strong hairline, the item's icon (when it has one), 13 px text
// and a chevron. The list is Qt's.
class Dropdown : public QComboBox {
    Q_OBJECT
public:
    using QComboBox::QComboBox;

protected:
    void paintEvent(QPaintEvent*) override;
    bool event(QEvent* e) override;
};

// 180×32 drop-down with (label, value) items.
QComboBox* dropdown(const QList<QPair<QString, QVariant>>& items, const QVariant& current, int width = 180);

// The square of a changed (filled) or untouched (hollow) setting, 7 px wide, centred on the point.
void paintMark(QPainter& p, QPointF centre, bool changed);

// The column a section page stacks its shells in, between its heading and the stretch below.
QVBoxLayout* columnOf(QWidget* sectionPage);

// A right-aligned status word ("Succeeds", "Connected").
Label* status(const QString& text, Theme::Role role = Theme::Role::Text2);

// Runs f each time w is shown (a section becoming visible re-reads the disk).
void onShow(QWidget* w, std::function<void()> f);

// A key cap ("F11", "Esc").
QWidget* keyCap(const QString& key);

// A sunken, monospaced path box that elides in the middle and shows the full path as a tooltip.
class PathField : public QWidget {
    Q_OBJECT
public:
    explicit PathField(const QString& path = {}, QWidget* parent = nullptr);
    void setPath(const QString& path);
    QSize sizeHint() const override { return {200, 32}; }

protected:
    void paintEvent(QPaintEvent*) override;

private:
    QString m_path;
};

}
