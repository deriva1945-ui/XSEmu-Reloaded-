#include "GamepadInput.h"

#include <QElapsedTimer>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {

struct XState {
    quint32 packet;
    quint16 buttons;
    quint8 lt, rt;
    qint16 lx, ly, rx, ry;
};
// XInput's calling convention; GCC on Linux has no __stdcall, and there is no XInput to call there
#ifdef Q_OS_WIN
using GetState = unsigned long(__stdcall*)(unsigned long, XState*);
#else
using GetState = unsigned long (*)(unsigned long, XState*);
#endif

constexpr quint32 kRepeats = GamepadInput::Up | GamepadInput::Down | GamepadInput::Left | GamepadInput::Right;

QElapsedTimer& padClock()
{
    static QElapsedTimer t;
    if (!t.isValid())
        t.start();
    return t;
}

}

GamepadInput::GamepadInput(QObject* parent)
    : QObject(parent)
{
    connect(&m_timer, &QTimer::timeout, this, &GamepadInput::poll);
#ifdef Q_OS_WIN
    HMODULE dll = LoadLibraryExW(L"xinput1_4.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (dll) {
        m_dll = dll;
        m_get = reinterpret_cast<void*>(GetProcAddress(dll, "XInputGetState"));
    }
#endif
}

GamepadInput::~GamepadInput()
{
#ifdef Q_OS_WIN
    if (m_dll)
        FreeLibrary(static_cast<HMODULE>(m_dll));
#endif
}

bool GamepadInput::available() const { return m_get != nullptr; }

void GamepadInput::start(int intervalMs)
{
    m_timer.setInterval(intervalMs);
    if (available() && !m_timer.isActive()) {
        m_tick = 0; // the first tick looks at every slot
        m_timer.start();
    }
}

void GamepadInput::stop()
{
    m_timer.stop();
    m_held = 0;
    m_chordSince = -1;
    m_chordFired = false;
}

quint32 GamepadInput::buttons(quint16 x, qint16 lx, qint16 ly)
{
    // XInput: DPAD_UP 0x1, DOWN 0x2, LEFT 0x4, RIGHT 0x8, START 0x10, BACK 0x20, LB 0x100, RB 0x200,
    // A 0x1000, B 0x2000, X 0x4000, Y 0x8000: the same bits as Button
    quint32 b = x & (Up | Down | Left | Right | Start | Back | LB | RB | A | B | X | Y);
    if (ly > kStickDeadzone)
        b |= Up;
    if (ly < -kStickDeadzone)
        b |= Down;
    if (lx < -kStickDeadzone)
        b |= Left;
    if (lx > kStickDeadzone)
        b |= Right;
    return b;
}

void GamepadInput::feed(quint32 held, qint64 now)
{
    const quint32 down = held & ~m_held;
    for (int i = 0; i < 16; ++i) {
        const quint32 bit = 1u << i;
        if (down & bit) {
            m_heldSince[i] = now;
            m_lastRepeat[i] = now;
            // Back and Start are the menu chord's: alone they still press
            emit pressed(static_cast<Button>(bit));
        } else if ((held & bit) && (kRepeats & bit) && now - m_heldSince[i] >= kRepeatDelayMs && now - m_lastRepeat[i] >= kRepeatMs) {
            m_lastRepeat[i] = now;
            emit pressed(static_cast<Button>(bit));
        }
    }
    const bool chord = (held & Start) && (held & Back);
    if (!chord) {
        m_chordSince = -1;
        m_chordFired = false;
    } else if (m_chordSince < 0) {
        m_chordSince = now;
    } else if (!m_chordFired && now - m_chordSince >= kChordMs) {
        m_chordFired = true;
        emit menuChord();
    }
    m_held = held;
}

quint32 GamepadInput::slotsToRead(quint64 tick, quint32 connected)
{
    return tick % kRescanTicks == 0 ? 0xFu : (connected & 0xFu);
}

void GamepadInput::poll()
{
    if (!m_get)
        return;
    const auto get = reinterpret_cast<GetState>(m_get);
    const quint32 read = slotsToRead(m_tick++, m_connected);
    quint32 held = 0;
    for (unsigned long i = 0; i < 4; ++i) {
        if (!(read & (1u << i)))
            continue;
        XState s{};
        if (get(i, &s) == 0) {
            m_connected |= 1u << i;
            held |= buttons(s.buttons, s.lx, s.ly);
        } else {
            m_connected &= ~(1u << i);
        }
    }
    feed(held, padClock().elapsed());
}
