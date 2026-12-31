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
    static constexpr UINT_PTR dragTimer = 202;
    bool create(HWND body, int dpi);
    void place(HWND heading, int top, int width, int height, int header, int dpi);
    void resizeIcons(int dpi);
    void selectTab(int id);
    HWND folderTree() const { return tree; }
    LRESULT treeNotify(const NMHDR* header, const WinTheme& style);
    bool tabMenu(HWND tab, POINT point, const WinTheme& style);
    bool selected(UINT id) const { return id == active; }
    std::filesystem::path contextMenu(POINT point, const WinTheme& style, int index = -1);
    std::filesystem::path folderAt(POINT point, bool highlight);
    void dragTick();
    void clearDrop();
    void refresh(const std::filesystem::path& select = {});
    std::filesystem::path dragSource(int index) const;
    void nextPreview();
    void destroy();

private:
    HWND frame = nullptr;
    HWND list = nullptr;
    HWND tree = nullptr;
    HTREEITEM hoveredFolder = nullptr;
    ULONGLONG hoverStart = 0;
    HIMAGELIST folderIcons = nullptr;
    std::filesystem::path root;
    std::filesystem::path selectedFolders[3];
    std::vector<std::filesystem::path> paths;
    bool rebuilding = false;
    HWND tabs[3]{};
    UINT active = IDC_MODELS;
    HIMAGELIST icons = nullptr;
    int side = 0;
    std::vector<std::filesystem::path> files;
    size_t pending = 0;

    std::filesystem::path& current() { return selectedFolders[active - IDC_MODELS]; }
    void rebuildTree();
    HTREEITEM insertFolder(HTREEITEM parent, const std::filesystem::path& path);
    void populate(HTREEITEM parent, const std::filesystem::path& path);
    void newFolder();
    int thumbnail(const std::filesystem::path& file);
};
}
