#pragma once

#include "Resource.h"
#include <windows.h>
#include <commctrl.h>
#include <filesystem>
#include <vector>

namespace editor
{
class WinTheme;

class ContentBrowser
{
public:
    static constexpr UINT_PTR previewTimer = 201;
    bool create(HWND body, int dpi);
    void place(HWND heading, int top, int width, int height, int header, int dpi);
    void resizeIcons(int dpi);
    void selectTab(int id);
    bool selected(UINT id) const { return id == active; }
    void contextMenu(POINT point, const WinTheme& style);
    std::filesystem::path dragSource(int index) const;
    void nextPreview();
    void destroy();

private:
    HWND frame = nullptr;
    HWND list = nullptr;
    HWND tabs[3]{};
    UINT active = IDC_MODELS;
    HIMAGELIST icons = nullptr;
    int side = 0;
    std::vector<std::filesystem::path> files;
    size_t pending = 0;

    void refresh(const std::filesystem::path& select = {});
    int thumbnail(const std::filesystem::path& file);
};
}
