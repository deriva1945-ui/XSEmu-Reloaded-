#pragma once

#include <QObject>
#include <QTimer>

// XSEmu Reloaded: the launcher's own reading of a gamepad, through XInput (xinput1_4.dll from System32,
// loaded once; no other library). It drives TV mode and the menu a gamepad opens while a game runs.
// It reads the pads only while started, at the interval it was started with: TV mode at 60 ms, and
// while a game runs at 100 ms, which is four XInputGetState calls, nothing per frame.
//   - pressed(button): a press, and the D-pad and left stick repeat while held (400 ms, then every 120 ms)
//   - menuChord(): Back (View) and Start (Menu) held together for kChordMs
class GamepadInput : public QObject {
    Q_OBJECT
public:
    enum Button : quint32 {
        Up = 1u << 0,
        Down = 1u << 1,
        Left = 1u << 2,
        Right = 1u << 3,
        Start = 1u << 4,
        Back = 1u << 5,
        LB = 1u << 8,
        RB = 1u << 9,
        A = 1u << 12,
        B = 1u << 13,
        X = 1u << 14,
        Y = 1u << 15,
    };
    static constexpr int kRepeatDelayMs = 400;
    static constexpr int kRepeatMs = 120;
    static constexpr int kChordMs = 1000;
    static constexpr int kStickDeadzone = 16000;

    explicit GamepadInput(QObject* parent = nullptr);
    ~GamepadInput() override;

    bool available() const; // XInput is there (Windows)
    void start(int intervalMs);
    void stop();
    bool running() const { return m_timer.isActive(); }

    // XInput's buttons and left stick as this class's buttons (the stick counts as the D-pad).
    static quint32 buttons(quint16 xinputButtons, qint16 lx, qint16 ly);
    // One reading: what is held now, at nowMs. Public so the tests can drive it without a pad.
    void feed(quint32 held, qint64 nowMs);

signals:
    void pressed(GamepadInput::Button button);
    void menuChord();

private:
    void poll();

    QTimer m_timer;
    void* m_dll = nullptr;
    void* m_get = nullptr;
    quint32 m_held = 0;
    qint64 m_heldSince[16] = {};
    qint64 m_lastRepeat[16] = {};
    qint64 m_chordSince = -1;
    bool m_chordFired = false;
};
