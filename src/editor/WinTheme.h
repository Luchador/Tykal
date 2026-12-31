#pragma once

#include "Theme.h"
#include <windows.h>
#include <deque>
#include <string>

namespace editor
{
enum class PanelIcon { Folder, Hierarchy, Sliders };

class WinTheme
{
public:
    WinTheme() = default;
    WinTheme(const WinTheme&) = delete;
    WinTheme& operator=(const WinTheme&) = delete;
    ~WinTheme();

    static void styleDialog(HWND dialog);
    static INT_PTR paintDialog(UINT message, WPARAM wp, LPARAM lp);
    bool usesHighContrast() const { return highContrast; }
    void initialize(HWND frame);
    void apply(HWND frame, HWND browser, HWND outliner, HWND properties, HWND folders);
    UINT browserPopup(HWND frame, POINT point, bool models, bool onFile) const;
    int creationPopup(HWND frame, POINT point, bool directional, bool ambient) const;
    void paintTab(const DRAWITEMSTRUCT& item, bool active, int dpi) const;
    void paintHeading(const DRAWITEMSTRUCT& item, PanelIcon icon, HFONT font, int dpi) const;
    void paintDivider(HDC dc, const RECT& rect, bool handle, bool active = false) const;
    void paintMenuEdge(HWND frame) const;
    bool measureMenu(HWND frame, MEASUREITEMSTRUCT& item, int dpi) const;
    bool paintMenu(const DRAWITEMSTRUCT& item, int dpi) const;
    LRESULT menuKey(HMENU menu, wchar_t key) const;

private:
    struct Entry
    {
        HMENU menu;
        int position;
        bool top;
        std::wstring label;
    };

    // Win32 retains the item data and background brushes for the menu's lifetime.
    std::deque<Entry> entries;
    HMENU folderMenu = nullptr;
    HMENU modelMenu = nullptr;
    HMENU fileMenu = nullptr;
    HMENU viewportMenu = nullptr;
    HFONT menuFont = nullptr;
    HBRUSH bar = nullptr;
    HBRUSH popup = nullptr;
    bool highContrast = false;

    void registerMenu(HMENU menu, bool top);
    const Entry* findEntry(ULONG_PTR data) const;
};
}
