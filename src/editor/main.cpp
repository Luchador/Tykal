#include "CreationPanel.h"
#include "ContentBrowser.h"
#include "Framing.h"
#include "SceneRenderer.h"
#include "TransformPanel.h"
#include "Toolbar.h"
#include "Gizmo.h"
#include "Layout.h"
#include "LevelDocument.h"
#include "Navigation.h"
#include "Resource.h"
#include "WinTheme.h"
#include "common/Viewport.h"

#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>

#include <algorithm>
#include <SDL3/SDL_main.h>

namespace
{
using namespace editor;

constexpr wchar_t editorClass[] = L"TykalEditor";
constexpr wchar_t viewportClass[] = L"TykalViewport";
constexpr wchar_t title[] = L"Tykal Editor";

struct Panel
{
    HWND heading = nullptr;
    HWND body = nullptr;

    bool create(HWND parent, const wchar_t* label, const wchar_t* control, DWORD style, int id)
    {
        HINSTANCE instance = GetModuleHandleW(nullptr);
        constexpr DWORD child = WS_CHILD | WS_VISIBLE;
        heading = CreateWindowExW(0, WC_STATICW, label, child | SS_OWNERDRAW,
                                  0, 0, 0, 0, parent, nullptr, instance, nullptr);
        body = CreateWindowExW(0, control, label, child | WS_TABSTOP | style,
                               0, 0, 0, 0, parent, reinterpret_cast<HMENU>(INT_PTR(id)), instance, nullptr);
        if (!heading || !body) {
            return false;
        }
        return true;
    }

    void place(int x, int y, int width, int height, int headerHeight) const
    {
        const int header = std::min(height, headerHeight);
        MoveWindow(heading, x, y, width, header, TRUE);
        MoveWindow(body, x, y + header, width, height - header, TRUE);
    }
};

struct Editor
{
    HWND frame = nullptr;
    HWND viewport = nullptr;
    SDL_Window* view = nullptr;
    SDL_Renderer* renderer = nullptr;
    Navigation navigation;
    SceneRenderer sceneRenderer;
    std::vector<HTREEITEM> rows;
    ObjectSelection objects;
    EditMode edit;
    bool syncingTree = false;
    std::filesystem::path dragging;
    LevelDocument document;
    GizmoMode mode = GizmoMode::Translate;
    std::optional<GizmoDrag> axisDrag;
    // A Shift-click may land on a handle covering the intended object.
    // Wait for drag distance before treating it as a transform.
    std::optional<int> shiftPick;
    int hotAxis = -1;
    WinTheme style;
    Divider hovered = Divider::None;
    Panel browser;
    ContentBrowser content;
    Panel outliner;
    Panel properties;
    Toolbar toolbar{navigation.speed};
    CreationPanel creation{document, navigation, style};
    TransformPanel transform{document, navigation, style, toolbar.settings};
    HFONT headingFont = nullptr;
    int dpi = 96;
    PanelSizes sizes;
    Layout layout{};
    Divider active = Divider::None;
    POINT dragOrigin{};
    Layout dragLayout{};

    void updateDpi(int newDpi)
    {
        dpi = newDpi;
        NONCLIENTMETRICSW metrics{};
        metrics.cbSize = sizeof(metrics);
        if (SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0, dpi)) {
            metrics.lfMessageFont.lfWeight = FW_SEMIBOLD;
            HFONT font = CreateFontIndirectW(&metrics.lfMessageFont);
            if (font) {
                if (headingFont) {
                    DeleteObject(headingFont);
                }
                headingFont = font;
            }
        }
    }

    void arrange()
    {
        RECT area{};
        GetClientRect(frame, &area);
        if (!viewport || !area.right || !area.bottom) {
            return;
        }

        toolbar.arrange(dpi, area.bottom, area.right);
        const int top = toolbar.height;
        layout = computeLayout(area.right, area.bottom - top, dpi, sizes);
        const int header = pixels(33, dpi);
        const int right = layout.rightX();
        const int bottom = layout.propertiesY();
        content.place(browser.heading, top, layout.leftWidth, layout.height, header, dpi);
        outliner.place(right, top, layout.rightWidth, layout.outlinerHeight, header);
        properties.place(right, top + bottom, layout.rightWidth, layout.height - bottom, header);
        transform.arrange(dpi, headingFont);
        MoveWindow(viewport, layout.viewportX(), top, layout.viewportWidth(), layout.height, TRUE);
        creation.arrange(dpi, headingFont);
        InvalidateRect(frame, nullptr, FALSE);
    }

    bool createChildren()
    {
        updateDpi(GetDpiForWindow(frame));
        if (!browser.create(frame, L"Content Browser", WC_LISTVIEWW, LVS_ICON | LVS_AUTOARRANGE | LVS_SHAREIMAGELISTS, 1) ||
            !outliner.create(frame, L"Scene Outliner", WC_TREEVIEWW, TVS_SHOWSELALWAYS | TVS_FULLROWSELECT, 2) ||
            !properties.create(frame, L"Properties", WC_STATICW, SS_NOTIFY | WS_CLIPCHILDREN | WS_VSCROLL, 3) ||
            !transform.create(properties.body)) {
            return SDL_SetError("Could not create the editor panels (Windows error %lu).", GetLastError());
        }

        if (!content.create(browser.body, dpi)) return SDL_SetError("Cannot create the Content Browser.");
        style.initialize(frame);
        style.apply(frame, browser.body, outliner.body, properties.body, content.folderTree());

        if (!toolbar.create(frame)) return SDL_SetError("Cannot create the transform toolbar.");

        viewport = CreateWindowExW(0, viewportClass, L"Viewport", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
                                   0, 0, 1, 1, frame, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!viewport) {
            return SDL_SetError("Could not create the viewport (Windows error %lu).", GetLastError());
        }
        if (!creation.create(frame, viewport)) return SDL_SetError("Cannot create the geometry controls.");
        arrange();

        // Win32 owns the child HWND. SDL only wraps it for rendering and input.
        SDL_PropertiesID props = SDL_CreateProperties();
        if (!props) {
            return false;
        }
        if (SDL_SetPointerProperty(props, SDL_PROP_WINDOW_CREATE_WIN32_HWND_POINTER, viewport)) {
            view = SDL_CreateWindowWithProperties(props);
        }
        SDL_DestroyProperties(props);
        if (!view) {
            return false;
        }
        renderer = SDL_CreateRenderer(view, nullptr);
        if (!renderer) {
            return false;
        }
        if (!navigation.attach(viewport)) {
            return SDL_SetError("Could not attach the viewport controls.");
        }
        return true;
    }

