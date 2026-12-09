#pragma once

#include <QObject>

// While a game runs in its own window the launcher steps aside (Reloaded, plan 2): a lower
// priority, EcoQoS and a trimmed working set for the process, and through notifier() the
// interface stops its animations and holds its refreshes while the player is not in it.
namespace QuietMode {

class Notifier : public QObject {
    Q_OBJECT
signals:
    void changed(bool quiet);
    void inFrontChanged(bool inFront); // the launcher came to the front, or left it
};

void enter();   // idempotent; keeps the priority there was
void leave();   // gives it back
bool active();
Notifier* notifier();

// whether the player is looking at the launcher (one of its windows is active); the shell keeps it
// (MainWindow, from the application's state), as the core does not see windows
bool inFront();
void setInFront(bool inFront);

} // namespace QuietMode
