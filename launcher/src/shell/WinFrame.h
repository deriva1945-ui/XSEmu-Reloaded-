#pragma once

#include <QList>
#include <QPoint>
#include <QRect>
#include <QSize>
#include <QtGlobal>

// The frame of the main window on Windows 11: the window stays frameless to the eye, but Windows sees
// a normal one (resizable, with maximise), so Aero Snap (drag to an edge), Win+Z and Win+arrows, the
// snap-layouts flyout over the maximise button and Alt+Space all work. Everything that can be decided
// without a window handle lives here as plain functions on plain rectangles, so a test can run it.
namespace WinFrame {

// What a point of the window is, in Windows terms (MainWindow maps these to HT* codes)
enum class Hit {
    Client, Caption, MaxButton, Left, Right, Top, Bottom, TopLeft, TopRight, BottomLeft, BottomRight
};

// Everything in physical pixels, relative to the window's client origin (the client is the whole window)
struct HitInput {
    QPoint point;
    QSize windowSize;
    int border = 6;
    bool maximized = false;
    bool fullScreen = false;
    QRect titleBar;            // null while the title bar is hidden
    QRect maxButton;           // inside titleBar
    QList<QRect> interactive;  // the other buttons of the bar: they get their clicks, not a drag
    QRect gameArea;            // the game's own window: never a caption, never ours to move
};

Hit hitTest(const HitInput& in);

// A logical rectangle of a widget in physical pixels at a device pixel ratio
QRect scaled(const QRect& logical, qreal dpr);

// The taskbar edges that hide themselves
struct Edges {
    bool left = false, top = false, right = false, bottom = false;
};

// Where a maximised window's client area goes: the monitor's work area, with a thin strip left free on the
// sides where an auto-hidden taskbar lives, so that it can still slide in. Never beyond the monitor.
QRect maximizedClient(const QRect& monitor, const QRect& work, const Edges& autoHide, int gap = 2);

// Keeps a window from being lost: if its title bar is not reachable on any screen (a monitor unplugged,
// a resolution change, a snap that went wrong), the window comes back inside the screen it overlaps most
// (or the nearest one). `screens` are the usable areas. A window that is fine comes back unchanged.
QRect rescueRect(const QRect& frame, const QList<QRect>& screens, int barHeight = 32, int minGrab = 96);

// XSEMU_NO_WINFRAME=1 keeps the old frameless window (borders only, no snapping): the way out if some
// machine misbehaves
bool enabled();

#ifdef Q_OS_WIN
// The styles, the shadow and the rounded corners; safe to call again (it does nothing when already applied)
void apply(void* hwnd);
// WM_NCCALCSIZE: the client area is the whole window, and the work area when maximised. True if handled.
bool calcSize(void* hwnd, quintptr wParam, qintptr lParam, qintptr* result);
#endif

} // namespace WinFrame