    bool draw()
    {
        navigation.dirty = false;
        return sceneRenderer.draw(renderer, navigation.camera, document.scene(), float(pixels(3, dpi)),
                                  objects, axisDrag ? axisDrag->axis : hotAxis, mode, toolbar.settings, edit.active() ? &edit : nullptr);
    }

    // Numeric properties and Delete act on a single selection.
    int selectedIndex() const { return objects.single(); }

    void zoomToSelected()
    {
        if (objects.active() < 0 || axisDrag || !dragging.empty() || GetCapture()) return;
        transform.commit();
        SetFocus(viewport);
        RECT area{};
        if (!GetClientRect(viewport, &area)) return;
        const auto target = frameSelection(document.scene(), objects.indices(), navigation.camera,
                                           area.right, area.bottom);
        if (target) navigation.zoomTo(*target);
    }

    void leaveEdit()
    {
        if (!edit.active()) return;
        edit = {};
        toolbar.setMode(-1);
        arrange();
        transform.bind(selectedIndex());
        hotAxis = -1;
        navigation.dirty = true;
    }

    void changeMode(int command)
    {
        if (axisDrag || !dragging.empty()) return;
        transform.commit();
        SetFocus(viewport);
        navigation.cancel();
        creation.close();
        if (command == IDC_EDIT_MODE) {
            if (edit.active()) {
                leaveEdit();
                return;
            }
            if (!edit.enter(document.scene(), objects.indices())) {
                MessageBoxW(frame, L"Select a model or geometry with nonzero scale first.",
                            L"Edit Mode", MB_OK | MB_ICONINFORMATION);
                return;
            }
            transform.bind(-1);
        } else if (edit.active()) {
            edit.setKind(static_cast<Component>(command - IDC_VERTEX_MODE));
        } else return;
        toolbar.setMode(int(edit.kind));
        arrange();
        hotAxis = -1;
        navigation.dirty = true;
    }

    std::optional<tykal::ObjectTransform> gizmoPivot() const
    {
        return edit.active() ? edit.pivot(document.scene()) : document.scene().pivot(objects.indices());
    }

    void bindSelection()
    {
        leaveEdit();
        navigation.stopZoom();
        navigation.dirty = true;
        hotAxis = -1;
        InvalidateRect(outliner.body, nullptr, FALSE);
        const int index = selectedIndex();
        creation.selectionChanged(index);
        transform.bind(index);
    }

    void selectObject(int index, bool toggle = false)
    {
        if (index < 0 || size_t(index) >= rows.size()) index = -1;
        objects.select(index, toggle);
        syncSelection();
    }

    void syncSelection()
    {
        const int activeIndex = objects.active();
        const auto row = activeIndex >= 0 ? rows[activeIndex] : nullptr;
        // The native tree has one caret. Extra rows are highlighted in NM_CUSTOMDRAW.
        syncingTree = true;
        TreeView_SelectItem(outliner.body, row);
        syncingTree = false;
        if (row) TreeView_EnsureVisible(outliner.body, row);
        bindSelection();
    }

    Gizmo gizmo() const
    {
        if (!supportsGizmo(document.scene().light(selectedIndex()), mode)) return {};
        const auto pivot = gizmoPivot();
        RECT area{};
        if (!pivot || !GetClientRect(viewport, &area) || !area.right || !area.bottom) return {};
        return {navigation.camera.projection(area.right, area.bottom), pivot->position,
                pixels(3, dpi) / 3.0, mode, pivot->rotationDegrees, toolbar.settings};
    }

    void updateGizmoDrag(LPARAM coordinates)
    {
        POINT mouse{GET_X_LPARAM(coordinates), GET_Y_LPARAM(coordinates)};
        MapWindowPoints(frame, viewport, &mouse, 1);
        auto& drag = *axisDrag;
        const Gizmo::Vec2 point{double(mouse.x), double(mouse.y)};
        if (shiftPick && std::abs(point.x - drag.start.x) < GetSystemMetrics(SM_CXDRAG) &&
            std::abs(point.y - drag.start.y) < GetSystemMetrics(SM_CYDRAG)) return;
        if (edit.active()) {
            if (shiftPick) {
                if (!document.extrude(edit)) {
                    finishGizmoDrag(false);
                    return;
                }
                shiftPick.reset();
            }
            document.preview(edit, drag, point);
            navigation.dirty = true;
            return;
        }
        if (shiftPick) {
            const bool duplicate = drag.gizmo.mode == GizmoMode::Translate;
            if (document.beginDrag(objects.indices(), duplicate) < 0) {
                finishGizmoDrag(false);
                return;
            }
            shiftPick.reset();
            creation.close();
            if (duplicate) refreshOutliner(-1, true);
        }
        if (document.updateDrag(drag, point)) {
            transform.refreshTransform();
            navigation.dirty = true;
        }
    }

