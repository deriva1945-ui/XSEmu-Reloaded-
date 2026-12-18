#pragma once

#include <QWidget>

class AppSettings;
class Label;
class QAbstractButton;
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
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void applyLevel();
    void rebuildResults();
    void openResult(const QString& sectionId, const QString& title);
    QString sectionTitles(int index) const;

    AppSettings& m_app;
    SearchBox* m_search = nullptr;
    Toggle* m_advancedToggle = nullptr;
    QList<QWidget*> m_navParts; // group captions and items, hidden while a search shows its results
    QWidget* m_results = nullptr;
    QVBoxLayout* m_resultsLayout = nullptr;
    int m_current = 0;
    QList<QWidget*> m_levelHidden; // the rows the basic view hides
    QList<QAbstractButton*> m_nav;
    QStringList m_names;
    QStackedWidget* m_stack;
};
