#include "QuietGate.h"

#include "QuietMode.h"

#include <QWidget>

QuietGate::QuietGate(QWidget* owner, std::function<void()> refresh)
    : QObject(owner)
    , m_refresh(std::move(refresh))
{
    connect(QuietMode::notifier(), &QuietMode::Notifier::changed, this, [this](bool quiet) {
        if (!quiet)
            flush();
    });
    connect(QuietMode::notifier(), &QuietMode::Notifier::inFrontChanged, this, [this](bool inFront) {
        if (inFront)
            flush();
    });
}

void QuietGate::request()
{
    // the player is in the game and the launcher steps aside: one refresh is owed, nothing runs now
    if (QuietMode::active() && !QuietMode::inFront()) {
        m_owed = true;
        return;
    }
    m_owed = false;
    m_refresh();
}

void QuietGate::flush()
{
    if (!m_owed)
        return;
    m_owed = false;
    m_refresh();
}
