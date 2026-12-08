#pragma once

#include "core/Game.h"

#include <QWidget>

class CoverTile;
class GamepadInput;
class Label;
class QGridLayout;
class Services;

// XSEmu Reloaded: TV mode. The library as big covers over the whole screen, for a pad on the sofa:
// the D-pad or the left stick moves, A plays, B leaves (the arrows, Enter and Escape on a keyboard).
// It reads the pads (60 ms) only while it is shown. Opened from the sidebar, or at start when
// Settings → Accessibility says so.
class TvMode : public QWidget {
    Q_OBJECT
public:
    explicit TvMode(Services& services, QWidget* parent = nullptr);
    void open();
    int current() const { return m_current; }
    int count() const { return int(m_tiles.size()); }
    void move(int dx, int dy); // tests, the pad and the keyboard

signals:
    void playRequested(const Game& game);
    void closed();

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    void rebuild();
    void select(int index);
    void playCurrent();
    int columns() const;

    Services& m_s;
    GamepadInput* m_pad;
    Label* m_heading;
    Label* m_name;
    QWidget* m_gridHost;
    QGridLayout* m_grid;
    QList<CoverTile*> m_tiles;
    QList<Game> m_games;
    int m_current = 0;
    int m_columns = 0;
};