    void finishGizmoDrag(bool accept)
    {
        if (!axisDrag) return;
        const auto toggle = shiftPick;
        shiftPick.reset();
        axisDrag.reset();
        if (edit.active()) {
            if (!toggle) document.finish(edit, accept);
            else if (accept && *toggle >= 0) edit.select(*toggle, true);
            if (GetCapture() == frame) ReleaseCapture();
            hotAxis = -1;
            navigation.dirty = true;
            return;
        }
        const int selection = toggle ? -1 : document.endDrag(accept);
        if (GetCapture() == frame) ReleaseCapture();
        if (rows.size() != document.scene().instances().size() +
                           document.scene().geometry().size() + document.scene().lights().size())
            refreshOutliner(selection, true);
        if (accept && toggle && *toggle >= 0) selectObject(*toggle, true);
        hotAxis = -1;
        transform.refreshTransform();
        navigation.dirty = true;
    }

    void fillFace()
    {
        if (!edit.active() || edit.kind == Component::Face || axisDrag || GetCapture() ||
            !dragging.empty() || navigation.isLooking()) return;
        navigation.stopZoom();
        SetFocus(viewport);
        if (const auto* message = document.fillFace(edit)) {
            MessageBoxW(frame, message, L"Fill Face", MB_OK | MB_ICONINFORMATION);
            return;
        }
        toolbar.setMode(int(edit.kind));
        hotAxis = -1;
        navigation.dirty = true;
    }

