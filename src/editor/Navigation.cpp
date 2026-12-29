#include "Navigation.h"
#include "Framing.h"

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

void Navigation::zoomTo(const Camera& target)
{
    cancel();
    if (camera.sameView(target)) return;
    startTimer();
    if (timer) zoom = Zoom{camera, target, SDL_GetTicksNS()};
    else {
        camera = target;
        dirty = true;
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
    stopZoom();
    endLook();
    if (timer) {
        KillTimer(window, timer);
        timer = 0;
    }
}

void Navigation::trackLook()
{
    POINT cursor;
    if (!GetCursorPos(&cursor)) return;
    const POINT origin = centred ? center : savedCursor;
    const int dx = cursor.x - origin.x;
    const int dy = cursor.y - origin.y;
    // Give a right-click the normal Windows drag tolerance. Once the mouse
    // travels past it, keep recentering for unrestricted camera rotation.
    if (!centred && std::abs(dx) < GetSystemMetrics(SM_CXDRAG) &&
        std::abs(dy) < GetSystemMetrics(SM_CYDRAG)) return;
    if (!dx && !dy) return;
    menuClick = false;
    if (!SetCursorPos(center.x, center.y)) {
        endLook();
        return;
    }
    centred = true;
    camera.look(dx, dy);
    dirty = true;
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
    if (looking) trackLook();
    const int ahead = (looking && down('W')) - down('S');
    const int sideways = down('D') - down('A');
    const int vertical = (looking && down('E')) - down('Q');
    if ((ahead || sideways || vertical) && !down(VK_CONTROL) && !down(VK_MENU)) {
        menuClick = false;
        stopZoom();
        camera.move(ahead, sideways, vertical, seconds, speed.metresPerSecond());
        dirty = true;
    } else if (zoom) {
        camera = zoomStep(zoom->start, zoom->target, double(now - zoom->started) / 1e9);
        dirty = true;
        if (camera.sameView(zoom->target)) cancel();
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
        nav.stopZoom();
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
                nav.menuClick = true;
                nav.centred = false;
                SetCursor(nullptr);
            }
        }
        return 0;
    }
    case WM_RBUTTONUP: {
        if (!nav.looking) return 0;
        nav.trackLook();
        const bool open = nav.looking && nav.menuClick;
        nav.endLook();
        if (open) {
            SendMessageW(GetParent(hwnd), WM_CONTEXTMENU, reinterpret_cast<WPARAM>(hwnd),
                         MAKELPARAM(nav.savedCursor.x, nav.savedCursor.y));
        }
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
            if (nav.looking) nav.menuClick = false;
            nav.startTimer();
        } else if (msg == WM_KEYDOWN && wp == VK_HOME) {
            nav.menuClick = false;
            nav.stopZoom();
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
