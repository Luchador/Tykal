#include "Navigation.h"

#include <commctrl.h>
#include <SDL3/SDL.h>
#include <algorithm>

namespace editor
{
bool Navigation::attach(HWND viewport)
{
    window = viewport;
    return SetWindowSubclass(window, process, 1, reinterpret_cast<DWORD_PTR>(this)) != FALSE;
}

void Navigation::detach()
{
    cancel();
    if (window) {
        RemoveWindowSubclass(window, process, 1);
        window = nullptr;
    }
}

void Navigation::startTimer()
{
    if (!timer) {
        previousTick = SDL_GetTicksNS();
        timer = SetTimer(window, 0x5459, 16, nullptr);
    }
}

void Navigation::endLook()
{
    if (!looking) {
        return;
    }
    looking = false;
    if (GetCapture() == window) {
        ReleaseCapture();
    }
    if (GetForegroundWindow() == GetAncestor(window, GA_ROOT)) {
        SetCursorPos(savedCursor.x, savedCursor.y);
    }
    SetCursor(LoadCursorW(nullptr, IDC_ARROW));
}

void Navigation::cancel()
{
    endLook();
    if (timer) {
        KillTimer(window, timer);
        timer = 0;
    }
}

void Navigation::tick()
{
    if (GetFocus() != window || GetForegroundWindow() != GetAncestor(window, GA_ROOT)) {
        cancel();
        return;
    }
    const Uint64 now = SDL_GetTicksNS();
    const double seconds = std::min(0.05, double(now - previousTick) / 1e9);
    previousTick = now;
    const auto down = [](int key) { return (GetKeyState(key) & 0x8000) != 0; };

    if (looking && !down(VK_RBUTTON)) {
        endLook();
    }
    if (looking) {
        // Recenter each tick so looking around never stops at a screen edge.
        POINT cursor;
        if (GetCursorPos(&cursor) && (cursor.x != center.x || cursor.y != center.y)) {
            if (SetCursorPos(center.x, center.y)) {
                camera.look(cursor.x - center.x, cursor.y - center.y);
                dirty = true;
            } else {
                endLook();
            }
        }
    }
    const int ahead = (looking && down('W')) - down('S');
    const int sideways = down('D') - down('A');
    const int vertical = (looking && down('E')) - down('Q');
    if ((ahead || sideways || vertical) && !down(VK_CONTROL) && !down(VK_MENU)) {
        camera.move(ahead, sideways, vertical, seconds, speed.metresPerSecond());
        dirty = true;
    } else if (!looking) {
        cancel();
    }
}

LRESULT CALLBACK Navigation::process(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR data)
{
    auto& nav = *reinterpret_cast<Navigation*>(data);
    switch (msg) {
    case WM_LBUTTONDOWN:
        SetFocus(hwnd);
        break;
    case WM_RBUTTONDOWN: {
        SetFocus(hwnd);
        RECT area;
        if (nav.looking || !GetClientRect(hwnd, &area) || !GetCursorPos(&nav.savedCursor)) {
            return 0;
        }
        nav.center = {area.right / 2, area.bottom / 2};
        if (!ClientToScreen(hwnd, &nav.center)) {
            return 0;
        }
        nav.startTimer();
        if (nav.timer) {
            SetCapture(hwnd);
            nav.looking = GetCapture() == hwnd;
            if (nav.looking) {
                SetCursor(nullptr);
                if (!SetCursorPos(nav.center.x, nav.center.y)) {
                    nav.endLook();
                }
            }
        }
        return 0;
    }
    case WM_RBUTTONUP: {
        // Include any final motion between the last timer tick and release.
        POINT cursor;
        if (nav.looking && GetCursorPos(&cursor)) {
            nav.camera.look(cursor.x - nav.center.x, cursor.y - nav.center.y);
            nav.dirty = true;
        }
        nav.endLook();
        return 0;
    }
    case WM_MOUSEMOVE:
        if (nav.looking) {
            SetCursor(nullptr);
            return 0;
        }
        break;
    case WM_SETCURSOR:
        if (nav.looking) {
            SetCursor(nullptr);
            return TRUE;
        }
        break;
    case WM_KEYDOWN:
    case WM_KEYUP:
        if (wp == 'W' || wp == 'A' || wp == 'S' || wp == 'D' || wp == 'Q' || wp == 'E') {
            nav.startTimer();
        } else if (msg == WM_KEYDOWN && wp == VK_HOME) {
            nav.camera = Camera{};
            nav.dirty = true;
        } else if (msg == WM_KEYDOWN && wp == VK_ESCAPE) {
            nav.cancel();
        }
        break;
    case WM_TIMER:
        if (nav.timer && wp == nav.timer) {
            nav.tick();
            return 0;
        }
        break;
    case WM_CAPTURECHANGED:
        nav.endLook();
        break;
    case WM_KILLFOCUS:
    case WM_CANCELMODE:
        nav.cancel();
        break;
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}
}
