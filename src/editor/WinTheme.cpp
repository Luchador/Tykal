#include "Resource.h"
#include "WinTheme.h"
#include "Layout.h"

#include <commctrl.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <algorithm>
#include <cwctype>

namespace editor
{
namespace
{
constexpr COLORREF rgb(SDL_Color color)
{
    return RGB(color.r, color.g, color.b);
}

void fill(HDC dc, RECT rect, COLORREF color)
{
    const COLORREF previous = SetDCBrushColor(dc, color);
    FillRect(dc, &rect, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    SetDCBrushColor(dc, previous);
}

void applyCaption(HWND frame, bool highContrast)
{
    // Windows 11 DWM attributes, also usable when compiling with an older SDK.
    constexpr DWORD immersiveDark = 20, captionColor = 35, textColor = 36;
    const BOOL dark = !highContrast;
    const COLORREF caption = highContrast ? 0xFFFFFFFFu : rgb(theme::chrome);
    const COLORREF title = highContrast ? 0xFFFFFFFFu : rgb(theme::text);
    DwmSetWindowAttribute(frame, immersiveDark, &dark, sizeof(dark));
    DwmSetWindowAttribute(frame, captionColor, &caption, sizeof(caption));
    DwmSetWindowAttribute(frame, textColor, &title, sizeof(title));
}

void setListColors(HWND list, COLORREF background, COLORREF text)
{
    ListView_SetBkColor(list, background);
    ListView_SetTextBkColor(list, background);
    ListView_SetTextColor(list, text);
}

void drawIcon(HDC dc, PanelIcon icon, int dpi, int y, COLORREF color)
{
    const int x = pixels(10, dpi);
    const auto point = [&](int u, int v) -> POINT { return {x + pixels(u, dpi), y + pixels(v, dpi)}; };
    const auto line = [&](int x1, int y1, int x2, int y2) {
        const POINT points[] = {point(x1, y1), point(x2, y2)};
        Polyline(dc, points, 2);
    };
    const auto box = [&](int u, int v, int w, int h) {
        const POINT a = point(u, v);
        const POINT b = point(u + w, v + h);
        Rectangle(dc, a.x, a.y, b.x, b.y);
    };
    HPEN pen = CreatePen(PS_SOLID, pixels(1, dpi), color);
    HGDIOBJ old = SelectObject(dc, pen);
    SelectObject(dc, GetStockObject(HOLLOW_BRUSH));
    switch (icon) {
    case PanelIcon::Folder: {
        const POINT outline[] = {point(1, 3), point(6, 3), point(8, 5), point(15, 5),
                                 point(15, 14), point(1, 14), point(1, 3)};
        Polyline(dc, outline, 7);
        line(1, 7, 15, 7);
        break;
    }
    case PanelIcon::Hierarchy:
        box(1, 1, 5, 5);
        line(3, 5, 3, 13);
        line(3, 8, 9, 8);
        line(3, 13, 9, 13);
        box(9, 6, 6, 4);
        box(9, 11, 6, 4);
        break;
    case PanelIcon::Sliders:
        for (int v : {3, 8, 13}) {
            const int u = v == 8 ? 9 : 4;
            line(1, v, u, v);
            box(u, v - 2, 4, 5);
            line(u + 3, v, 15, v);
        }
        break;
    }
    SelectObject(dc, old);
    DeleteObject(pen);
}
}

WinTheme::~WinTheme()
{
    if (folderMenu) DestroyMenu(folderMenu);
    if (fileMenu) DestroyMenu(fileMenu);
    if (modelMenu) DestroyMenu(modelMenu);
    if (viewportMenu) DestroyMenu(viewportMenu);
    if (menuFont) DeleteObject(menuFont);
    if (bar) DeleteObject(bar);
    if (popup) DeleteObject(popup);
}

void WinTheme::styleDialog(HWND dialog)
{
    HIGHCONTRASTW contrast{};
    contrast.cbSize = sizeof(contrast);
    const bool system = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
                        (contrast.dwFlags & HCF_HIGHCONTRASTON);
    applyCaption(dialog, system);
    if (system) {
        SetPropW(dialog, L"TykalHighContrast", reinterpret_cast<HANDLE>(1));
    } else {
        for (HWND child = GetWindow(dialog, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
            SetWindowTheme(child, L"DarkMode_Explorer", nullptr);
        }
    }
}

INT_PTR WinTheme::paintDialog(UINT message, WPARAM wp, LPARAM lp)
{
    if (message == WM_DRAWITEM) {
        const auto& item = *reinterpret_cast<const DRAWITEMSTRUCT*>(lp);
        if (item.CtlType != ODT_BUTTON) return FALSE;
        HDC dc = item.hDC;
        const int saved = SaveDC(dc);
        const bool system = GetPropW(GetParent(item.hwndItem), L"TykalHighContrast") != nullptr;
        const bool disabled = item.itemState & ODS_DISABLED;
        const bool active = item.itemState & ODS_SELECTED;
        const auto base = item.CtlID == IDOK && !disabled ? theme::selection : theme::hover;
        RECT rect = item.rcItem;
        fill(dc, rect, system ? GetSysColor(COLOR_BTNFACE) : rgb(active ? theme::grip : base));
        SetTextColor(dc, system ? GetSysColor(COLOR_BTNTEXT) : rgb(disabled ? theme::muted : theme::text));
        SetBkMode(dc, TRANSPARENT);
        wchar_t text[64]{};
        GetWindowTextW(item.hwndItem, text, 64);
        DrawTextW(dc, text, -1, &rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        if (item.itemState & ODS_FOCUS) {
            InflateRect(&rect, -3, -3);
            DrawFocusRect(dc, &rect);
        }
        RestoreDC(dc, saved);
        return TRUE;
    }
    if (message != WM_CTLCOLORDLG && message != WM_CTLCOLORSTATIC &&
        message != WM_CTLCOLOREDIT && message != WM_CTLCOLORLISTBOX) return FALSE;

    HWND control = reinterpret_cast<HWND>(lp);
    HWND dialog = message == WM_CTLCOLORDLG ? control : GetParent(control);
    if (GetPropW(dialog, L"TykalHighContrast")) return FALSE;
    HDC dc = reinterpret_cast<HDC>(wp);
    const auto bg = rgb(message == WM_CTLCOLOREDIT || message == WM_CTLCOLORLISTBOX ?
                        theme::chrome : theme::panel);
    SetTextColor(dc, rgb(theme::text));
    SetBkColor(dc, bg);
    SetDCBrushColor(dc, bg);
    return reinterpret_cast<INT_PTR>(GetStockObject(DC_BRUSH));
}

void WinTheme::initialize(HWND frame)
{
    bar = CreateSolidBrush(rgb(theme::chrome));
    popup = CreateSolidBrush(rgb(theme::panel));
    // An empty popup has no final MENUITEM to terminate it in a MENU resource.
    const HMENU face = CreatePopupMenu();
    if (face && !AppendMenuW(GetMenu(frame), MF_POPUP, reinterpret_cast<UINT_PTR>(face), L"F&ace"))
        DestroyMenu(face);
    registerMenu(GetMenu(frame), true);
    modelMenu = CreatePopupMenu();
    folderMenu = CreatePopupMenu();
    fileMenu = CreatePopupMenu();
    for (HMENU menu : {modelMenu, folderMenu, fileMenu})
        AppendMenuW(menu, MF_STRING, IDM_NEW_FOLDER, L"&New Folder");
    registerMenu(folderMenu, false);
    AppendMenuW(modelMenu, MF_STRING, IDM_MODEL_IMPORT, L"&Import Model...");
    AppendMenuW(fileMenu, MF_STRING, IDM_MODEL_IMPORT, L"&Import Model...");
    AppendMenuW(fileMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(fileMenu, MF_STRING, IDM_DELETE_MODEL_FILE, L"&Delete File...");
    registerMenu(fileMenu, false);
    registerMenu(modelMenu, false);

    viewportMenu = CreatePopupMenu();
    HMENU shapes = CreatePopupMenu();
    AppendMenuW(viewportMenu, MF_POPUP, reinterpret_cast<UINT_PTR>(shapes), L"&Geometry");
    constexpr const wchar_t* items[] = {L"&Plane", L"C&ube", L"&Sphere", L"C&ylinder", L"C&ircle", L"C&one"};
    int id = 1;
    for (auto label : items) AppendMenuW(shapes, MF_STRING, id++, label);
    HMENU lights = CreatePopupMenu();
    AppendMenuW(viewportMenu, MF_POPUP, reinterpret_cast<UINT_PTR>(lights), L"&Lights");
    AppendMenuW(lights, MF_STRING, id++, L"&Directional Light");
    AppendMenuW(lights, MF_STRING, id++, L"&Ambient Light");
    registerMenu(viewportMenu, false);
}

int WinTheme::creationPopup(HWND frame, POINT point, bool directional, bool ambient) const
{
    HMENU lights = GetSubMenu(viewportMenu, 1);
    EnableMenuItem(lights, 0, MF_BYPOSITION | (directional ? MF_ENABLED : MF_GRAYED));
    EnableMenuItem(lights, 1, MF_BYPOSITION | (ambient ? MF_ENABLED : MF_GRAYED));
    return TrackPopupMenuEx(viewportMenu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                            point.x, point.y, frame, nullptr) - 1;
}

UINT WinTheme::browserPopup(HWND frame, POINT point, bool models, bool onFile) const
{
    return TrackPopupMenuEx(onFile ? fileMenu : models ? modelMenu : folderMenu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                            point.x, point.y, frame, nullptr);
}

void WinTheme::paintTab(const DRAWITEMSTRUCT& item, bool active, int dpi) const
{
    const auto dc = item.hDC;
    const int saved = SaveDC(dc);
    RECT area = item.rcItem;
    const auto background = (item.itemState & ODS_SELECTED) ? theme::selection :
                            active ? theme::panel : theme::chrome;
    fill(dc, area, highContrast ? GetSysColor(COLOR_BTNFACE) : rgb(background));
    if (menuFont) SelectObject(dc, menuFont);
    SetTextColor(dc, highContrast ? GetSysColor(COLOR_BTNTEXT) : rgb(active ? theme::text : theme::muted));
    SetBkMode(dc, TRANSPARENT);
    wchar_t label[32]{};
    GetWindowTextW(item.hwndItem, label, 32);
    DrawTextW(dc, label, -1, &area, DT_SINGLELINE | DT_CENTER | DT_VCENTER | DT_END_ELLIPSIS);
    if (item.itemState & ODS_FOCUS) DrawFocusRect(dc, &area);
    if (active) {
        area.top = area.bottom - pixels(2, dpi);
        fill(dc, area, highContrast ? GetSysColor(COLOR_HIGHLIGHT) : rgb(theme::accent));
    }
    RestoreDC(dc, saved);
}

void WinTheme::registerMenu(HMENU menu, bool top)
{
    for (int i = 0; i < GetMenuItemCount(menu); ++i) {
        MENUITEMINFOW item{};
        item.cbSize = sizeof(item);
        item.fMask = MIIM_FTYPE | MIIM_SUBMENU | MIIM_STRING;
        if (!GetMenuItemInfoW(menu, i, TRUE, &item) || (item.fType & MFT_SEPARATOR)) {
            continue;
        }
        std::wstring label(item.cch + 1, L'\0');
        item.dwTypeData = label.data();
        ++item.cch;
        if (!GetMenuItemInfoW(menu, i, TRUE, &item)) {
            continue;
        }
        label.resize(item.cch);
        entries.push_back({menu, i, top, label});
        item.fMask = MIIM_FTYPE | MIIM_DATA;
        item.fType |= MFT_OWNERDRAW;
        item.dwItemData = reinterpret_cast<ULONG_PTR>(&entries.back());
        SetMenuItemInfoW(menu, i, TRUE, &item);
        if (item.hSubMenu) {
            registerMenu(item.hSubMenu, false);
        }
    }
}

void WinTheme::apply(HWND frame, HWND browser, HWND outliner, HWND properties, HWND folders)
{
    NONCLIENTMETRICSW metrics{};
    metrics.cbSize = sizeof(metrics);
    if (SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0, GetDpiForWindow(frame))) {
        if (HFONT font = CreateFontIndirectW(&metrics.lfMenuFont)) {
            if (menuFont) DeleteObject(menuFont);
            menuFont = font;
        }
    }
    HIGHCONTRASTW contrast{};
    contrast.cbSize = sizeof(contrast);
    highContrast = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
                   (contrast.dwFlags & HCF_HIGHCONTRASTON);

    applyCaption(frame, highContrast);

    for (HWND control : {browser, outliner, properties, folders}) {
        SetWindowTheme(control, highContrast ? nullptr : L"DarkMode_Explorer", nullptr);
    }
    const COLORREF body = highContrast ? GetSysColor(COLOR_WINDOW) : rgb(theme::panel);
    const COLORREF text = highContrast ? GetSysColor(COLOR_WINDOWTEXT) : rgb(theme::text);
    setListColors(browser, body, text);
    for (HWND tree : {outliner, folders}) {
        TreeView_SetBkColor(tree, body);
        TreeView_SetTextColor(tree, text);
        TreeView_SetLineColor(tree, highContrast ? text : rgb(theme::grip));
    }

    MENUINFO info{};
    info.cbSize = sizeof(info);
    info.fMask = MIM_BACKGROUND | MIM_APPLYTOSUBMENUS;
    info.hbrBack = highContrast ? GetSysColorBrush(COLOR_MENU) : popup;
    SetMenuInfo(GetMenu(frame), &info);
    SetMenuInfo(folderMenu, &info);
    SetMenuInfo(fileMenu, &info);
    SetMenuInfo(modelMenu, &info);
    SetMenuInfo(viewportMenu, &info);
    info.fMask = MIM_BACKGROUND;
    info.hbrBack = highContrast ? GetSysColorBrush(COLOR_MENUBAR) : bar;
    SetMenuInfo(GetMenu(frame), &info);
    DrawMenuBar(frame);
    RedrawWindow(frame, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_FRAME);
}

void WinTheme::paintHeading(const DRAWITEMSTRUCT& item, PanelIcon icon, HFONT font, int dpi) const
{
    HDC dc = item.hDC;
    const int saved = SaveDC(dc);
    RECT rect = item.rcItem;
    fill(dc, rect, highContrast ? GetSysColor(COLOR_BTNFACE) : rgb(theme::header));
    RECT edge = rect;
    edge.top = edge.bottom - 1;
    fill(dc, edge, highContrast ? GetSysColor(COLOR_BTNTEXT) : rgb(theme::divider));

    const COLORREF text = highContrast ? GetSysColor(COLOR_BTNTEXT) : rgb(theme::text);
    drawIcon(dc, icon, dpi, (rect.bottom - pixels(16, dpi)) / 2, highContrast ? text : rgb(theme::muted));
    wchar_t label[64]{};
    GetWindowTextW(item.hwndItem, label, 64);
    SelectObject(dc, font ? font : GetStockObject(DEFAULT_GUI_FONT));
    SetTextColor(dc, text);
    SetBkMode(dc, TRANSPARENT);
    rect.left += pixels(34, dpi);
    rect.right -= pixels(6, dpi);
    DrawTextW(dc, label, -1, &rect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    RestoreDC(dc, saved);
}

void WinTheme::paintDivider(HDC dc, const RECT& rect, bool handle, bool active) const
{
    const SDL_Color color = active ? theme::accent : (handle ? theme::grip : theme::divider);
    fill(dc, rect, highContrast ? GetSysColor(handle ? COLOR_BTNTEXT : COLOR_BTNFACE) : rgb(color));
}

const WinTheme::Entry* WinTheme::findEntry(ULONG_PTR data) const
{
    for (const Entry& entry : entries) {
        if (data == reinterpret_cast<ULONG_PTR>(&entry)) return &entry;
    }
    return nullptr;
}

void WinTheme::paintMenuEdge(HWND frame) const
{
    if (highContrast || !bar || !GetMenu(frame) || IsIconic(frame)) {
        return;
    }

    // Windows draws a one-pixel separator outside the owner-drawn menu.
    // Locate it from the client origin, independent of DPI and frame borders.
    RECT window{}, client{};
    POINT origin{};
    if (!GetWindowRect(frame, &window) || !GetClientRect(frame, &client) ||
        !ClientToScreen(frame, &origin) || IsRectEmpty(&client)) {
        return;
    }

    const LONG left = origin.x - window.left;
    const LONG bottom = origin.y - window.top;
    const RECT edge{left, bottom - 1, left + client.right, bottom};
    if (HDC dc = GetWindowDC(frame)) {
        FillRect(dc, &edge, bar);
        ReleaseDC(frame, dc);
    }
}

bool WinTheme::measureMenu(HWND frame, MEASUREITEMSTRUCT& item, int dpi) const
{
    const Entry* entry = findEntry(item.itemData);
    if (!entry) return false;
    HDC dc = GetDC(frame);
    if (!dc) return false;
    HGDIOBJ old = menuFont ? SelectObject(dc, menuFont) : nullptr;
    RECT bounds{};
    DrawTextW(dc, entry->label.c_str(), -1, &bounds, DT_CALCRECT | DT_SINGLELINE);
    if (old) SelectObject(dc, old);
    ReleaseDC(frame, dc);
    item.itemWidth = bounds.right + pixels(entry->top ? 16 : 120, dpi);
    item.itemHeight = std::max<LONG>(bounds.bottom + pixels(6, dpi), pixels(entry->top ? 24 : 26, dpi));
    return true;
}

bool WinTheme::paintMenu(const DRAWITEMSTRUCT& item, int dpi) const
{
    const Entry* entry = findEntry(item.itemData);
    if (!entry) return false;
    HDC dc = item.hDC;
    const int saved = SaveDC(dc);
    if (menuFont) SelectObject(dc, menuFont);
    const bool selected = (item.itemState & (ODS_SELECTED | ODS_HOTLIGHT)) != 0;
    const bool disabled = (item.itemState & (ODS_DISABLED | ODS_GRAYED)) != 0;
    const SDL_Color background = entry->top ? theme::chrome : theme::panel;
    const SDL_Color highlight = entry->top ? theme::hover : theme::selection;
    RECT rect = item.rcItem;
    fill(dc, rect, highContrast ? GetSysColor(selected ? COLOR_HIGHLIGHT : COLOR_MENU)
                                : rgb(selected ? highlight : background));
    SetBkMode(dc, TRANSPARENT);
    const int systemText = disabled ? COLOR_GRAYTEXT : (selected ? COLOR_HIGHLIGHTTEXT : COLOR_MENUTEXT);
    SetTextColor(dc, highContrast ? GetSysColor(systemText) : rgb(disabled ? theme::muted : theme::text));
    UINT flags = DT_SINGLELINE | DT_VCENTER;
    if (item.itemState & ODS_NOACCEL) flags |= DT_HIDEPREFIX;
    if (entry->top) flags |= DT_CENTER;
    else rect.left += pixels(12, dpi);
    const auto tab = entry->label.find(L'\t');
    if (tab != std::wstring::npos) {
        rect.right -= pixels(12, dpi);
        DrawTextW(dc, entry->label.c_str() + tab + 1, -1, &rect, flags | DT_RIGHT);
    }
    DrawTextW(dc, entry->label.c_str(), tab == std::wstring::npos ? -1 : int(tab), &rect, flags);
    RestoreDC(dc, saved);
    return true;
}

LRESULT WinTheme::menuKey(HMENU menu, wchar_t key) const
{
    for (const Entry& entry : entries) {
        if (entry.menu != menu) continue;
        if (GetMenuState(menu, entry.position, MF_BYPOSITION) & (MF_GRAYED | MF_DISABLED)) continue;
        const auto marker = entry.label.find(L'&');
        if (marker != std::wstring::npos && marker + 1 < entry.label.size() &&
            std::towupper(entry.label[marker + 1]) == std::towupper(key)) {
            return MAKELRESULT(entry.position, MNC_EXECUTE);
        }
    }
    return MAKELRESULT(0, MNC_IGNORE);
}
}
