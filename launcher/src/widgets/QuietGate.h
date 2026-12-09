#pragma once

#include <QObject>

#include <functional>

class QWidget;

// A page's refresh on each stats tick, held while the launcher is quiet and the player is not in
// it: one refresh is owed, and it runs when the player comes back or the game ends.
class QuietGate : public QObject {
    Q_OBJECT
public:
    QuietGate(QWidget* owner, std::function<void()> refresh);
    void request();

private:
    void flush();
    std::function<void()> m_refresh;
    bool m_owed = false;
};
