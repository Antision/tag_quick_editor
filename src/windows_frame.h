#ifndef WINDOWS_FRAME_H
#define WINDOWS_FRAME_H

// Win32 details, only for borderless windows. Putting a separate header file is for two places nativeEvent
// (Main window, log window) share the same explanation instead of copying it each time.

#ifdef _WIN32
#include <windows.h>

/**
 * @brief How thick (physical pixels) is the extra "invisible border" added by the system to the window when it is maximized.
 *
 * When the borderless window is maximized, Windows will push the window rectangle outward according to the invisible border. The measured window rectangle =
 * +9 physical pixels per side of the client area (-9,-9 2578x1408 vs 0,0 2560x1390): it assumes the client area
 * It will then be cut back by the non-client area, and we will not draw the non-client area. These 9 pixels are "the content exceeds the screen after maximization"
 * The source and content have to be included by yourself (see MainWindow::updateMaximizedContentInset).
 *
 * Here we just measure the thickness without changing any rectangles: For **translucent** windows, you cannot rely on WM_NCCALCSIZE to move the client area
 * Narrow to accommodate content (see instructions for teClampMaximizedClientArea).
 */
inline int teMaximizedFrameOvershoot(HWND hwnd)
{
    if (!IsZoomed(hwnd))
        return 0;
    RECT wr = { 0, 0, 0, 0 };
    if (!GetWindowRect(hwnd, &wr))
        return 0;
    RECT proposed = wr;
    HMONITOR monitor = MonitorFromRect(&proposed, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info = { sizeof(MONITORINFO) };
    if (!GetMonitorInfo(monitor, &info))
        return 0;
    const int dx = ((wr.right - wr.left) - (info.rcWork.right - info.rcWork.left)) / 2;
    const int dy = ((wr.bottom - wr.top) - (info.rcWork.bottom - info.rcWork.top)) / 2;
    return dx > dy ? dx : dy;
}

/**
 * @brief Common processing of WM_NCCALCSIZE: When the window is maximized, the client area only takes the working area of the current screen.
 *
 * **Only use** for opaque windows (log windows). Translucent window (main window, WA_TranslucentBackground)
 * Once the client area is made smaller than the window rectangle, the canvas of Qt will not be enlarged: the window is already 2578x1408, but the canvas is
 * Stop at the size before maximizing. There is only a piece of interface in the upper left corner of the screen, and the rest is transparent. Translucent windows do not modify the client area,
 * Instead, the content yields inward to teMaximizedFrameOvershoot().
 *
 * Only close in the small area, do not make the client area larger than the window: entering the maximized state and the window falling on the maximized rectangle is not
 * At the same time, what the system sends in the transition frame is still the original window rectangle.
 *
 * Only called when wParam != 0; after returning, the caller should set *result to 0 and return true.
 */
inline void teClampMaximizedClientArea(MSG* msg)
{
    if (!IsZoomed(msg->hwnd))
        return;
    auto* params = reinterpret_cast<NCCALCSIZE_PARAMS*>(msg->lParam);
    // Use the "proposed window rectangle" to find the display instead of the current window position: Maximize from one screen to another
    // When the screen is turned on, the window is still on the old screen. Narrowing the work area of the old screen will calculate a client area with only half of the screen.
    RECT proposed = params->rgrc[0];
    HMONITOR monitor = MonitorFromRect(&proposed, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info = { sizeof(MONITORINFO) };
    if (!GetMonitorInfo(monitor, &info))
        return;
    const RECT work = info.rcWork;
    RECT& client = params->rgrc[0];
    if (client.left < work.left)
        client.left = work.left;
    if (client.top < work.top)
        client.top = work.top;
    if (client.right > work.right)
        client.right = work.right;
    if (client.bottom > work.bottom)
        client.bottom = work.bottom;
}

#endif // _WIN32
#endif // WINDOWS_FRAME_H
