#pragma once

#include "core/SaveTransfer.h"

#include <QWidget>

#include <optional>

namespace SaveSnapshots {
struct Snapshot;
}

class Button;
class Label;
class PageHeader;
class ProgressBlock;
class QComboBox;
class QVBoxLayout;
class Services;

class SavesPage : public QWidget {
    Q_OBJECT

public:
    explicit SavesPage(Services& services, QWidget* parent = nullptr);
    void showArchiveProgressForScreenshot();
    // Picks a game (its Game::titleId()), as the game page's "Saves" node asks; nothing when it has no saves entry.
    void showGame(const QString& titleId);

protected:
    void showEvent(QShowEvent* event) override;

private:
    struct Inventory {
        SaveTransfer::Target target;
        QList<SaveStore::Entry> entries;
        QList<SaveTransfer::Backup> backups;
        QString warning;
    };
    using Job = std::function<QString(const Saves::Progress&)>;

    QString runnerName(const QString& id) const; // the runner's own name, custom runners included
    // The titles in the library whose saves can be found (SaveTransfer::titles), into the picker; the
    // title shown stays when it is still there.
    void syncTitles();
    void refresh();
    void tagSnapshot(const SaveSnapshots::Snapshot& snap); // XSEmu Reloaded
    void render(const QList<Inventory>& inventory);
    void exportZip(const SaveTransfer::Title& title, const SaveTransfer::Target& source, const SaveStore::Entry& entry);
    void exportAll();
    void chooseImportSource();
    void importSaves(bool folder);
    void chooseTarget(const SaveTransfer::Title& game, const QString& title, const QString& description, const QString& excludedRunner,
                      std::function<void(SaveTransfer::Target)> choose);
    void runJob(const QString& title, const QString& success, const QStringList& involved, Job job);
    void showProgress(qint64 done, qint64 total);

    Services& m_s;
    PageHeader* m_header = nullptr;
    QComboBox* m_game = nullptr;
    QList<SaveTransfer::Title> m_titles;
    std::optional<SaveTransfer::Title> m_title;
    QVBoxLayout* m_rows;
    QWidget* m_inventory;
    Button* m_rescan;
    Button* m_import;
    Button* m_exportAll;
    Label* m_idleNote;
    ProgressBlock* m_progress;
    bool m_scanning = false;
    bool m_busy = false;
    bool m_rescanPending = false;
    bool m_cloudOfferLive = false; // XSEmu Reloaded: the OneDrive offer shown this run, not answered yet
    bool m_googleOfferLive = false; // XSEmu Reloaded: likewise Google Drive's
};
