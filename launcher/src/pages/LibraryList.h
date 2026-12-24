#pragma once

#include "PlayReadiness.h"

#include <QAbstractButton>
#include <QPixmap>
#include <QPixmap>
#include <QWidget>

class Button;
class CoverThumb;
class Label;
class PlayRail;
class QBoxLayout;
class Tween;

// XSEmu Reloaded, "Trama + Carril": the library as a list with the chosen game's card beside it (the
// mock-up's main screen). A row is the cover as cells, the name, five cells that sum up the rail
// (green done, amber under way, grey not yet) and one word on it. Narrow, the row is its cover only,
// with the name in its tooltip and accessible name.
class LibraryRow : public QAbstractButton {
    Q_OBJECT
public:
    static constexpr int CompactWidth = 64; // the cover and its margins
    explicit LibraryRow(const QString& titleId, QWidget* parent = nullptr);
    QString titleId() const { return m_titleId; }
    void setTitle(const QString& title);
    void setArt(const QPixmap& art);
    void setReadiness(const QList<PlayRail::State>& cells, const QString& summary, Theme::Tone tone = Theme::Tone::Neutral);
    void setCompact(bool compact);
    bool isCompact() const { return m_compact; }
    QString summary() const { return m_summary; }
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }

signals:
    void doubleClicked();

protected:
    void paintEvent(QPaintEvent*) override;
    void enterEvent(QEnterEvent*) override;
    void leaveEvent(QEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void keyPressEvent(QKeyEvent*) override;

private:
    void updateNames();

    QString m_titleId;
    QPixmap m_art;
    QList<PlayRail::State> m_cells;
    QString m_summary;
    Theme::Tone m_tone = Theme::Tone::Neutral;
    bool m_compact = false;
    Tween* m_hover;
};

// The chosen game's card: its art as cells in a band, the name in Bahnschrift, a line of facts,
// "Before you play" with its strip and the rail, Play at the rail's end (under it when narrow) and
// the amber note.
class LibraryCard : public QWidget {
    Q_OBJECT
public:
    explicit LibraryCard(QWidget* parent = nullptr);
    void setGame(const QString& title, const QString& meta, const QPixmap& hero, const QPixmap& grid);
    void setReadiness(const PlayReadiness::Result& r);
    PlayRail* rail() const { return m_rail; }
    Button* play() const { return m_play; }
    Button* details() const { return m_details; }
    Label* title() const { return m_title; }

protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;

private:
    class Band;
    Band* m_band;
    CoverThumb* m_cover;
    Label* m_title;
    Label* m_meta;
    PlayRail* m_rail;
    Button* m_play;
    Button* m_details;
    QBoxLayout* m_railRow;
    QBoxLayout* m_buttons;
};
