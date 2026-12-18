#pragma once

#include "core/Game.h"
#include "PlayReadiness.h"

#include <QHash>

#include <QWidget>

class Badge;
class Button;
class GameHero;
class Shell;
class CoverThumb;
class CoverTile;
class JumpBackHero;
class Label;
class LibraryCard;
class LibraryRow;
class PageHeader;
class QGridLayout;
class QVBoxLayout;
class SearchBox;
class SegmentedControl;
class Services;
class SortButton;

// Library (Library page). XSEmu Reloaded: two views, kept in Settings (library/view): the list (the
// default, "Trama + Carril") with the chosen game's card and its rail "Before you play" beside it, and
// the grid with the "Jump back in" hero for the game played last, or the banner while a
// game holds the process; the cover grid sorted by the user's choice with an "Add games" tile; search
// (Ctrl K) over titles, publishers and folder names; the empty and no-results states. Tiles of
// other games are locked while any XSEmu process runs. A folder dropped on the page is added.
class LibraryPage : public QWidget {
    Q_OBJECT
public:
    explicit LibraryPage(Services& services, QWidget* parent = nullptr);
    SearchBox* searchBox() const { return m_search; }

    // Every Play on this page: the cold-cache prompt when shaders are cold, then playRequested.
    void requestPlay(const Game& game);
    // XSEmu Reloaded: the one-time line in the Now playing banner, "Show what you play on Discord?"
    // with Yes and No (DiscordPresence::takeOffer decides when). It goes with the run.
    void offerDiscord();

signals:
    void playRequested(const Game& game);
    void warmupRequested(const Game& game);
    void detailsRequested(const Game& game);
    void addGamesRequested();
    void nowPlayingRequested();
    void tvModeRequested(); // XSEmu Reloaded: the gamepad offer's "Open TV mode"
    // XSEmu Reloaded: the card's rail nodes, as on the game's details page
    void manageRunners();
    void manageSaves(const QString& titleId);
    void manageMods(const QString& titleId);

protected:
    void resizeEvent(QResizeEvent*) override;
    void showEvent(QShowEvent*) override;
    bool eventFilter(QObject* o, QEvent* e) override;
    void dragEnterEvent(QDragEnterEvent*) override;
    void dragLeaveEvent(QDragLeaveEvent*) override;
    void dropEvent(QDropEvent*) override;

private:
    void rebuild();
    void refreshState();
    void layoutGrid();
    GameList sorted(const GameList& games) const;
    bool listView() const;
    void openSortMenu(QWidget* anchor);
    void selectGame(const QString& titleId);
    void refreshReadiness(); // the rows' cells and the card's rail (reads saves and mods from disk)
    void refreshCard();
    void layoutList();

    Services& m_s;
    PageHeader* m_header;
    SearchBox* m_search;
    Button* m_addGames;
    JumpBackHero* m_hero;
    Shell* m_banner;
    GameHero* m_bannerHero;
    Badge* m_bannerState;
    Badge* m_bannerHeld;
    Button* m_resume;
    Button* m_stop;
    QWidget* m_discordOffer = nullptr;
    QWidget* m_offers = nullptr; // XSEmu Reloaded: OfferLines, under the banner
    Shell* m_games;
    Label* m_sectionHint;
    SortButton* m_sort;
    QWidget* m_gridHost;
    QGridLayout* m_grid;
    QList<CoverTile*> m_tiles;
    GameList m_shown;
    CoverTile* m_addTile;
    QWidget* m_empty;
    QWidget* m_noResults;
    Label* m_noResultsTitle;
    QWidget* m_dropOverlay;
    Game m_heroGame;
    int m_columns = 0;
    // XSEmu Reloaded: the list view
    SegmentedControl* m_view;
    QWidget* m_list;
    QWidget* m_listColumn;
    QVBoxLayout* m_listRows;
    Label* m_listCount;
    SortButton* m_listSort;
    LibraryCard* m_card;
    QList<LibraryRow*> m_rows;
    QString m_selected;
    QHash<QString, PlayReadiness::Result> m_ready;
};
