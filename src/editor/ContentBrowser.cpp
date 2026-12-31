#include "ContentBrowser.h"
#include "common/AssetFolders.h"
#include <shellapi.h>
#include <objbase.h>
#include "AssetPaths.h"
#include "Layout.h"
#include "ModelThumbnail.h"
#include "WinTheme.h"

#include <commdlg.h>
#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace editor
{
namespace fs = std::filesystem;

namespace
{
struct FolderDialog
{
    fs::path root, parent, created;

    static INT_PTR CALLBACK process(HWND dialog, UINT msg, WPARAM wp, LPARAM lp)
    {
        if (msg == WM_INITDIALOG) {
            SetWindowLongPtrW(dialog, DWLP_USER, lp);
            WinTheme::styleDialog(dialog);
            SendDlgItemMessageW(dialog, IDC_FOLDER_NAME, EM_SETLIMITTEXT, 255, 0);
            SetDlgItemTextW(dialog, IDC_FOLDER_NAME, L"New Folder");
            SendDlgItemMessageW(dialog, IDC_FOLDER_NAME, EM_SETSEL, 0, -1);
            return TRUE;
        }
        if (msg == WM_COMMAND && LOWORD(wp) == IDCANCEL) {
            EndDialog(dialog, IDCANCEL);
            return TRUE;
        }
        if (msg == WM_COMMAND && LOWORD(wp) == IDOK) {
            auto& state = *reinterpret_cast<FolderDialog*>(GetWindowLongPtrW(dialog, DWLP_USER));
            wchar_t name[256]{};
            GetDlgItemTextW(dialog, IDC_FOLDER_NAME, name, 256);
            try {
                state.created = tykal::createAssetFolder(state.root, state.parent, name);
                EndDialog(dialog, IDOK);
            } catch (const std::exception& error) {
                showError(dialog, state.root / state.parent, error);
                SetFocus(GetDlgItem(dialog, IDC_FOLDER_NAME));
                SendDlgItemMessageW(dialog, IDC_FOLDER_NAME, EM_SETSEL, 0, -1);
            }
            return TRUE;
        }
        return WinTheme::paintDialog(msg, wp, lp);
    }
};

constexpr const wchar_t* names[] = {L"Models", L"Textures", L"Particles"};
constexpr const wchar_t* directories[] = {L"models", L"textures", L"particles"};
}

void ContentBrowser::newFolder()
{
    FolderDialog dialog{root, current(), {}};
    const auto result = DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_NEW_FOLDER),
                                        frame, FolderDialog::process, reinterpret_cast<LPARAM>(&dialog));
    if (result == IDOK) {
        current() = dialog.created;
        rebuildTree();
        SetFocus(tree);
    } else if (result == -1) {
        MessageBoxW(frame, L"Could not open the folder dialog.", L"New Folder", MB_ICONERROR);
    }
}

HTREEITEM ContentBrowser::insertFolder(HTREEITEM parent, const fs::path& path)
{
    auto label = path.empty() ? std::wstring(names[active - IDC_MODELS]) : path.filename().wstring();
    TVINSERTSTRUCTW row{};
    row.hParent = parent;
    row.hInsertAfter = TVI_LAST;
    row.item.mask = TVIF_TEXT | TVIF_PARAM | TVIF_CHILDREN | TVIF_IMAGE | TVIF_SELECTEDIMAGE;
    row.item.pszText = label.data();
    row.item.lParam = static_cast<LPARAM>(paths.size());
    // Only look far enough ahead to decide whether to show the expand button.
    std::error_code ec;
    for (fs::directory_iterator it(root / path, ec), end; !ec && it != end; it.increment(ec)) {
        if (!tykal::assetLink(it->path()) && it->is_directory(ec)) {
            row.item.cChildren = 1;
            break;
        }
    }
    paths.push_back(path);
    return TreeView_InsertItem(tree, &row);
}

void ContentBrowser::populate(HTREEITEM parent, const fs::path& path)
{
    if (TreeView_GetChild(tree, parent)) return;
    const auto children = tykal::assetFolders(root, path);
    for (const auto& child : children) insertFolder(parent, child);
}

