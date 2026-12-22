#pragma once

#include "TransformSettings.h"
#include <windows.h>

namespace editor
{
class Toolbar
{
public:
    TransformSettings settings;
    int height = 0;

    Toolbar() = default;
    Toolbar(const Toolbar&) = delete;
    Toolbar& operator=(const Toolbar&) = delete;
    ~Toolbar();
    bool create(HWND frame);
    void arrange(int dpi, int available);
    void paintBar(HDC dc, int width, bool contrast) const;
    bool draw(const DRAWITEMSTRUCT& item, HFONT font, bool contrast) const;
    bool click(int id);
    void adjust(int direction);

private:
    int dpi = 96;
    HWND snap = nullptr, space = nullptr;
    HBITMAP icons[4]{};
    void update();
};
}
