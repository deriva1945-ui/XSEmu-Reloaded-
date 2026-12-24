#pragma once

#include <QPixmap>
#include <QWidget>

class CoverThumb;
class Label;
class QHBoxLayout;

// A game as the head of a panel (Jump back in, Now playing, the warm-up): its banner as a sharp
// thumbnail (its cover when there is no banner or no room for one), its name in 17 px semibold, a line
// under it, an optional row under that ("Runs with ..."), and actions on the right.
class GameHero : public QWidget {
    Q_OBJECT
public:
    explicit GameHero(QSize cover = {52, 65}, QWidget* parent = nullptr);

    // An empty name hides the cover and the name, and the line leads in body text.
    void setGame(const QString& name, const QPixmap& cover, const QPixmap& art = {});
    void setLine(const QString& text);
    QHBoxLayout* extra() const { return m_extra; }
    void addAction(QWidget* w);
    Label* line() const { return m_line; }

protected:
    void resizeEvent(QResizeEvent*) override;

private:
    void layoutArt();

    QSize m_coverSize;
    CoverThumb* m_cover;
    Label* m_name;
    Label* m_line;
    QHBoxLayout* m_extra;
    QHBoxLayout* m_actions;
    QPixmap m_art;
    QPixmap m_banner;
};
