#pragma once

#include "LevelDocument.h"
#include "Navigation.h"
#include "WinTheme.h"
#include "TransformSettings.h"
#include <commctrl.h>
#include <array>

namespace editor
{
class TransformPanel
{
public:
    TransformPanel(LevelDocument& doc, Navigation& nav, const WinTheme& colors,
                   const TransformSettings& settings)
        : document(doc), navigation(nav), style(colors), grid(settings) {}
    bool create(HWND body);
    void arrange(int dpi, HFONT font);
    void bind(int index);
    void commit();
    void refreshTransform()
    {
        for (int i = 0; i < fieldCount; ++i) format(i);
    }
    bool handleKey(const MSG& msg);

private:
    LevelDocument& document;
    Navigation& navigation;
    const WinTheme& style;
    const TransformSettings& grid;
    HWND panel = nullptr;
    static constexpr int fieldCount = 10;
    bool visible(int field) const;
    int row(int field) const;
    RECT swatch{};
    void chooseColor();
    std::array<HWND, fieldCount> fields{};
    HFONT font = nullptr;
    int dpi = 96;
    int selected = -1;
    int offset = 0;
    bool layingOut = false;

    void format(int field);
    void apply(int field);
    void scroll(int top);
    void paint();
    static LRESULT CALLBACK process(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
};
}
