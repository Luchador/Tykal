#include "ContentBrowser.h"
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

bool ContentBrowser::create(HWND body, int dpi)
{
    list = body;
    frame = GetParent(list);
    constexpr const wchar_t* names[] = {L"Models", L"Textures", L"Particles"};
    for (int i = 0; i < 3; ++i) {
        tabs[i] = CreateWindowExW(0, WC_BUTTONW, names[i], WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                  0, 0, 0, 0, frame, reinterpret_cast<HMENU>(INT_PTR(IDC_MODELS + i)),
                                  GetModuleHandleW(nullptr), nullptr);
        if (!tabs[i]) return false;
    }
    ListView_SetExtendedListViewStyle(list, LVS_EX_DOUBLEBUFFER);
    resizeIcons(dpi);
    return icons != nullptr;
}

void ContentBrowser::place(HWND heading, int top, int width, int height, int header, int dpi)
{
    header = std::min(header, height);
    const int row = std::min(pixels(29, dpi), height - header);
    MoveWindow(heading, 0, top, width, header, TRUE);
    for (int i = 0; i < 3; ++i) {
        const int x = width * i / 3;
        MoveWindow(tabs[i], x, top + header, width * (i + 1) / 3 - x, row, TRUE);
    }
    MoveWindow(list, 0, top + header + row, width, height - header - row, TRUE);
}

void ContentBrowser::resizeIcons(int dpi)
{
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
    if (!icons) return;
    KillTimer(frame, previewTimer);
    ListView_SetImageList(list, nullptr, LVSIL_NORMAL);
    ImageList_Destroy(icons);
    icons = nullptr;
}

void ContentBrowser::selectTab(int id)
{
    if (active == UINT(id)) return;
    active = id;
    for (HWND tab : tabs) InvalidateRect(tab, nullptr, FALSE);
    refresh();
}

void ContentBrowser::refresh(const fs::path& select)
{
    KillTimer(frame, previewTimer);
    ListView_DeleteAllItems(list);
    ImageList_RemoveAll(icons);
    files.clear();
    pending = 0;
    if (active != IDC_MODELS) return;
    try {
        files = tykal::listModels(assetsDirectory() / "models");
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

void ContentBrowser::contextMenu(POINT point, const WinTheme& style)
{
    if (active != IDC_MODELS) return;
    LVHITTESTINFO hit{};
    hit.pt = point;
    if (ListView_HitTest(list, &hit) >= 0) return;
    ClientToScreen(list, &point);
    if (!style.modelPopup(frame, point)) return;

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
        return;
    }
    const fs::path source(path.c_str());
    try {
        refresh(tykal::importModel(source, assetsDirectory() / "models"));
    } catch (const std::exception& error) {
        showError(frame, source, error);
    }
}
}
