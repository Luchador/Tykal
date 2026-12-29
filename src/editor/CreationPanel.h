#pragma once

#include "LevelDocument.h"
#include "Navigation.h"
#include "WinTheme.h"
#include <commctrl.h>

namespace editor
{
inline constexpr const wchar_t* shapeNames[] = {L"Plane", L"Cube", L"Sphere", L"Cylinder", L"Circle", L"Cone"};
static_assert(sizeof(shapeNames) / sizeof(*shapeNames) == int(tykal::Shape::Count));

// Exists for the duration of the editor, but only binds to a freshly created shape.
class CreationPanel
{
public:
    CreationPanel(LevelDocument& doc, Navigation& nav, const WinTheme& colors)
        : document(doc), navigation(nav), style(colors) {}
    bool create(HWND frame, HWND viewport);
    void arrange(int dpi, HFONT font);
    void open(int index, const tykal::Primitive& p);
    void close();
    void selectionChanged(int index) { if (index != selected) close(); }
    bool handleKey(const MSG& msg);
    bool isEditing(HWND hwnd) const { return panel && IsChild(panel, hwnd); }

private:
    enum class Property { Size, Height, Segments, Rings };
    struct Field
    {
        HWND edit = nullptr;
        const wchar_t* label = nullptr;
        Property property = Property::Size;
    };
    LevelDocument& document;
    Navigation& navigation;
    const WinTheme& style;
    HWND panel = nullptr;
    HWND view = nullptr;
    HFONT font = nullptr;
    int dpi = 96;
    int selected = -1;
    tykal::Primitive primitive;
    tykal::Primitive beforeEdit;
    Field fields[3]{};
    int count = 0;
    bool formatting = false;
    void format(int i);
    bool preview(int i);
    void paint();
    static LRESULT CALLBACK process(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
};
}
