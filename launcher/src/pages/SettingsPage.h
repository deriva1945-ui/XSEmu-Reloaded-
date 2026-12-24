#pragma once

#include <QHash>
#include <QWidget>

#include <functional>

class QTimer;

class AppSettings;
class Label;
class QAbstractButton;
class QScrollArea;
class QStackedWidget;
class QVBoxLayout;
class SearchBox;
class Services;
class Toggle;

// Settings (Settings pages): a 220 px sub-navigation of the sections beside the section's page. The
// sub-navigation groups them (core/SettingsIndex.h, block 6), has a search over every setting and the
// "Show advanced" switch. The sections live in pages/settings/, one file each.
class SettingsPage : public QWidget {
    Q_OBJECT
public:
    enum class Section { Console, Network, Shaders, RunProfile, Overlay, GameFolders, Input, Graphics, Logs, Updates, About, Saves, Language, Session, Accessibility, Linux }; // Linux: Linux builds only
    explicit SettingsPage(Services& services, QWidget* parent = nullptr);
    void showSection(Section section);
    QWidget* sectionPage(Section section) const;
    QString currentSectionId() const;
    bool showAdvanced() const;
    void setShowAdvanced(bool on);
    // Types into the search (empty clears it); the results are the "settingsResult" buttons.
    void setSearch(const QString& text);

signals:
    void addGamesRequested();

protected:
    void hideEvent(QHideEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void applyLevel(int only = -1);
    void mount(int section);        // builds the section's page into its scroll area, with the marks and the footer
    void markChanged(int section);  // the marks, the legend's count and the rail's
    void resetSetting(int section, const QString& key);
    void rebuildResults();
    void openResult(const QString& sectionId, const QString& title);
    QString sectionTitles(int index) const;

    // the parts of a section page the page itself adds
    struct Extras {
        QWidget* legend = nullptr; // "Changed (2)" and "As it comes"
        QWidget* hidden = nullptr; // "3 advanced settings hidden" and Show
        Label* hiddenText = nullptr;
    };

    AppSettings& m_app;
    QList<std::function<QWidget*()>> m_build; // one per section
    QHash<int, Extras> m_extras;
    SearchBox* m_search = nullptr;
    Toggle* m_advancedToggle = nullptr;
    QList<QWidget*> m_navParts; // group captions and items, hidden while a search shows its results
    QWidget* m_results = nullptr;
    QVBoxLayout* m_resultsLayout = nullptr;
    int m_current = 0;
    void rememberSection();
    QTimer* m_remember; // writes the last section down a moment after the switch, which a disk write would hold up
    QList<QWidget*> m_levelHidden; // the rows the basic view hides
    QList<QAbstractButton*> m_nav;
    QStringList m_names;
    QStackedWidget* m_stack;
};