    bool handleSelection(const MSG& msg)
    {
        if (msg.message == WM_MOUSEWHEEL && navigation.isLooking() &&
            (GET_KEYSTATE_WPARAM(msg.wParam) & MK_RBUTTON)) {
            navigation.usedWheel();
            toolbar.wheel(GET_WHEEL_DELTA_WPARAM(msg.wParam));
            return true;
        }
        if (axisDrag && msg.message == WM_KEYDOWN) {
            if (msg.wParam == VK_ESCAPE) finishGizmoDrag(false);
            return true;
        }
        if (!dragging.empty() || GetCapture() != nullptr) return false;
        if (msg.message == WM_KEYDOWN && !IsChild(properties.body, msg.hwnd) &&
            !creation.isEditing(msg.hwnd) && !navigation.isLooking() &&
            !(GetKeyState(VK_CONTROL) & 0x8000) && !(GetKeyState(VK_MENU) & 0x8000) &&
            !(GetKeyState(VK_SHIFT) & 0x8000) &&
            (msg.wParam == VK_TAB || (edit.active() && msg.wParam >= '1' && msg.wParam <= '3'))) {
            if (!(msg.lParam & (1L << 30)))
                changeMode(msg.wParam == VK_TAB ? IDC_EDIT_MODE : IDC_VERTEX_MODE + int(msg.wParam - '1'));
            return true;
        }
        if (msg.message == WM_KEYDOWN && msg.wParam == 'Z' &&
            !(GetKeyState(VK_CONTROL) & 0x8000) && !(GetKeyState(VK_MENU) & 0x8000) &&
            !(GetKeyState(VK_SHIFT) & 0x8000) && !IsChild(properties.body, msg.hwnd) &&
            !creation.isEditing(msg.hwnd)) {
            if (!(msg.lParam & (1L << 30))) SendMessageW(frame, WM_COMMAND, IDM_VIEW_ZOOM_SELECTED, 0);
            return true;
        }
        if (msg.hwnd == outliner.body && msg.message == WM_LBUTTONDOWN &&
            ((msg.wParam & MK_SHIFT) || objects.multiple())) {
            TVHITTESTINFO hit{};
            hit.pt = {GET_X_LPARAM(msg.lParam), GET_Y_LPARAM(msg.lParam)};
            TVITEMW item{};
            item.hItem = TreeView_HitTest(outliner.body, &hit);
            item.mask = TVIF_PARAM;
            if (item.hItem && TreeView_GetItem(outliner.body, &item)) {
                SetFocus(outliner.body);
                selectObject(int(item.lParam), (msg.wParam & MK_SHIFT) != 0);
                return true;
            }
        }
        if (msg.message == WM_KEYDOWN && (msg.wParam == VK_OEM_4 || msg.wParam == VK_OEM_6) &&
            !(GetKeyState(VK_CONTROL) & 0x8000) && !(GetKeyState(VK_MENU) & 0x8000) &&
            !(GetKeyState(VK_SHIFT) & 0x8000)) {
            if (!(msg.lParam & (1L << 30))) toolbar.adjust(msg.wParam == VK_OEM_4 ? -1 : 1);
            return true;
        }
        if (msg.message == WM_KEYDOWN && (msg.hwnd == viewport || msg.hwnd == outliner.body ||
            msg.hwnd == browser.body || msg.hwnd == content.folderTree() ||
            msg.hwnd == frame || msg.hwnd == properties.body) &&
            !(GetKeyState(VK_RBUTTON) & 0x8000) && !(GetKeyState(VK_CONTROL) & 0x8000) &&
            !(GetKeyState(VK_MENU) & 0x8000) &&
            (msg.wParam == 'W' || msg.wParam == 'E' || msg.wParam == 'R')) {
            if (!(msg.lParam & (1L << 30))) {
                mode = msg.wParam == 'W' ? GizmoMode::Translate :
                       msg.wParam == 'E' ? GizmoMode::Rotate : GizmoMode::Scale;
                hotAxis = -1;
                navigation.dirty = true;
            }
            return true;
        }
        const Gizmo::Vec2 mouse{double(GET_X_LPARAM(msg.lParam)), double(GET_Y_LPARAM(msg.lParam))};
        if (msg.hwnd == viewport && (msg.message == WM_MOUSEMOVE || msg.message == WM_MOUSELEAVE)) {
            const int hit = msg.message == WM_MOUSEMOVE ? gizmo().hit(mouse) : -1;
            if (hit != hotAxis) {
                hotAxis = hit;
                navigation.dirty = true;
                if (hit >= 0) {
                    TRACKMOUSEEVENT tracking{sizeof(tracking), TME_LEAVE, viewport, 0};
                    TrackMouseEvent(&tracking);
                }
            }
        }
        if (msg.hwnd == viewport && msg.message == WM_LBUTTONDOWN) {
            transform.commit();
            SetFocus(viewport); // Finish numeric previews before changing selection.
            const auto handles = gizmo();
            const int axis = handles.hit(mouse);
            RECT area{};
            GetClientRect(viewport, &area);
            const int picked = sceneRenderer.pick(GET_X_LPARAM(msg.lParam), GET_Y_LPARAM(msg.lParam),
                                                  area.right, area.bottom);
            const bool shift = (msg.wParam & MK_SHIFT) != 0;
            const bool canExtrude = edit.kind != Component::Vertex && mode == GizmoMode::Translate;
            if (edit.active() && (axis < 0 || (shift && !canExtrude))) {
                edit.select(picked, shift);
                hotAxis = -1;
                navigation.dirty = true;
                return true;
            }
            if (axis >= 0) {
                navigation.cancel();
                SetCapture(frame);
                if (GetCapture() == frame) {
                    const auto pivot = gizmoPivot();
                    if (!pivot || (!edit.active() && !shift && document.beginDrag(objects.indices(), false) < 0)) {
                        ReleaseCapture();
                        return true;
                    }
                    if (shift) shiftPick = picked;
                    else if (edit.active()) edit.begin(document.scene());
                    else creation.close();
                    axisDrag = GizmoDrag{handles, mouse, *pivot, axis};
                    navigation.dirty = true;
                }
                return true;
            }
            selectObject(picked, shift);
            return false;
        }
        if (msg.message == WM_KEYDOWN && edit.active() &&
            (msg.hwnd == viewport || msg.hwnd == outliner.body || msg.hwnd == frame) &&
            !navigation.isLooking() && !(GetKeyState(VK_CONTROL) & 0x8000) &&
            !(GetKeyState(VK_MENU) & 0x8000) && (msg.wParam == 'F' || msg.wParam == VK_DELETE)) {
            if (!(msg.lParam & (1L << 30))) {
                if (msg.wParam == 'F') fillFace();
                else if (document.deleteSelected(edit)) {
                    navigation.stopZoom();
                    hotAxis = -1;
                    navigation.dirty = true;
                }
            }
            return true;
        }
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_DELETE && !edit.active() &&
            (msg.hwnd == viewport || msg.hwnd == outliner.body)) {
            if (!(msg.lParam & (1L << 30)) && document.erase(frame, selectedIndex(), navigation.camera)) {
                refreshOutliner();
            }
            return true;
        }
        return false;
    }

    std::vector<std::wstring> modelLabels() const
    {
        const auto& scene = document.scene();
        std::map<std::filesystem::path, int> counts;
        std::vector<std::wstring> labels;
        for (const auto& model : scene.instances()) {
            auto label = (model.filename.parent_path() / model.filename.stem()).generic_wstring();
            const int count = ++counts[model.filename];
            if (count > 1) label += L" (" + std::to_wstring(count) + L")";
            if (!scene.mesh(model.filename)) label += L" [unavailable]";
            labels.push_back(std::move(label));
        }
        return labels;
    }

    void assetChanged()
    {
        content.refresh();
        // Only names and availability changed. Keep the selection and edit history.
        size_t i = 0;
        for (auto& label : modelLabels()) {
            TVITEMW row{};
            row.mask = TVIF_TEXT;
            row.hItem = rows[i++];
            row.pszText = label.data();
            TreeView_SetItem(outliner.body, &row);
        }
        navigation.dirty = true;
    }

    void refreshOutliner(int selection = -1, bool restoreGroup = false)
    {
        leaveEdit();
        hotAxis = -1;
        const auto& scene = document.scene();
        creation.close();
        objects.select(-1);
        TreeView_DeleteAllItems(outliner.body);
        rows.clear();
        const auto appendRow = [&](std::wstring& label) {
            TVINSERTSTRUCTW row{};
            row.hParent = TVI_ROOT;
            row.hInsertAfter = TVI_LAST;
            row.item.mask = TVIF_TEXT | TVIF_PARAM;
            row.item.lParam = static_cast<LPARAM>(rows.size());
            row.item.pszText = label.data();
            rows.push_back(TreeView_InsertItem(outliner.body, &row));
        };
        for (auto& label : modelLabels()) appendRow(label);
        int numbers[int(tykal::Shape::Count)]{};
        for (const auto& object : scene.geometry()) {
            const int type = int(object.primitive.shape);
            auto label = std::wstring(shapeNames[type]) + L" " + std::to_wstring(++numbers[type]);
            appendRow(label);
        }
        int suns = 0;
        for (const auto& light : scene.lights()) {
            std::wstring label = light.type == tykal::LightType::Ambient ?
                L"Ambient Light" : L"Directional Light " + std::to_wstring(++suns);
            appendRow(label);
        }
        if (restoreGroup && !scene.restoredSelection().empty()) {
            objects.select(-1);
            for (int index : scene.restoredSelection()) objects.select(index, true);
            syncSelection();
        } else {
            selectObject(selection);
        }
    }

    void createAt(POINT point)
    {
        POINT local = point;
        RECT area{};
        ScreenToClient(viewport, &local);
        if (!GetClientRect(viewport, &area) || !PtInRect(&area, local)) return;
        const auto& lights = document.scene().lights();
        const int choice = style.creationPopup(frame, point,
            tykal::canAddLight(lights, tykal::LightType::Directional),
            tykal::canAddLight(lights, tykal::LightType::Ambient));
        if (choice < 0) return;
        const auto projection = navigation.camera.projection(area.right, area.bottom);
        const auto base = toolbar.settings.placement(projection.dropPosition(local.x, local.y));
        if (choice >= int(tykal::Shape::Count)) {
            const bool directional = choice == int(tykal::Shape::Count);
            tykal::Light light;
            light.transform.position = base;
            if (directional) {
                light.transform.rotationDegrees = {30, 0, 20};
            } else {
                light.type = tykal::LightType::Ambient;
                light.intensity = 0.35;
            }
            const int created = document.createLight(light);
            if (created >= 0) {
                mode = directional ? GizmoMode::Rotate : GizmoMode::Translate;
                refreshOutliner(created);
                SetFocus(viewport);
            }
            return;
        }
        const auto type = static_cast<tykal::Shape>(choice);
        const tykal::Primitive p{type, base, type >= tykal::Shape::Sphere ? 0.5 : 1.0};
        const int index = document.createGeometry(p);
        if (index < 0) return;
        refreshOutliner(index);
        creation.open(index, p);
        SetFocus(viewport);
    }

    void cancelDrop()
    {
        if (dragging.empty()) return;
        dragging.clear();
        if (GetCapture() == frame) ReleaseCapture();
        SetCursor(LoadCursorW(nullptr, IDC_ARROW));
    }

    bool viewportPoint(POINT& pt, RECT& bounds) const
    {
        MapWindowPoints(frame, viewport, &pt, 1);
        return GetClientRect(viewport, &bounds) && PtInRect(&bounds, pt);
    }

    void drop(POINT pt)
    {
        const auto file = dragging;
        cancelDrop();
        const auto folder = content.folderAt(pt, false);
        if (!folder.empty()) {
            if (document.moveModel(frame, file, folder)) assetChanged();
            return;
        }
        RECT bounds;
        if (!viewportPoint(pt, bounds)) return;
        const auto dropProjection = navigation.camera.projection(bounds.right, bounds.bottom);
        const auto position = toolbar.settings.placement(dropProjection.dropPosition(pt.x, pt.y));
        if (document.place(frame, file, position, navigation.camera)) {
            refreshOutliner(int(document.scene().instances().size()) - 1);
            navigation.dirty = true;
            SetFocus(viewport);
        }
    }

    void dragTo(int x, int y)
    {
        const PanelSizes next = dragLayout.drag(active, x - dragOrigin.x, y - dragOrigin.y);
        if (active == Divider::Horizontal) {
            sizes.outlinerFraction = next.outlinerFraction;
        } else {
            sizes.left = next.left;
            sizes.right = next.right;
        }
        arrange();
    }

    void hover(Divider divider)
    {
        if (hovered == divider) {
            return;
        }
        hovered = divider;
        if (hovered != Divider::None) {
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, frame, 0};
            TrackMouseEvent(&track);
        }
        InvalidateRect(frame, nullptr, FALSE);
    }

    void paintDividers() const
    {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(frame, &ps);
        // WS_CLIPCHILDREN keeps the panel and button surfaces intact.
        style.paintDivider(dc, ps.rcPaint, false);
        toolbar.paintBar(dc, layout.width, headingFont, style.usesHighContrast());
        const int length = pixels(13, dpi);
        const int half = layout.gap / 2;
        const int middle = toolbar.height + layout.height / 2;
        const int x = layout.rightX() + layout.rightWidth / 2;
        const int y = toolbar.height + layout.outlinerHeight + half;
        const int left = layout.leftWidth + half;
        const int right = layout.rightX() - layout.gap + half;
        const int thickness = pixels(2, dpi);
        const RECT grips[] = {
            {left - thickness / 2, middle - length, left + thickness / 2, middle + length},
            {right - thickness / 2, middle - length, right + thickness / 2, middle + length},
            {x - length, y - thickness / 2, x + length, y + thickness / 2}
        };
        const Divider dividers[] = {Divider::Left, Divider::Right, Divider::Horizontal};
        const Divider highlight = active == Divider::None ? hovered : active;
        for (int i = 0; i < 3; ++i) {
            style.paintDivider(dc, grips[i], true, highlight == dividers[i]);
        }
        EndPaint(frame, &ps);
    }

    LRESULT handle(UINT message, WPARAM wParam, LPARAM lParam)
    {
        switch (message) {
        case WM_CONTEXTMENU:
            if (content.tabMenu(reinterpret_cast<HWND>(wParam),
                                {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)}, style)) return 0;
            if (edit.active() && reinterpret_cast<HWND>(wParam) == viewport) return 0;
            if (reinterpret_cast<HWND>(wParam) == viewport && !axisDrag && dragging.empty()) {
                createAt({GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)});
                return 0;
            }
            break;
        case WM_GETMINMAXINFO: {
            auto* info = reinterpret_cast<MINMAXINFO*>(lParam);
            info->ptMinTrackSize = {pixels(660, dpi), pixels(400, dpi)};
            return 0;
        }
        case WM_ACTIVATE:
            if (LOWORD(wParam) == WA_INACTIVE) {
                finishGizmoDrag(false);
                cancelDrop();
                navigation.cancel();
            }
            break;
        case WM_ENTERMENULOOP:
        case WM_ENTERSIZEMOVE:
            finishGizmoDrag(false);
            cancelDrop();
            navigation.cancel();
            break;
        case WM_DPICHANGED: {
            navigation.cancel();
            if (GetCapture() == frame) {
                ReleaseCapture();
            }
            updateDpi(HIWORD(wParam));
            if (viewport) content.resizeIcons(dpi);
            if (viewport) {
                style.apply(frame, browser.body, outliner.body, properties.body, content.folderTree());
            }
            const RECT& rect = *reinterpret_cast<const RECT*>(lParam);
            SetWindowPos(frame, nullptr, rect.left, rect.top, rect.right - rect.left,
                         rect.bottom - rect.top, SWP_NOZORDER | SWP_NOACTIVATE);
            arrange();
            return 0;
        }
        case WM_SIZE:
            if (wParam != SIZE_MINIMIZED) {
                arrange();
            }
            return 0;
        case WM_SETTINGCHANGE:
        case WM_SYSCOLORCHANGE:
        case WM_THEMECHANGED:
            if (viewport) {
                style.apply(frame, browser.body, outliner.body, properties.body, content.folderTree());
            }
            break;
        case WM_NCPAINT:
        case WM_NCACTIVATE:
        case WM_EXITMENULOOP: {
            const LRESULT result = DefWindowProcW(frame, message, wParam, lParam);
            // WM_NCACTIVATE with -1 explicitly suppresses non-client painting.
            if (message != WM_NCACTIVATE || lParam != -1) {
                style.paintMenuEdge(frame);
            }
            return result;
        }
        case WM_MENUCHAR:
            if (!(HIWORD(wParam) & MF_SYSMENU)) {
                return style.menuKey(reinterpret_cast<HMENU>(lParam), LOWORD(wParam));
            }
            break;
        case WM_MEASUREITEM: {
            auto& item = *reinterpret_cast<MEASUREITEMSTRUCT*>(lParam);
            if (item.CtlType == ODT_MENU && style.measureMenu(frame, item, dpi)) {
                return TRUE;
            }
            break;
        }
        case WM_DRAWITEM: {
            const auto& item = *reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
            if (item.CtlType == ODT_MENU && style.paintMenu(item, dpi)) {
                return TRUE;
            }
            if (item.CtlType == ODT_BUTTON) {
                if (toolbar.draw(item, headingFont, style.usesHighContrast())) return TRUE;
                style.paintTab(item, content.selected(item.CtlID), dpi);
                return TRUE;
            }
            if (item.CtlType == ODT_STATIC) {
                const PanelIcon icon = item.hwndItem == browser.heading ? PanelIcon::Folder :
                                       item.hwndItem == outliner.heading ? PanelIcon::Hierarchy : PanelIcon::Sliders;
                style.paintHeading(item, icon, headingFont, dpi);
                return TRUE;
            }
            break;
        }
        case WM_PAINT:
            paintDividers();
            return 0;
        case WM_SETCURSOR:
            if (LOWORD(lParam) == HTCLIENT) {
                POINT p;
                GetCursorPos(&p);
                ScreenToClient(frame, &p);
                Divider d = active == Divider::None ? layout.hitTest(p.x, p.y - toolbar.height) : active;
                if (d != Divider::None) {
                    SetCursor(LoadCursorW(nullptr, d == Divider::Horizontal ? IDC_SIZENS : IDC_SIZEWE));
                    return TRUE;
                }
            }
            break;
        case WM_LBUTTONDOWN:
            dragOrigin = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            active = layout.hitTest(dragOrigin.x, dragOrigin.y - toolbar.height);
            if (active != Divider::None) {
                dragLayout = layout;
                SetCapture(frame);
            }
            return 0;
        case WM_MOUSELEAVE:
            hover(Divider::None);
            return 0;
        case WM_MOUSEMOVE:
            if (axisDrag) {
                updateGizmoDrag(lParam);
                return 0;
            }
            if (!dragging.empty()) {
                POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                RECT bounds;
                const auto folder = content.folderAt(pt, true);
                SetCursor(LoadCursorW(nullptr, !folder.empty() ? IDC_SIZEALL :
                                       viewportPoint(pt, bounds) ? IDC_CROSS : IDC_NO));
                return 0;
            }
            if (active == Divider::None) {
                hover(layout.hitTest(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) - toolbar.height));
            } else if ((wParam & MK_LBUTTON) && GetCapture() == frame) {
                dragTo(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            }
            return 0;
        case WM_LBUTTONUP:
            if (axisDrag) {
                updateGizmoDrag(lParam);
                finishGizmoDrag(true);
                return 0;
            }
            if (!dragging.empty()) {
                drop({GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)});
                return 0;
            }
            if (active != Divider::None && GetCapture() == frame) {
                dragTo(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
                ReleaseCapture();
            }
            return 0;
        case WM_CANCELMODE:
            if (GetCapture() == frame) {
                ReleaseCapture();
            }
            active = Divider::None;
            break;
        case WM_CAPTURECHANGED:
            finishGizmoDrag(false);
            content.clearDrop();
            dragging.clear();
            active = Divider::None;
            InvalidateRect(frame, nullptr, FALSE);
            return 0;
        case WM_CLOSE:
            finishGizmoDrag(false);
            transform.commit();
            cancelDrop();
            navigation.cancel();
            if (!document.confirmChanges(frame, navigation.camera)) return 0;
            break;
        case WM_TIMER:
            if (wParam == ContentBrowser::dragTimer && !dragging.empty()) {
                content.dragTick();
                return 0;
            }
            if (wParam == ContentBrowser::previewTimer) {
                content.nextPreview();
                return 0;
            }
            break;
        case WM_HSCROLL:
            if (toolbar.isSlider(reinterpret_cast<HWND>(lParam))) {
                toolbar.scroll();
                if (LOWORD(wParam) == TB_ENDTRACK && viewport) SetFocus(viewport);
                return 0;
            }
            break;
        case WM_NOTIFY: {
            const auto* header = reinterpret_cast<NMHDR*>(lParam);
            if (toolbar.isSlider(header->hwndFrom) && header->code == NM_CUSTOMDRAW &&
                !style.usesHighContrast()) {
                const auto* customDraw = reinterpret_cast<NMCUSTOMDRAW*>(lParam);
                if (customDraw->dwDrawStage == CDDS_PREPAINT) {
                    toolbar.paintSlider(customDraw->hdc);
                    return CDRF_SKIPDEFAULT;
                }
                return CDRF_DODEFAULT;
            }
            if (header->hwndFrom == outliner.body && header->code == NM_CUSTOMDRAW && objects.multiple()) {
                auto* tree = reinterpret_cast<NMTVCUSTOMDRAW*>(lParam);
                if (tree->nmcd.dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
                if (tree->nmcd.dwDrawStage == CDDS_ITEMPREPAINT && objects.contains(int(tree->nmcd.lItemlParam))) {
                    tree->clrTextBk = GetSysColor(COLOR_HIGHLIGHT);
                    tree->clrText = GetSysColor(COLOR_HIGHLIGHTTEXT);
                }
                return CDRF_DODEFAULT;
            }
            if (header->hwndFrom == outliner.body &&
                (header->code == TVN_SELCHANGEDW || header->code == TVN_SELCHANGEDA)) {
                if (syncingTree) return 0;
                transform.commit();
                TVITEMW item{};
                item.hItem = TreeView_GetSelection(outliner.body);
                item.mask = TVIF_PARAM;
                objects.select(item.hItem && TreeView_GetItem(outliner.body, &item) ? int(item.lParam) : -1);
                bindSelection();
                return 0;
            }
            if (header->hwndFrom == content.folderTree()) return content.treeNotify(header, style);
            if (header->hwndFrom == browser.body && header->code == LVN_BEGINDRAG) {
                if (edit.active()) return 0;
                const auto file = content.dragSource(reinterpret_cast<NMLISTVIEW*>(lParam)->iItem);
                if (!file.empty()) {
                    navigation.cancel();
                    SetCapture(frame);
                    if (GetCapture() == frame) {
                        dragging = file;
                        SetTimer(frame, ContentBrowser::dragTimer, 100, nullptr);
                    }
                }
                return 0;
            }
            if (header->hwndFrom == browser.body && header->code == NM_RCLICK) {
                const auto& click = *reinterpret_cast<NMITEMACTIVATE*>(lParam);
                auto point = click.ptAction;
                ClientToScreen(browser.body, &point);
                const auto file = content.contextMenu(point, style, click.iItem);
                if (!file.empty() && document.deleteModel(frame, file)) {
                    leaveEdit();
                    assetChanged();
                }
                return TRUE;
            }
            break;
        }
        case WM_INITMENUPOPUP: {
            const auto popup = reinterpret_cast<HMENU>(wParam);
            if (popup == GetSubMenu(GetMenu(frame), 3) || popup == GetSubMenu(GetMenu(frame), 4)) {
                const bool vertex = popup == GetSubMenu(GetMenu(frame), 3);
                const auto tool = vertex ? Component::Vertex : Component::Edge;
                const bool allowed = edit.active() && edit.kind == tool && edit.canFill() && !axisDrag;
                EnableMenuItem(popup, vertex ? IDM_VERTEX_FILL : IDM_EDGE_FILL, allowed ? MF_ENABLED : MF_GRAYED);
            }
            if (popup == GetSubMenu(GetMenu(frame), 2)) {
                EnableMenuItem(popup, IDM_VIEW_ZOOM_SELECTED, objects.active() >= 0 ? MF_ENABLED : MF_GRAYED);
            }
            if (popup == GetSubMenu(GetMenu(frame), 1)) {
                transform.commit();
                EnableMenuItem(popup, IDM_EDIT_UNDO, document.scene().canUndo() ? MF_ENABLED : MF_GRAYED);
                EnableMenuItem(popup, IDM_EDIT_REDO, document.scene().canRedo() ? MF_ENABLED : MF_GRAYED);
            }
            break;
        }
        case WM_COMMAND:
            if (LOWORD(wParam) == IDM_VERTEX_FILL || LOWORD(wParam) == IDM_EDGE_FILL) {
                fillFace();
                return 0;
            }
            if (LOWORD(wParam) >= IDC_EDIT_MODE && LOWORD(wParam) <= IDC_FACE_MODE && HIWORD(wParam) == BN_CLICKED) {
                changeMode(LOWORD(wParam));
                return 0;
            }
            if (LOWORD(wParam) == IDM_VIEW_ZOOM_SELECTED) {
                zoomToSelected();
                return 0;
            }
            if (HIWORD(wParam) == BN_CLICKED && toolbar.click(LOWORD(wParam))) {
                hotAxis = -1;
                navigation.dirty = true;
                SetFocus(viewport);
                return 0;
            }
            if (LOWORD(wParam) == IDM_EDIT_UNDO || LOWORD(wParam) == IDM_EDIT_REDO) {
                finishGizmoDrag(false);
                navigation.cancel();
                cancelDrop();
                transform.commit();
                const bool undo = LOWORD(wParam) == IDM_EDIT_UNDO;
                if (undo ? document.scene().canUndo() : document.scene().canRedo()) {
                    SetFocus(viewport);
                    const auto* topology = document.scene().topologyHistory(undo);
                    const bool keepEditing = edit.active() && document.scene().vertexHistory(undo);
                    const int restored = undo ? document.undo() : document.redo();
                    if (topology && edit.active() && objects.indices() == topology->objects) {
                        edit.restore(document.scene(), *topology, !undo);
                        toolbar.setMode(int(edit.kind));
                        hotAxis = -1;
                        navigation.dirty = true;
                    } else if (keepEditing && edit.triangleFaces.count(restored)) {
                        hotAxis = -1;
                        navigation.dirty = true;
                    } else refreshOutliner(restored, true);
                }
                return 0;
            }
            if (LOWORD(wParam) >= IDC_MODELS && LOWORD(wParam) <= IDC_PARTICLES && HIWORD(wParam) == BN_CLICKED) {
                content.selectTab(LOWORD(wParam));
                return 0;
            }
            if (LOWORD(wParam) == IDM_FILE_NEW || LOWORD(wParam) == IDM_FILE_OPEN ||
                LOWORD(wParam) == IDM_FILE_SAVE) {
                finishGizmoDrag(true);
                navigation.cancel();
                cancelDrop();
                transform.commit();
                SetFocus(viewport);
                if (document.command(frame, LOWORD(wParam), navigation.camera)) refreshOutliner();
                navigation.dirty = true;
                return 0;
            }
            if (LOWORD(wParam) == IDM_FILE_CLOSE) {
                SendMessageW(frame, WM_CLOSE, 0, 0);
                return 0;
            }
            break;
        case WM_DESTROY:
            sceneRenderer.reset();
            content.destroy();
            navigation.detach();
            viewport = nullptr;
            if (renderer) {
                SDL_DestroyRenderer(renderer);
                renderer = nullptr;
            }
            // Release SDL's subclass before Windows destroys the viewport child.
            if (view) {
                SDL_DestroyWindow(view);
                view = nullptr;
            }
            if (headingFont) {
                DeleteObject(headingFont);
                headingFont = nullptr;
            }
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(frame, message, wParam, lParam);
    }
};

