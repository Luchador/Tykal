#include "Toolbar.h"
#include "AssetPaths.h"
#include "Layout.h"
#include "Theme.h"
#include "Resource.h"

#include <wincodec.h>
#include <string>

namespace editor
{
namespace
{
COLORREF rgb(SDL_Color c) { return RGB(c.r, c.g, c.b); }

// Decode once at startup. The embedded artwork also works on machines without
// the WebP codec or with an empty (gitignored) source asset directory.
HBITMAP decode(IWICImagingFactory* factory, const std::filesystem::path& path)
{
    IWICBitmapDecoder* decoder = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICFormatConverter* converter = nullptr;
    HBITMAP result = nullptr;
    UINT width = 0, height = 0;
    if (SUCCEEDED(factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                                      WICDecodeMetadataCacheOnLoad, &decoder)) &&
        SUCCEEDED(decoder->GetFrame(0, &frame)) && SUCCEEDED(frame->GetSize(&width, &height)) &&
        width && height && width <= 1024 && height <= 1024 &&
        SUCCEEDED(factory->CreateFormatConverter(&converter)) &&
        SUCCEEDED(converter->Initialize(frame, GUID_WICPixelFormat32bppBGR, WICBitmapDitherTypeNone,
                                        nullptr, 0, WICBitmapPaletteTypeCustom))) {
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = LONG(width);
        info.bmiHeader.biHeight = -LONG(height);
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        void* data = nullptr;
        result = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &data, nullptr, 0);
        if (result && FAILED(converter->CopyPixels(nullptr, 4 * width, 4 * width * height,
                                                   static_cast<BYTE*>(data)))) {
            DeleteObject(result);
            result = nullptr;
        }
    }
    if (converter) converter->Release();
    if (frame) frame->Release();
    if (decoder) decoder->Release();
    return result;
}
}

Toolbar::~Toolbar()
{
    for (auto icon : icons) if (icon) DeleteObject(icon);
}

bool Toolbar::create(HWND frame)
{
    const auto instance = GetModuleHandleW(nullptr);
    const auto button = [&](int id) {
        return CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                               0, 0, 0, 0, frame, reinterpret_cast<HMENU>(INT_PTR(id)), instance, nullptr);
    };
    snap = button(IDC_GRID_SNAP);
    space = button(IDC_TRANSFORM_SPACE);
    if (!snap || !space) return false;
    constexpr const wchar_t* names[] = {L"btn_snap_to_grid_off", L"btn_snap_to_grid_on",
                                        L"btn_transform_global", L"btn_transform_local"};
    constexpr int ids[] = {IDB_SNAP_OFF, IDB_SNAP_ON, IDB_GLOBAL, IDB_LOCAL};
    const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    IWICImagingFactory* factory = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_PPV_ARGS(&factory)))) {
        try {
            const auto dir = assetsDirectory() / "textures/editor";
            for (int i = 0; i < 4; ++i) {
                for (auto ext : {L".png", L".webp", L".bmp"}) {
                    icons[i] = decode(factory, dir / (std::wstring(names[i]) + ext));
                    if (icons[i]) break;
                }
            }
        } catch (const std::exception&) {
            // Source folder unavailable. Use resources below.
        }
        factory->Release();
    }
    if (SUCCEEDED(init)) CoUninitialize();
    for (int i = 0; i < 4; ++i) {
        if (!icons[i]) icons[i] = LoadBitmapW(instance, MAKEINTRESOURCEW(ids[i]));
        if (!icons[i]) return false;
    }
    update();
    return true;
}

void Toolbar::update()
{
    constexpr const wchar_t* labels[] = {L"0.01 m", L"0.1 m", L"1 m", L"10 m", L"100 m"};
    std::wstring caption = settings.snap ? L"Snap on    " : L"Snap off    ";
    SetWindowTextW(snap, (caption + labels[settings.step]).c_str());
    SetWindowTextW(space, settings.local ? L"Local" : L"World");
    InvalidateRect(snap, nullptr, FALSE);
    InvalidateRect(space, nullptr, FALSE);
}

bool Toolbar::click(int id)
{
    if (id == IDC_GRID_SNAP) settings.snap = !settings.snap;
    else if (id == IDC_TRANSFORM_SPACE) settings.local = !settings.local;
    else return false;
    update();
    return true;
}

void Toolbar::adjust(int direction)
{
    settings.adjust(direction);
    update();
}

void Toolbar::arrange(int newDpi, int available)
{
    dpi = newDpi;
    height = std::min(available, pixels(45, dpi));
    const int y = pixels(5, dpi);
    MoveWindow(snap, pixels(8, dpi), y, pixels(166, dpi), pixels(34, dpi), TRUE);
    MoveWindow(space, pixels(182, dpi), y, pixels(98, dpi), pixels(34, dpi), TRUE);
}

void Toolbar::paintBar(HDC dc, int width, bool contrast) const
{
    RECT bar{0, 0, width, height - 1};
    SetDCBrushColor(dc, contrast ? GetSysColor(COLOR_BTNFACE) : rgb(theme::panel));
    FillRect(dc, &bar, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

bool Toolbar::draw(const DRAWITEMSTRUCT& item, HFONT font, bool contrast) const
{
    if (item.hwndItem != snap && item.hwndItem != space) return false;
    const bool grid = item.hwndItem == snap;
    const bool active = grid ? settings.snap : settings.local;
    const auto dc = item.hDC;
    const int saved = SaveDC(dc);
    const auto brush = static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
    const bool pressed = (item.itemState & ODS_SELECTED) != 0;
    const auto bg = pressed ? theme::hover : active ? theme::selection : theme::header;
    SetDCBrushColor(dc, contrast ? GetSysColor(COLOR_BTNFACE) : rgb(bg));
    FillRect(dc, &item.rcItem, brush);
    HDC source = CreateCompatibleDC(dc);
    const auto bitmap = icons[(grid ? 0 : 2) + int(active)];
    const auto old = SelectObject(source, bitmap);
    BITMAP info{};
    GetObjectW(bitmap, sizeof(info), &info);
    SetStretchBltMode(dc, HALFTONE);
    SetBrushOrgEx(dc, 0, 0, nullptr);
    const int side = pixels(32, dpi);
    const int pad = pixels(1, dpi);
    StretchBlt(dc, pad, pad, side, side, source, 0, 0, info.bmWidth, info.bmHeight, SRCCOPY);
    SelectObject(source, old);
    DeleteDC(source);
    if (font) SelectObject(dc, font);
    SetTextColor(dc, contrast ? GetSysColor(COLOR_BTNTEXT) : rgb(theme::text));
    SetBkMode(dc, TRANSPARENT);
    wchar_t label[64]{};
    GetWindowTextW(item.hwndItem, label, 64);
    RECT text = item.rcItem;
    text.left += pixels(41, dpi);
    DrawTextW(dc, label, -1, &text, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
    RestoreDC(dc, saved);
    return true;
}
}
