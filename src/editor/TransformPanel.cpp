#include "TransformPanel.h"
#include "Layout.h"

#include <algorithm>
#include <charconv>
#include <sstream>

namespace editor
{
namespace
{
using Model = tykal::ModelInstance;
constexpr Vec3 Model::*groups[] = {&Model::position, &Model::rotationDegrees, &Model::scale};
constexpr double Vec3::*axes[] = {&Vec3::x, &Vec3::y, &Vec3::z};
constexpr int groupHeight = 62;
constexpr int contentHeight = groupHeight * 3 + 6;
constexpr int firstId = 1200;

COLORREF rgb(SDL_Color color)
{
    return RGB(color.r, color.g, color.b);
}
}

bool TransformPanel::create(HWND body)
{
    panel = body;
    if (!SetWindowSubclass(panel, process, 1, reinterpret_cast<DWORD_PTR>(this))) return false;
    for (int i = 0; i < 9; ++i) {
        fields[i] = CreateWindowExW(0, WC_EDITW, L"", WS_CHILD | WS_TABSTOP | ES_AUTOHSCROLL | ES_CENTER,
                                    0, 0, 0, 0, panel, reinterpret_cast<HMENU>(INT_PTR(firstId + i)),
                                    GetModuleHandleW(nullptr), nullptr);
        if (!fields[i]) return false;
        SendMessageW(fields[i], EM_SETLIMITTEXT, 64, 0);
    }
    return true;
}

void TransformPanel::format(int field)
{
    const auto& models = document.scene().instances();
    if (selected < 0 || size_t(selected) >= models.size()) return;
    const auto value = (models[selected].*groups[field / 3]).*axes[field % 3];
    char buffer[64];
    const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
    const std::wstring text(buffer, result.ptr);
    SetWindowTextW(fields[field], text.c_str());
    SendMessageW(fields[field], EM_SETMODIFY, FALSE, 0);
}

void TransformPanel::bind(int index)
{
    selected = index;
    for (int i = 0; i < 9; ++i) {
        if (selected >= 0) format(i);
        ShowWindow(fields[i], selected >= 0 ? SW_SHOWNA : SW_HIDE);
    }
    scroll(0);
}

void TransformPanel::apply(int field)
{
    const auto& models = document.scene().instances();
    if (selected < 0 || size_t(selected) >= models.size() ||
        !SendMessageW(fields[field], EM_GETMODIFY, 0, 0)) return;
    wchar_t text[65]{};
    GetWindowTextW(fields[field], text, 65);
    std::wistringstream input(text);
    input.imbue(std::locale::classic());
    double value;
    wchar_t extra;
    if ((input >> value) && !(input >> extra) && std::isfinite(value)) {
        if (field < 3) value = grid.quantize(value);
        auto edited = models[selected];
        (edited.*groups[field / 3]).*axes[field % 3] = value;
        if (document.setTransform(selected, edited)) navigation.dirty = true;
    } else {
        MessageBeep(MB_ICONWARNING);
    }
    format(field);
}

void TransformPanel::commit()
{
    const HWND focus = GetFocus();
    for (int i = 0; i < 9; ++i) {
        if (fields[i] && focus == fields[i]) apply(i);
    }
}

bool TransformPanel::handleKey(const MSG& msg)
{
    if (msg.message != WM_KEYDOWN || GetParent(msg.hwnd) != panel) return false;
    const int i = GetDlgCtrlID(msg.hwnd) - firstId;
    if (i < 0 || i >= 9) return false;
    switch (msg.wParam) {
    case VK_RETURN: apply(i); break;
    case VK_ESCAPE: format(i); break;
    case VK_TAB:
        SetFocus(fields[(i + ((GetKeyState(VK_SHIFT) & 0x8000) ? 8 : 1)) % 9]);
        return true;
    default: return false;
    }
    SendMessageW(fields[i], EM_SETSEL, 0, -1);
    return true;
}

void TransformPanel::arrange(int newDpi, HFONT newFont)
{
    dpi = newDpi;
    if (font != newFont) {
        font = newFont;
        for (auto field : fields) SendMessageW(field, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    }
    scroll(offset);
}

void TransformPanel::scroll(int top)
{
    if (layingOut) return;
    layingOut = true;
    RECT rc{};
    GetClientRect(panel, &rc);
    SCROLLINFO info{};
    info.cbSize = sizeof(info);
    info.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
    info.nMax = selected >= 0 ? pixels(contentHeight, dpi) - 1 : 0;
    info.nPage = rc.bottom;
    info.nPos = top;
    SetScrollInfo(panel, SB_VERT, &info, TRUE);
    offset = GetScrollPos(panel, SB_VERT);
    GetClientRect(panel, &rc);
    const int margin = pixels(8, dpi);
    const int width = std::max(0, int(rc.right) - 2 * margin);
    for (int i = 0; i < 9; ++i) {
        const int col = i % 3;
        const int left = margin + width * col / 3 + pixels(16, dpi);
        const int right = margin + width * (col + 1) / 3 - pixels(2, dpi);
        MoveWindow(fields[i], left, pixels(groupHeight * (i / 3) + 32, dpi) - offset,
                   std::max(0, right - left), pixels(19, dpi), TRUE);
    }
    InvalidateRect(panel, nullptr, FALSE);
    layingOut = false;
}

void TransformPanel::paint()
{
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(panel, &ps);
    const int saved = SaveDC(dc);
    const bool system = style.usesHighContrast();
    const auto background = system ? GetSysColor(COLOR_WINDOW) : rgb(theme::properties);
    const auto text = system ? GetSysColor(COLOR_WINDOWTEXT) : rgb(theme::text);
    const auto brush = static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
    SetDCBrushColor(dc, background);
    FillRect(dc, &ps.rcPaint, brush);
    if (font) SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    RECT rc{};
    GetClientRect(panel, &rc);
    const int margin = pixels(8, dpi);
    constexpr const wchar_t* names[] = {L"Position (m)", L"Rotation (\u00B0)", L"Scale"};
    constexpr COLORREF colors[] = {RGB(246, 125, 125), RGB(137, 210, 122), RGB(120, 175, 255)};
    for (int i = 0; selected >= 0 && i < 9; ++i) {
        if (i % 3 == 0) {
            const int top = pixels(groupHeight * (i / 3) + 5, dpi) - offset;
            RECT title{margin, top, rc.right, top + pixels(20, dpi)};
            SetTextColor(dc, text);
            DrawTextW(dc, names[i / 3], -1, &title, DT_SINGLELINE | DT_VCENTER);
        }
        RECT box{};
        GetWindowRect(fields[i], &box);
        MapWindowPoints(nullptr, panel, reinterpret_cast<POINT*>(&box), 2);
        InflateRect(&box, pixels(1, dpi), pixels(3, dpi));
        SetDCBrushColor(dc, system ? background : rgb(theme::chrome));
        FillRect(dc, &box, brush);
        if (GetFocus() == fields[i] || system) {
            SetDCBrushColor(dc, system ? text : rgb(theme::accent));
            FrameRect(dc, &box, brush);
        }
        RECT axis{box.left - pixels(14, dpi), box.top, box.left, box.bottom};
        SetTextColor(dc, system ? text : colors[i % 3]);
        DrawTextW(dc, L"XYZ" + (i % 3), 1, &axis, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    RestoreDC(dc, saved);
    EndPaint(panel, &ps);
}

LRESULT CALLBACK TransformPanel::process(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR data)
{
    auto& self = *reinterpret_cast<TransformPanel*>(data);
    switch (msg) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: self.paint(); return 0;
    case WM_CTLCOLOREDIT:
        if (!self.style.usesHighContrast()) {
            HDC dc = reinterpret_cast<HDC>(wp);
            SetTextColor(dc, rgb(theme::text));
            SetBkColor(dc, rgb(theme::chrome));
            SetDCBrushColor(dc, rgb(theme::chrome));
            return reinterpret_cast<LRESULT>(GetStockObject(DC_BRUSH));
        }
        break;
    case WM_LBUTTONDOWN: SetFocus(hwnd); return 0;
    case WM_COMMAND: {
        const int i = LOWORD(wp) - firstId;
        if (i < 0 || i >= 9) break;
        if (HIWORD(wp) == EN_KILLFOCUS) self.apply(i);
        if (HIWORD(wp) == EN_SETFOCUS) {
            RECT area{};
            GetClientRect(hwnd, &area);
            const int top = pixels(groupHeight * (i / 3), self.dpi);
            const int bottom = top + pixels(groupHeight, self.dpi);
            if (top < self.offset) self.scroll(top);
            else if (bottom > self.offset + area.bottom) self.scroll(bottom - area.bottom);
            SendMessageW(self.fields[i], EM_SETSEL, 0, -1);
        }
        if (HIWORD(wp) == EN_SETFOCUS || HIWORD(wp) == EN_KILLFOCUS) InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_MOUSEWHEEL:
        self.scroll(self.offset - GET_WHEEL_DELTA_WPARAM(wp) * pixels(32, self.dpi) / WHEEL_DELTA);
        return 0;
    case WM_VSCROLL: {
        SCROLLINFO info{};
        info.cbSize = sizeof(info);
        info.fMask = SIF_ALL;
        GetScrollInfo(hwnd, SB_VERT, &info);
        int top = self.offset;
        switch (LOWORD(wp)) {
        case SB_LINEUP: top -= pixels(20, self.dpi); break;
        case SB_LINEDOWN: top += pixels(20, self.dpi); break;
        case SB_PAGEUP: top -= int(info.nPage); break;
        case SB_PAGEDOWN: top += int(info.nPage); break;
        case SB_THUMBTRACK: top = info.nTrackPos; break;
        }
        self.scroll(top);
        return 0;
    }
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}
}
