#include "Toolbar.h"
#include "AssetPaths.h"
#include "Layout.h"
#include "Theme.h"
#include "Resource.h"

#include <wincodec.h>
#include <commctrl.h>
#include <cwchar>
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
    for (int i = 0; i < 4; ++i) {
        modes[i] = button(IDC_EDIT_MODE + i);
        if (!modes[i]) return false;
    }
    setMode(-1);
    snap = button(IDC_GRID_SNAP);
    space = button(IDC_TRANSFORM_SPACE);
    slider = CreateWindowExW(0, TRACKBAR_CLASSW, L"Camera speed",
                             WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBS_HORZ | TBS_NOTICKS,
                             0, 0, 0, 0, frame, reinterpret_cast<HMENU>(INT_PTR(IDC_CAMERA_SPEED)), instance, nullptr);
    if (!snap || !space || !slider) return false;
    SendMessageW(slider, TBM_SETRANGE, FALSE, MAKELPARAM(0, CameraSpeed::maximum));
    SendMessageW(slider, TBM_SETPOS, TRUE, speed.position());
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

void Toolbar::setMode(int component)
{
    selectedMode = component;
    const wchar_t* labels[] = {component < 0 ? L"Object Mode" : L"Edit Mode", L"Vertex", L"Edge", L"Face"};
    for (int i = 0; i < 4; ++i) {
        SetWindowTextW(modes[i], labels[i]);
        ShowWindow(modes[i], i && component < 0 ? SW_HIDE : SW_SHOWNA);
        InvalidateRect(modes[i], nullptr, FALSE);
    }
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

void Toolbar::repaintSlider() const
{
    // The trackbar starts at zero size. Recompute the thumb after layout
    // and repaint the full custom track even when Windows copies old pixels.
    SendMessageW(slider, TBM_SETPOS, FALSE, speed.position());
    RedrawWindow(slider, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
}

void Toolbar::scroll()
{
    speed.set(int(SendMessageW(slider, TBM_GETPOS, 0, 0)));
    InvalidateRect(GetParent(slider), &captionRect, FALSE);
}

void Toolbar::wheel(int delta)
{
    speed.wheel(delta);
    SendMessageW(slider, TBM_SETPOS, TRUE, speed.position());
    InvalidateRect(GetParent(slider), &captionRect, FALSE);
}

void Toolbar::paintSlider(HDC dc) const
{
    RECT area{}, thumb{};
    GetClientRect(slider, &area);
    SendMessageW(slider, TBM_GETTHUMBRECT, 0, reinterpret_cast<LPARAM>(&thumb));
    const int saved = SaveDC(dc);
    const auto brush = static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
    const auto fill = [&](RECT rect, SDL_Color color) {
        SetDCBrushColor(dc, rgb(color));
        FillRect(dc, &rect, brush);
    };
    fill(area, theme::panel);
    const LONG middle = area.bottom / 2;
    const LONG x = (thumb.left + thumb.right) / 2;
    const int half = pixels(2, dpi);
    const int grip = pixels(5, dpi);
    const int tall = pixels(9, dpi);
    fill({grip, middle - half, area.right - grip, middle + half}, theme::grip);
    fill({grip, middle - half, x, middle + half}, theme::accent);
    fill({x - grip, middle - tall, x + grip, middle + tall},
         GetFocus() == slider ? theme::accent : theme::text);
    RestoreDC(dc, saved);
}

void Toolbar::arrange(int newDpi, int available, int width)
{
    dpi = newDpi;
    height = std::min(available, pixels(45, dpi));
    const int y = pixels(5, dpi);
    const int right = width - pixels(12, dpi);
    const int extra = selectedMode < 0 ? 114 : 306;
    MoveWindow(modes[0], pixels(8, dpi), y, pixels(106, dpi), pixels(34, dpi), TRUE);
    for (int i = 1; i <= 3; ++i)
        MoveWindow(modes[i], pixels(122 + (i - 1) * 64, dpi), y, pixels(62, dpi), pixels(34, dpi), TRUE);
    const int room = std::max(0, right - pixels(288 + extra, dpi));
    const bool caption = room >= pixels(240, dpi);
    const int track = std::min(room - (caption ? pixels(157, dpi) : 0), pixels(206, dpi));
    captionRect = caption ? RECT{right - track - pixels(157, dpi), 0,
                                 right - track - pixels(8, dpi), height - 1} : RECT{};
    MoveWindow(slider, right - track, y, track, pixels(34, dpi), FALSE);
    repaintSlider();
    MoveWindow(snap, pixels(8 + extra, dpi), y, pixels(166, dpi), pixels(34, dpi), TRUE);
    MoveWindow(space, pixels(182 + extra, dpi), y, pixels(98, dpi), pixels(34, dpi), TRUE);
}

void Toolbar::paintBar(HDC dc, int width, HFONT font, bool contrast) const
{
    const int saved = SaveDC(dc);
    RECT bar{0, 0, width, height - 1};
    SetDCBrushColor(dc, contrast ? GetSysColor(COLOR_BTNFACE) : rgb(theme::panel));
    FillRect(dc, &bar, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    if (font) SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, contrast ? GetSysColor(COLOR_BTNTEXT) : rgb(theme::text));
    wchar_t label[48]{};
    std::swprintf(label, 48, L"Camera  %.3g m/s", speed.metresPerSecond());
    RECT rect = captionRect;
    DrawTextW(dc, label, -1, &rect, DT_SINGLELINE | DT_VCENTER | DT_RIGHT);
    RestoreDC(dc, saved);
}

bool Toolbar::draw(const DRAWITEMSTRUCT& item, HFONT font, bool contrast) const
{
    for (int i = 0; i < 4; ++i) {
        if (item.hwndItem != modes[i]) continue;
        const bool enabled = i == 0 ? selectedMode >= 0 : i == selectedMode + 1;
        const auto dc = item.hDC;
        const int saved = SaveDC(dc);
        const auto bg = item.itemState & ODS_SELECTED ? theme::hover : enabled ? theme::selection : theme::header;
        SetDCBrushColor(dc, contrast ? GetSysColor(enabled ? COLOR_HIGHLIGHT : COLOR_BTNFACE) : rgb(bg));
        FillRect(dc, &item.rcItem, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        if (font) SelectObject(dc, font);
        SetTextColor(dc, contrast ? GetSysColor(enabled ? COLOR_HIGHLIGHTTEXT : COLOR_BTNTEXT) : rgb(theme::text));
        SetBkMode(dc, TRANSPARENT);
        wchar_t label[32]{};
        GetWindowTextW(item.hwndItem, label, 32);
        RECT rect = item.rcItem;
        DrawTextW(dc, label, -1, &rect, DT_SINGLELINE | DT_VCENTER | DT_CENTER);
        RestoreDC(dc, saved);
        return true;
    }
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