LRESULT CALLBACK windowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    auto* editor = reinterpret_cast<Editor*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        editor = static_cast<Editor*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        editor->frame = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(editor));
    }
    return editor ? editor->handle(message, wParam, lParam) : DefWindowProcW(hwnd, message, wParam, lParam);
}

bool runEditor()
{
    HINSTANCE instance = GetModuleHandleW(nullptr);
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_LISTVIEW_CLASSES | ICC_TREEVIEW_CLASSES | ICC_BAR_CLASSES};
    WNDCLASSW frame{};
    frame.hInstance = instance;
    frame.lpfnWndProc = windowProc;
    frame.lpszClassName = editorClass;
    frame.lpszMenuName = MAKEINTRESOURCEW(IDR_EDITOR_MENU);
    frame.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_TYKAL));
    frame.hCursor = LoadCursorW(nullptr, IDC_ARROW);

    WNDCLASSW viewport{};
    viewport.hInstance = instance;
    viewport.lpfnWndProc = DefWindowProcW;
    viewport.lpszClassName = viewportClass;
    viewport.hCursor = frame.hCursor;
    viewport.style = CS_OWNDC;

    if (!InitCommonControlsEx(&controls) || !RegisterClassW(&frame) || !RegisterClassW(&viewport)) {
        return SDL_SetError("Could not register the editor controls (Windows error %lu).", GetLastError());
    }

    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    Editor editor;
    editor.dpi = GetDpiForSystem();
    const int width = std::min<int>(pixels(1440, editor.dpi), (work.right - work.left) * 9 / 10);
    const int height = std::min<int>(pixels(900, editor.dpi), (work.bottom - work.top) * 9 / 10);
    HWND hwnd = CreateWindowExW(0, editorClass, title, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                                (work.left + work.right - width) / 2, (work.top + work.bottom - height) / 2,
                                width, height, nullptr, nullptr, instance, &editor);
    if (!hwnd) {
        return SDL_SetError("Could not open the editor (Windows error %lu).", GetLastError());
    }

    if (!editor.createChildren()) {
        DestroyWindow(hwnd);
        return false;
    }

    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    editor.toolbar.repaintSlider();
    SetFocus(editor.viewport);
    if (!editor.draw()) {
        DestroyWindow(hwnd);
        return false;
    }

    HACCEL keys = LoadAcceleratorsW(instance, MAKEINTRESOURCEW(IDR_SHORTCUTS));
    MSG msg{};
    int status;
    while ((status = GetMessageW(&msg, nullptr, 0, 0)) > 0) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE && !editor.dragging.empty()) {
            editor.cancelDrop();
            continue;
        }
        if (!editor.creation.handleKey(msg) && !editor.transform.handleKey(msg) &&
            !editor.handleSelection(msg) && (!keys || !TranslateAcceleratorW(hwnd, keys, &msg))) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (IsChild(editor.properties.body, GetFocus())) editor.creation.close();
        if (editor.view && editor.navigation.dirty) {
            if (editor.creation.isEditing(GetFocus())) editor.transform.refreshTransform();
            editor.document.updateTitle(hwnd, editor.navigation.camera);
        }

        SDL_Event event;
        bool redraw = editor.navigation.dirty;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                PostMessageW(hwnd, WM_CLOSE, 0, 0);
            }
            if (event.type == SDL_EVENT_RENDER_DEVICE_RESET) editor.sceneRenderer.reset();
            redraw = redraw || tykal::needsRedraw(event) ||
                     event.type == SDL_EVENT_RENDER_DEVICE_RESET || event.type == SDL_EVENT_RENDER_TARGETS_RESET;
        }
        if (redraw && editor.view && !IsIconic(hwnd) && !editor.draw()) {
            DestroyWindow(hwnd);
            return false;
        }
    }
    if (status == -1) {
        DestroyWindow(hwnd);
        return SDL_SetError("Could not read the Windows message queue.");
    }
    return true;
}
}

int main(int, char**)
{
    SDL_SetAppMetadata("Tykal Editor", "0.1.0", "com.tykal.editor");
    // GetMessage drives the native menu, panel controls and the wrapped child.
    SDL_SetHint(SDL_HINT_WINDOWS_ENABLE_MESSAGELOOP, "0");
    SDL_SetHint(SDL_HINT_MOUSE_AUTO_CAPTURE, "0");
    const bool success = SDL_Init(SDL_INIT_VIDEO) && runEditor();
    if (!success) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Tykal Editor", SDL_GetError(), nullptr);
    }
    SDL_Quit();
    return success ? 0 : 1;
}