void ContentBrowser::rebuildTree()
{
    rebuilding = true;
    SendMessageW(tree, WM_SETREDRAW, FALSE, 0);
    TreeView_DeleteAllItems(tree);
    paths.clear();
    const auto wanted = current();
    current().clear();
    root.clear();
    try {
        root = tykal::assetPath(assetsDirectory(), directories[active - IDC_MODELS]);
        auto selected = insertFolder(TVI_ROOT, {});
        populate(selected, {});
        TreeView_Expand(tree, selected, TVE_EXPAND);
        // Reopen only the selected branch. A removed folder falls back to its nearest ancestor.
        for (const auto& part : wanted) {
            populate(selected, current());
            TreeView_Expand(tree, selected, TVE_EXPAND);
            const auto childPath = current() / part;
            TVITEMW item{};
            item.mask = TVIF_PARAM;
            item.hItem = TreeView_GetChild(tree, selected);
            while (item.hItem && TreeView_GetItem(tree, &item) && paths[item.lParam] != childPath)
                item.hItem = TreeView_GetNextSibling(tree, item.hItem);
            if (!item.hItem) break;
            current() = childPath;
            selected = item.hItem;
        }
        TreeView_SelectItem(tree, selected);
        TreeView_EnsureVisible(tree, selected);
    } catch (const std::exception& error) {
        showError(frame, root, error);
    }
    SendMessageW(tree, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(tree, nullptr, TRUE);
    rebuilding = false;
    refresh();
}

LRESULT ContentBrowser::treeNotify(const NMHDR* header, const WinTheme& style)
{
    if (rebuilding) return 0;
    if (header->code == NM_RCLICK) {
        POINT point{};
        GetCursorPos(&point);
        TVHITTESTINFO hit{};
        hit.pt = point;
        ScreenToClient(tree, &hit.pt);
        if (auto item = TreeView_HitTest(tree, &hit)) TreeView_SelectItem(tree, item);
        contextMenu(point, style);
        return TRUE;
    }
    if (header->code == TVN_SELCHANGEDW || header->code == TVN_ITEMEXPANDINGW) {
        const auto& change = *reinterpret_cast<const NMTREEVIEWW*>(header);
        const auto& item = change.itemNew;
        if (!item.hItem || size_t(item.lParam) >= paths.size()) return 0;
        const auto path = paths[item.lParam];
        if (header->code == TVN_SELCHANGEDW) {
            current() = path;
            refresh();
        } else if (change.action == TVE_EXPAND) {
            try {
                populate(item.hItem, path);
            } catch (const std::exception& error) {
                showError(frame, root / path, error);
                return TRUE;
            }
        }
    }
    return 0;
}

bool ContentBrowser::tabMenu(HWND tab, POINT point, const WinTheme& style)
{
    for (int i = 0; i < 3; ++i) {
        if (!tab || tab != tabs[i]) continue;
        selectTab(IDC_MODELS + i);
        if (point.x == -1 && point.y == -1) {
            RECT bounds{};
            GetWindowRect(tab, &bounds);
            point = {bounds.left, bounds.bottom};
        }
        contextMenu(point, style);
        return true;
    }
    return false;
}

bool ContentBrowser::create(HWND body, int dpi)
{
    list = body;
    frame = GetParent(list);
    tree = CreateWindowExW(0, WC_TREEVIEWW, L"Asset folders",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | TVS_HASBUTTONS | TVS_LINESATROOT |
        TVS_SHOWSELALWAYS | TVS_FULLROWSELECT | TVS_DISABLEDRAGDROP,
        0, 0, 0, 0, frame, reinterpret_cast<HMENU>(INT_PTR(IDC_FOLDER_TREE)), GetModuleHandleW(nullptr), nullptr);
    if (!tree) return false;
    TreeView_SetUnicodeFormat(tree, TRUE);
    TreeView_SetExtendedStyle(tree, TVS_EX_DOUBLEBUFFER, TVS_EX_DOUBLEBUFFER);
    for (int i = 0; i < 3; ++i) {
        tabs[i] = CreateWindowExW(0, WC_BUTTONW, names[i], WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                  0, 0, 0, 0, frame, reinterpret_cast<HMENU>(INT_PTR(IDC_MODELS + i)),
                                  GetModuleHandleW(nullptr), nullptr);
        if (!tabs[i]) return false;
    }
    ListView_SetExtendedListViewStyle(list, LVS_EX_DOUBLEBUFFER);
    resizeIcons(dpi);
    if (icons) rebuildTree();
    return icons != nullptr;
}

void ContentBrowser::place(HWND heading, int top, int width, int height, int header, int dpi)
{
    header = (std::min)(header, height);
    const int row = (std::min)(pixels(29, dpi), height - header);
    MoveWindow(heading, 0, top, width, header, TRUE);
    for (int i = 0; i < 3; ++i) {
        const int x = width * i / 3;
        MoveWindow(tabs[i], x, top + header, width * (i + 1) / 3 - x, row, TRUE);
    }
    const int availableHeight = height - header - row;
    const int folders = (std::min)(availableHeight / 3, pixels(184, dpi));
    const int gap = (std::min)(pixels(2, dpi), availableHeight - folders);
    MoveWindow(tree, 0, top + header + row, width, folders, TRUE);
    MoveWindow(list, 0, top + header + row + folders + gap, width, availableHeight - folders - gap, TRUE);
}

void ContentBrowser::resizeIcons(int dpi)
{
    TreeView_SetItemHeight(tree, pixels(23, dpi));
    const int folderIconSize = pixels(16, dpi);
    const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    SHFILEINFOW info{};
    if (SHGetFileInfoW(L"Folder", FILE_ATTRIBUTE_DIRECTORY, &info, sizeof(info),
                       SHGFI_USEFILEATTRIBUTES | SHGFI_ICON | SHGFI_SMALLICON)) {
        auto images = ImageList_Create(folderIconSize, folderIconSize, ILC_COLOR32 | ILC_MASK, 1, 1);
        if (images) {
            ImageList_AddIcon(images, info.hIcon);
            TreeView_SetImageList(tree, images, TVSIL_NORMAL);
            if (folderIcons) ImageList_Destroy(folderIcons);
            folderIcons = images;
        }
        DestroyIcon(info.hIcon);
    }
    if (SUCCEEDED(init)) CoUninitialize();
    const int size = pixels(96, dpi);
    auto next = ImageList_Create(size, size, ILC_COLOR32, 1, 8);
    if (!next) return;
    ListView_SetImageList(list, next, LVSIL_NORMAL);
    if (icons) ImageList_Destroy(icons);
    icons = next;
    side = size;
    ListView_SetIconSpacing(list, pixels(110, dpi), pixels(138, dpi));
    refresh();
}

void ContentBrowser::destroy()
{
    if (folderIcons) {
        TreeView_SetImageList(tree, nullptr, TVSIL_NORMAL);
        ImageList_Destroy(folderIcons);
        folderIcons = nullptr;
    }
    if (!icons) return;
    KillTimer(frame, previewTimer);
    ListView_SetImageList(list, nullptr, LVSIL_NORMAL);
    ImageList_Destroy(icons);
    icons = nullptr;
}

void ContentBrowser::selectTab(int id)
{
    active = id;
    for (HWND tab : tabs) InvalidateRect(tab, nullptr, FALSE);
    rebuildTree();
}

void ContentBrowser::refresh(const fs::path& select)
{
    KillTimer(frame, previewTimer);
    ListView_DeleteAllItems(list);
    ImageList_RemoveAll(icons);
    files.clear();
    pending = 0;
    if (root.empty() || active != IDC_MODELS) return;
    try {
        files = tykal::listModels(tykal::assetPath(root, current()));
        for (size_t i = 0; i < files.size(); ++i) {
            auto name = files[i].stem().wstring();
            LVITEMW item{};
            item.mask = LVIF_TEXT | LVIF_IMAGE;
            item.pszText = name.data();
            item.iImage = I_IMAGENONE;
            item.iItem = static_cast<int>(i);
            ListView_InsertItem(list, &item);
            if (files[i] == select) {
                ListView_SetItemState(list, item.iItem, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
                ListView_EnsureVisible(list, item.iItem, FALSE);
            }
        }
        // Let Windows paint the frame and process input between models.
        if (!files.empty()) SetTimer(frame, previewTimer, 10, nullptr);
    } catch (const std::exception& error) {
        showError(frame, {}, error);
    }
}

int ContentBrowser::thumbnail(const fs::path& file)
{
    const auto pixels = renderThumbnail(tykal::readModel(file), side);
    BITMAPINFO info{};
    auto& header = info.bmiHeader;
    header.biSize = sizeof(header);
    header.biWidth = side;
    header.biHeight = -side;
    header.biPlanes = 1;
    header.biBitCount = 32;
    header.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bitmap) return I_IMAGENONE;
    std::memcpy(bits, pixels.data(), pixels.size() * sizeof(pixels[0]));
    const int image = ImageList_Add(icons, bitmap, nullptr);
    DeleteObject(bitmap);
    return image < 0 ? I_IMAGENONE : image;
}

// During a drag the main frame owns capture, so its coordinates must be
// mapped into the tree. The root row is a valid destination too.
fs::path ContentBrowser::folderAt(POINT point, bool highlight)
{
    TVHITTESTINFO hit{};
    hit.pt = point;
    MapWindowPoints(frame, tree, &hit.pt, 1);
    TVITEMW item{};
    item.mask = TVIF_PARAM;
    item.hItem = TreeView_HitTest(tree, &hit);
    fs::path target;
    if (active == IDC_MODELS && item.hItem && TreeView_GetItem(tree, &item) &&
        size_t(item.lParam) < paths.size() && paths[item.lParam] != current()) {
        target = root / paths[item.lParam];
    }
    if (highlight) {
        if (item.hItem != hoveredFolder) {
            hoveredFolder = item.hItem;
            hoverStart = GetTickCount64();
        }
        TreeView_SelectDropTarget(tree, target.empty() ? nullptr : item.hItem);
    }
    return target;
}

void ContentBrowser::dragTick()
{
    POINT point{};
    RECT area{};
    GetCursorPos(&point);
    ScreenToClient(tree, &point);
    GetClientRect(tree, &area);
    if (!PtInRect(&area, point)) return;

    const int edge = int(TreeView_GetItemHeight(tree)) / 2;
    if (point.y < edge) SendMessageW(tree, WM_VSCROLL, SB_LINEUP, 0);
    else if (point.y >= area.bottom - edge) SendMessageW(tree, WM_VSCROLL, SB_LINEDOWN, 0);
    else if (hoveredFolder && hoverStart && GetTickCount64() - hoverStart >= 600) {
        hoverStart = 0;
        TreeView_Expand(tree, hoveredFolder, TVE_EXPAND);
    }
    MapWindowPoints(tree, frame, &point, 1);
    folderAt(point, true);
}

void ContentBrowser::clearDrop()
{
    KillTimer(frame, dragTimer);
    hoveredFolder = nullptr;
    TreeView_SelectDropTarget(tree, nullptr);
}

fs::path ContentBrowser::dragSource(int index) const
{
    if (active != IDC_MODELS || index < 0 || static_cast<size_t>(index) >= files.size()) return {};
    return files[index];
}

void ContentBrowser::nextPreview()
{
    if (pending >= files.size()) return;
    LVITEMW item{};
    item.mask = LVIF_IMAGE;
    item.iItem = static_cast<int>(pending);
    std::wstring label;
    try {
        item.iImage = thumbnail(files[pending]);
    } catch (const std::exception&) {
        // A broken file copied into assets manually must not block other previews.
        label = files[pending].stem().wstring() + L" (invalid)";
        item.mask |= LVIF_TEXT;
        item.pszText = label.data();
        item.iImage = I_IMAGENONE;
    }
    ListView_SetItem(list, &item);
    if (++pending == files.size()) KillTimer(frame, previewTimer);
}

fs::path ContentBrowser::contextMenu(POINT point, const WinTheme& style, int index)
{
    if (root.empty()) return {};
    // Capture the right-clicked file before entering the modal menu.
    const auto target = dragSource(index);
    const UINT command = style.browserPopup(frame, point, active == IDC_MODELS, !target.empty());
    if (command == IDM_DELETE_MODEL_FILE) return target;
    if (command == IDM_NEW_FOLDER) {
        newFolder();
        return {};
    }
    if (command != IDM_MODEL_IMPORT) return {};

    std::wstring path(32768, L'\0');
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = frame;
    dialog.lpstrTitle = L"Import Model";
    dialog.lpstrFile = path.data();
    dialog.nMaxFile = static_cast<DWORD>(path.size());
    dialog.lpstrFilter = L"GLB models (*.glb)\0*.glb\0";
    dialog.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&dialog)) {
        if (CommDlgExtendedError()) MessageBoxW(frame, L"Could not open the file picker.", L"Import Model", MB_ICONERROR);
        return {};
    }
    const fs::path source(path.c_str());
    try {
        refresh(tykal::importModel(source, tykal::assetPath(root, current())));
    } catch (const std::exception& error) {
        showError(frame, source, error);
    }
    return {};
}
}
