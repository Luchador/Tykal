#pragma once

#include "Camera.h"
#include <optional>
#include <windows.h>

namespace editor
{
class Navigation
{
public:
    Camera camera;
    CameraSpeed speed;
    bool isLooking() const { return looking; }
    void usedWheel() { menuClick = false; }
    bool dirty = false;

    bool attach(HWND viewport);
    void detach();
    void cancel();
    void zoomTo(const Camera& target);
    void stopZoom() { zoom.reset(); }

private:
    struct Zoom
    {
        Camera start, target;
        unsigned long long started;
    };
    std::optional<Zoom> zoom;
    HWND window = nullptr;
    bool looking = false;
    bool menuClick = false;
    bool centred = false;
    void trackLook();
    POINT savedCursor{};
    POINT center{};
    UINT_PTR timer = 0;
    unsigned long long previousTick = 0;

    void startTimer();
    void tick();
    void endLook();
    static LRESULT CALLBACK process(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
};
}
