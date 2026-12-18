#include "WinFrame.h"

#include <algorithm>
#include <climits>

#ifdef Q_OS_WIN
#include <windows.h>
#include <dwmapi.h>
#include <shellapi.h>
#endif

namespace WinFrame {

QRect scaled(const QRect& r, qreal dpr)
{
    return QRect(qRound(r.x() * dpr), qRound(r.y() * dpr), qRound(r.width() * dpr), qRound(r.height() * dpr));
}

Hit hitTest(const HitInput& in)
{
    if (in.fullScreen)
        return Hit::Client;
    const QPoint p = in.point;
    if (!in.maximized) {
        const bool left = p.x() < in.border;
        const bool right = p.x() >= in.windowSize.width() - in.border;
        const bool top = p.y() < in.border;
        const bool bottom = p.y() >= in.windowSize.height() - in.border;
        if (top && left) return Hit::TopLeft;
        if (top && right) return Hit::TopRight;
        if (bottom && left) return Hit::BottomLeft;
        if (bottom && right) return Hit::BottomRight;
        if (left) return Hit::Left;
        if (right) return Hit::Right;
        if (top) return Hit::Top;
        if (bottom) return Hit::Bottom;
    }
    if (!in.gameArea.isNull() && in.gameArea.contains(p))
        return Hit::Client;
    if (in.titleBar.isNull() || !in.titleBar.contains(p))
        return Hit::Client;
    if (!in.maxButton.isNull() && in.maxButton.contains(p))
        return Hit::MaxButton;
    for (const QRect& r : in.interactive)
        if (r.contains(p))
            return Hit::Client;
    return Hit::Caption;
}

QRect maximizedClient(const QRect& monitor, const QRect& work, const Edges& autoHide, int gap)
{
    QRect r = work.intersected(monitor);
    if (autoHide.left) r.setLeft(r.left() + gap);
    if (autoHide.top) r.setTop(r.top() + gap);
    if (autoHide.right) r.setRight(r.right() - gap);
    if (autoHide.bottom) r.setBottom(r.bottom() - gap);
    return r;
}

QRect rescueRect(const QRect& frame, const QList<QRect>& screens, int barHeight, int minGrab)
{
    if (screens.isEmpty() || frame.isEmpty())
        return frame;
    const QRect strip(frame.left(), frame.top(), frame.width(), barHeight);
    const int grab = std::min(minGrab, frame.width());
    for (const QRect& s : screens) {
        const QRect seen = strip.intersected(s);
        if (seen.height() >= barHeight && seen.width() >= grab)
            return frame; // the bar can be reached: nothing to do
    }
    // the screen it overlaps most; with no overlap, the nearest by centres
    const QRect* best = nullptr;
    qint64 bestArea = 0;
    for (const QRect& s : screens) {
        const QRect o = frame.intersected(s);
        const qint64 a = qint64(std::max(0, o.width())) * std::max(0, o.height());
        if (a > bestArea) {
            bestArea = a;
            best = &s;
        }
    }
    if (!best) {
        qint64 bestDist = LLONG_MAX;
        for (const QRect& s : screens) {
            const QPoint d = s.center() - frame.center();
            const qint64 dist = qint64(d.x()) * d.x() + qint64(d.y()) * d.y();
            if (dist < bestDist) {
                bestDist = dist;
                best = &s;
            }
        }
    }
    const int w = std::min(frame.width(), best->width());
    const int h = std::min(frame.height(), best->height());
    const int x = std::clamp(frame.left(), best->left(), std::max(best->left(), best->left() + best->width() - w));
    const int y = std::clamp(frame.top(), best->top(), std::max(best->top(), best->top() + best->height() - h));
    return QRect(x, y, w, h);
}

bool enabled()
{
    static const bool on = !qEnvironmentVariableIsSet("XSEMU_NO_WINFRAME");
    return on;
}

#ifdef Q_OS_WIN
void apply(void* hwnd)
{
    HWND h = static_cast<HWND>(hwnd);
    if (!h)
        return;
    constexpr LONG_PTR kWanted = WS_THICKFRAME | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX;
    const LONG_PTR style = GetWindowLongPtrW(h, GWL_STYLE);
    if ((style & kWanted) == kWanted)
        return;
    SetWindowLongPtrW(h, GWL_STYLE, style | kWanted);
    const MARGINS shadow = {1, 1, 1, 1}; // keeps DWM's shadow
    DwmExtendFrameIntoClientArea(h, &shadow);
    const DWORD round = 2; // DWMWCP_ROUND: the corners of Windows 11 (older Windows ignores it)
    DwmSetWindowAttribute(h, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &round, sizeof(round));
    SetWindowPos(h, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

static QRect toQRect(const RECT& r) { return QRect(r.left, r.top, r.right - r.left, r.bottom - r.top); }

bool calcSize(void* hwnd, quintptr wParam, qintptr lParam, qintptr* result)
{
    HWND h = static_cast<HWND>(hwnd);
    // full screen (Qt strips the caption then) and minimised keep Windows' own calculation
    if (!wParam || IsIconic(h) || !(GetWindowLongPtrW(h, GWL_STYLE) & WS_CAPTION))
        return false;
    if (IsZoomed(h)) {
        auto* params = reinterpret_cast<NCCALCSIZE_PARAMS*>(lParam);
        MONITORINFO mi = {};
        mi.cbSize = sizeof(mi);
        HMONITOR mon = MonitorFromRect(&params->rgrc[0], MONITOR_DEFAULTTONEAREST);
        if (GetMonitorInfoW(mon, &mi)) {
            Edges hide;
            auto autoHides = [&](UINT edge) {
                APPBARDATA abd = {};
                abd.cbSize = sizeof(abd);
                abd.rc = mi.rcMonitor;
                abd.uEdge = edge;
                return SHAppBarMessage(ABM_GETAUTOHIDEBAREX, &abd) != 0;
            };
            hide.left = autoHides(ABE_LEFT);
            hide.top = autoHides(ABE_TOP);
            hide.right = autoHides(ABE_RIGHT);
            hide.bottom = autoHides(ABE_BOTTOM);
            const QRect r = maximizedClient(toQRect(mi.rcMonitor), toQRect(mi.rcWork), hide);
            params->rgrc[0] = RECT{r.left(), r.top(), r.left() + r.width(), r.top() + r.height()};
        }
    }
    *result = 0; // the client area is the whole window: the system frame is never drawn
    return true;
}
#endif

} // namespace WinFrame
