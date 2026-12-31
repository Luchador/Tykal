#include "CreationPanel.h"
#include "Layout.h"
#include <algorithm>
#include <charconv>
#include <sstream>

namespace editor
{
namespace
{
constexpr int firstField = 1300;
COLORREF color(SDL_Color c) { return RGB(c.r, c.g, c.b); }
}

bool CreationPanel::create(HWND frame, HWND viewport)
{
    view = viewport;
    // A sibling above the SDL window keeps the native controls out of its back buffer.
    panel = CreateWindowExW(0, WC_STATICW, L"", WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS | SS_NOTIFY,
                            0, 0, 0, 0, frame, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!panel || !SetWindowSubclass(panel, process, 1, reinterpret_cast<DWORD_PTR>(this))) return false;
    for (int i = 0; i < 3; ++i) {
        fields[i].edit = CreateWindowExW(0, WC_EDITW, L"", WS_CHILD | WS_TABSTOP | ES_CENTER | ES_AUTOHSCROLL,
                                        0, 0, 0, 0, panel, reinterpret_cast<HMENU>(INT_PTR(firstField + i)),
                                        GetModuleHandleW(nullptr), nullptr);
        if (!fields[i].edit) return false;
        SendMessageW(fields[i].edit, EM_SETLIMITTEXT, 32, 0);
    }
    return true;
}

void CreationPanel::open(int index, const tykal::Primitive& p)
{
    using tykal::Shape;
    selected = index;
    primitive = p;
    count = 0;
    const auto add = [&](const wchar_t* label, Property property) {
        fields[count].label = label;
        fields[count++].property = property;
    };
    if (p.shape == Shape::Plane) {
        add(L"Width (m)", Property::Size);
        add(L"Depth (m)", Property::Height);
    } else if (p.shape == Shape::Cube) {
        add(L"Size (m)", Property::Size);
    } else {
        add(L"Radius (m)", Property::Size);
        if (p.shape == Shape::Cylinder || p.shape == Shape::Cone) add(L"Height (m)", Property::Height);
        add(L"Segments", Property::Segments);
        if (p.shape == Shape::Sphere) add(L"Rings", Property::Rings);
    }
    for (int i = 0; i < 3; ++i) {
        if (i < count) format(i);
        ShowWindow(fields[i].edit, i < count ? SW_SHOWNA : SW_HIDE);
    }
    arrange(dpi, font);
}

void CreationPanel::close()
{
    if (selected < 0) return;
    selected = -1;
    if (IsChild(panel, GetFocus())) SetFocus(view);
    ShowWindow(panel, SW_HIDE);
    navigation.dirty = true;
}

void CreationPanel::arrange(int newDpi, HFONT newFont)
{
    dpi = newDpi;
    font = newFont;
    if (selected < 0) return;
    RECT area{};
    GetWindowRect(view, &area);
    MapWindowPoints(nullptr, GetParent(panel), reinterpret_cast<POINT*>(&area), 2);
    const int margin = pixels(10, dpi);
    const int width = pixels(198, dpi);
    const int height = pixels(39 + count * 30, dpi);
    SetWindowPos(panel, HWND_TOP, area.left + margin, area.bottom - margin - height,
                 width, height, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    for (int i = 0; i < count; ++i) {
        SendMessageW(fields[i].edit, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
        MoveWindow(fields[i].edit, pixels(101, dpi), pixels(35 + 30 * i, dpi),
                   pixels(85, dpi), pixels(20, dpi), TRUE);
    }
    InvalidateRect(panel, nullptr, FALSE);
}

void CreationPanel::format(int i)
{
    double value = primitive.size;
    switch (fields[i].property) {
    case Property::Height: value = primitive.height; break;
    case Property::Segments: value = primitive.segments; break;
    case Property::Rings: value = primitive.rings; break;
    case Property::Size: break;
    }
    char buffer[64];
    const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
    formatting = true;
    SetWindowTextW(fields[i].edit, std::wstring(buffer, result.ptr).c_str());
    formatting = false;
}

bool CreationPanel::preview(int i)
{
    // Keep incomplete input (e.g. "0.") in the edit box without building invalid geometry.
    wchar_t text[33]{};
    GetWindowTextW(fields[i].edit, text, 33);
    std::wistringstream input(text);
    input.imbue(std::locale::classic());
    auto next = primitive;
    switch (fields[i].property) {
    case Property::Size: input >> next.size; break;
    case Property::Height: input >> next.height; break;
    case Property::Segments: input >> next.segments; break;
    case Property::Rings: input >> next.rings; break;
    }
    wchar_t extra;
    if (!input || (input >> extra) || !next.valid()) return false;
    // Initial dimensions grow from the clicked footprint. Later gizmo edits
    // use the centre and end this panel's creation session.
    next.transform.position = primitive.transform.position - primitive.centreOffset() + next.centreOffset();
    if (document.refineGeometry(selected, next)) {
        primitive = next;
        navigation.dirty = true;
    }
    return true;
}

bool CreationPanel::handleKey(const MSG& msg)
{
    if (selected < 0 || msg.message != WM_KEYDOWN || GetParent(msg.hwnd) != panel) return false;
    const int i = GetDlgCtrlID(msg.hwnd) - firstField;
    if (i < 0 || i >= count) return false;
    if (msg.wParam == VK_TAB) {
        SetFocus(fields[(i + ((GetKeyState(VK_SHIFT) & 0x8000) ? count - 1 : 1)) % count].edit);
    } else if (msg.wParam == VK_RETURN || msg.wParam == VK_ESCAPE) {
        if (msg.wParam == VK_ESCAPE) {
            if (document.refineGeometry(selected, beforeEdit)) navigation.dirty = true;
            primitive = beforeEdit;
            format(i);
        }
        SetFocus(view);
    } else return false;
    return true;
}

void CreationPanel::paint()
{
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(panel, &ps);
    const int saved = SaveDC(dc);
    const bool system = style.usesHighContrast();
    const auto brush = static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
    RECT area{};
    GetClientRect(panel, &area);
    SetDCBrushColor(dc, system ? GetSysColor(COLOR_WINDOW) : color(theme::panel));
    FillRect(dc, &area, brush);
    RECT title{0, 0, area.right, pixels(28, dpi)};
    SetDCBrushColor(dc, system ? GetSysColor(COLOR_HIGHLIGHT) : color(theme::header));
    FillRect(dc, &title, brush);
    if (font) SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, system ? GetSysColor(COLOR_HIGHLIGHTTEXT) : color(theme::text));
    title.left = pixels(10, dpi);
    const auto caption = std::wstring(L"Create ") + shapeNames[int(primitive.shape)];
    DrawTextW(dc, caption.c_str(), -1, &title, DT_SINGLELINE | DT_VCENTER);
    SetTextColor(dc, system ? GetSysColor(COLOR_WINDOWTEXT) : color(theme::text));
    for (int i = 0; i < count; ++i) {
        RECT box{};
        GetWindowRect(fields[i].edit, &box);
        MapWindowPoints(nullptr, panel, reinterpret_cast<POINT*>(&box), 2);
        RECT label{title.left, box.top, box.left, box.bottom};
        DrawTextW(dc, fields[i].label, -1, &label, DT_SINGLELINE | DT_VCENTER);
        InflateRect(&box, pixels(2, dpi), pixels(2, dpi));
        SetDCBrushColor(dc, system ? GetSysColor(COLOR_WINDOW) : color(theme::chrome));
        FillRect(dc, &box, brush);
        if (system || GetFocus() == fields[i].edit) {
            SetDCBrushColor(dc, system ? GetSysColor(COLOR_WINDOWTEXT) : color(theme::accent));
            FrameRect(dc, &box, brush);
        }
    }
    SetDCBrushColor(dc, system ? GetSysColor(COLOR_WINDOWTEXT) : color(theme::divider));
    FrameRect(dc, &area, brush);
    RestoreDC(dc, saved);
    EndPaint(panel, &ps);
}

LRESULT CALLBACK CreationPanel::process(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR data)
{
    auto& self = *reinterpret_cast<CreationPanel*>(data);
    switch (msg) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: self.paint(); return 0;
    case WM_LBUTTONDOWN: SetFocus(self.view); return 0;
    case WM_CTLCOLOREDIT:
        if (!self.style.usesHighContrast()) {
            HDC dc = reinterpret_cast<HDC>(wp);
            SetTextColor(dc, color(theme::text));
            SetBkColor(dc, color(theme::chrome));
            SetDCBrushColor(dc, color(theme::chrome));
            return reinterpret_cast<LRESULT>(GetStockObject(DC_BRUSH));
        }
        break;
    case WM_COMMAND: {
        const int i = LOWORD(wp) - firstField;
        if (self.selected < 0 || self.formatting || i < 0 || i >= self.count) break;
        switch (HIWORD(wp)) {
        case EN_CHANGE: self.preview(i); break;
        case EN_KILLFOCUS:
            // A partially typed number may have produced a valid intermediate
            // preview. Never silently accept just the prefix of invalid input.
            if (!self.preview(i)) {
                if (self.document.refineGeometry(self.selected, self.beforeEdit)) self.navigation.dirty = true;
                self.primitive = self.beforeEdit;
                MessageBeep(MB_ICONWARNING);
            }
            self.format(i);
            break;
        case EN_SETFOCUS:
            self.beforeEdit = self.primitive;
            SendMessageW(self.fields[i].edit, EM_SETSEL, 0, -1);
            break;
        }
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}
}
