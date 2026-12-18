#pragma once

// XSEmu Reloaded: the keys of VODKA's own settings.ini for one game, as VODKA lists them (VodkaVersions::keys).
// The page holds no copy: every row asks the file, a change goes to the file at once (as the F10 menu does)
// and a change made there, by VODKA's launcher or by hand shows here (VodkaSettingsWatcher). The file is
// never made here. While the game is open a strip says that a change applies the next time it opens.

#include <QHash>
#include <QString>
#include <QWidget>

class Button;
class InfoNote;
class Label;
class QComboBox;
class QVBoxLayout;
class QToolButton;
class VodkaSettingsWatcher;

class VodkaSettingsPanel : public QWidget {
    Q_OBJECT
public:
    explicit VodkaSettingsPanel(QWidget* parent = nullptr);
    // The title's settings.ini (empty: no game or runner folder yet) and whether the game is open now
    void setTarget(const QString& iniPath, bool gameOpen);
    QString path() const { return m_path; }
    // for tests
    QComboBox* combo(const QString& key) const { return m_combos.value(key); }
    bool experimentalShown() const;
    void setExperimentalShown(bool on);
    bool openStripShown() const;
    int rowCount() const { return m_combos.size() + m_plain.size(); }

private:
    struct Row;
    void build();
    void reload();
    void choose(const QString& section, const QString& key, QComboBox* box);
    void resetExperimental();

    QString m_path;
    bool m_open = false;
    VodkaSettingsWatcher* m_watcher;
    InfoNote* m_missing;
    InfoNote* m_openStrip;
    Label* m_error;
    QWidget* m_experimental;
    QToolButton* m_experimentalToggle;
    Button* m_resetExperimental;
    QHash<QString, QComboBox*> m_combos;
    QHash<QString, Label*> m_plain; // a key that takes a range: shown, not edited
    QHash<QString, QString> m_section;
};
