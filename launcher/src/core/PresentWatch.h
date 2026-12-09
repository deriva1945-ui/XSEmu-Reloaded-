#pragma once
#include <QHash>
#include <QJsonObject>
#include <QSet>
#include <QString>
#include <memory>

// XSEmu Reloaded, plan 6: how the game's frames reach the screen, for the deep diagnosis only. A real-time
// event session of Windows' own graphics kernel provider (Microsoft-Windows-DxgKrnl, its Present keyword,
// only the events below), the same events PresentMon reads, with nothing installed. Windows lets an
// administrator or a member of Performance Log Users (PerfLogGroup) start one; without that, start()
// says so and the diagnosis goes on without it. It runs only during a session the player chose to
// diagnose, on its own thread, and stops with the run (and at the launcher's next start if it crashed).
//
// Events (IDs and fields from the provider's manifest on Windows 11, PresentModel from d3dkmthk.h):
//   215 PresentHistoryDetailed  Model: 2 redirected flip (DWM composes), 3/4 redirected blit (a copy),
//                               9 flip manager (the hardware flip queue, Windows 11)
//   166 Blit                    a copy, here into DWM's surface (bRedirectedPresent)
//   168 Flip                    the game flips the screen itself: exclusive full screen
//   266 IndependentFlip         DWM let a window flip the screen itself (counted for any process: DWM
//                               logs them, so it is "likely" the game's while it is in front)
class PresentWatch {
public:
    enum class Mode { Unknown, ExclusiveFlip, IndependentFlip, ComposedFlip, ComposedCopy, FlipManager };

    struct Counts {
        quint64 composedFlip = 0;    // 215, Model 2
        quint64 composedCopy = 0;    // 215, Model 3/4, and 166 Blit
        quint64 flipManager = 0;     // 215, Model 9
        quint64 exclusiveFlip = 0;   // 168 Flip
        quint64 independentFlip = 0; // 266, any process
        quint64 presents() const { return composedFlip + composedCopy + flipManager + exclusiveFlip; }
        Counts& operator+=(const Counts& o);
    };

    // One event's share: its ID and payload (as the session gives it; pointer64 from the event's header).
    static void count(Counts& counts, quint16 eventId, const unsigned char* data, quint32 size, bool pointer64);
    // The mode most of the game's presents took, from the counts of the game's processes.
    static Mode classify(const Counts& game);
    static QString key(Mode mode);       // "independentFlip", for the session report
    static Mode fromKey(const QString& key);
    static QString describe(Mode mode);  // the words for it, and what it means for frame pacing
    static QJsonObject toJson(Mode mode, const Counts& game);

    enum class Start { Started, NoPermission, Failed, NotSupported };

    PresentWatch();
    ~PresentWatch();
    PresentWatch(const PresentWatch&) = delete;
    PresentWatch& operator=(const PresentWatch&) = delete;

    // Starts the session; error says why not. An old session of the launcher's (a crash) is stopped first.
    Start start(QString* error = nullptr);
    bool running() const;
    // The processes that are the game's, as they are seen during the run (EmulatorController's memory poll).
    void notePids(const QList<qint64>& pids);
    // Stops the session and returns the counts of the game's processes.
    Counts stop();
    // Stops a session left over by a launcher that crashed (its fixed name). Harmless when there is none.
    static void stopLeftover();

    static constexpr const wchar_t* kSessionName = L"XSEmuReloaded-Present";

private:
    struct Impl;
    std::unique_ptr<Impl> d;
};
