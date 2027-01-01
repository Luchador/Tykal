#pragma once

#include "TransformSettings.h"
#include "CameraSpeed.h"
#include <windows.h>

namespace editor
{
class Toolbar
{
public:
    TransformSettings settings;
    int height = 0;

    explicit Toolbar(CameraSpeed& value) : speed(value) {}
    Toolbar(const Toolbar&) = delete;
    Toolbar& operator=(const Toolbar&) = delete;
    ~Toolbar();
    bool create(HWND frame);
    void arrange(int dpi, int available, int width);
    bool isSlider(HWND control) const { return slider && control == slider; }
    void repaintSlider() const;
    void scroll();
    void wheel(int delta);
    void paintSlider(HDC dc) const;
    void paintBar(HDC dc, int width, HFONT font, bool contrast) const;
    bool draw(const DRAWITEMSTRUCT& item, HFONT font, bool contrast) const;
    bool click(int id);
    void setMode(int component);
    void adjust(int direction);

private:
    CameraSpeed& speed;
    HWND slider = nullptr;
    RECT captionRect{};
    int dpi = 96;
    HWND modes[4]{};
    int selectedMode = -1;
    HWND snap = nullptr, space = nullptr;
    HBITMAP icons[4]{};
    void update();
};
}
