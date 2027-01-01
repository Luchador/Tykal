# Tykal

This first version contains two separate Windows x64 applications. Both use C++17 and SDL3.

- **Tykal.exe** opens a resizable game window with a blank charcoal view.
- **TykalEditor.exe** opens a native Windows editor. Drag the vertical dividers to change the Content Browser and right column widths. Drag the horizontal divider to change the height of Scene Outliner and Properties. Use **File → Close** or **Alt+F4** to exit.

The two right panels share a width. Divider settings last until the editor closes. The game and editor can run at the same time.

## Content Browser

Right-click in **Models**, **Textures** or **Particles** and choose **New Folder** at the top of the menu. Enter a Windows folder name and click **Create**. The new folder appears under the selected folder and is selected automatically. To create a sibling, right-click its parent. To create a top-level folder, right-click the tab's root row.

Use the arrows to expand or collapse branches. Each tab remembers its selection during the session. Click the tab again to refresh after changing folders in File Explorer.

| Tab | Folder on disk |
| --- | --- |
| Models | `assets/models` |
| Textures | `assets/textures` |
| Particles | `assets/particles` |

These are real directories shared with File Explorer. Folder creation is independent of level saves and scene undo. The editor skips linked folders and junctions.

**Models** opens by default. Select a folder to see its thumbnails below the tree. Right-click and choose **Import Model...** to copy a self-contained glTF 2.0 Binary (`.glb`) into that folder. An import cannot overwrite an existing file. Separate folders can contain models with the same filename. The Scene Outliner shows the folder path for nested models.

Levels store model paths relative to `assets/models`, for example `Furniture/Chairs/Oak.glb`. Existing top-level model references still work. Moving or renaming a folder in Explorer does not rewrite references in saved levels. A standalone copy outside the source tree uses the assets folder beside the executable, just like levels.

### Moving and deleting model files

Drag a thumbnail onto a highlighted folder in the Models tree. Hover over a branch to open it or near the top or bottom to scroll. Drop on **Models** to move the GLB back to the root. Press **Esc** to cancel. The browser stays in the source folder so you can move more files.

The move updates all matching paths in saved `.lvl` files under `assets/levels`, including subdirectories. It also updates the open scene and its undo and redo history without saving other edits. A conflicting filename or an unreadable level stops the move. Use the editor for moves because changes made in File Explorer do not update references.

Right-click a model thumbnail and choose **Delete File...** to delete the GLB after confirmation. Windows uses the Recycle Bin when available. Placements remain in levels as **[unavailable]** so restoring the file at the original path and reopening the level restores its appearance. To remove only a placement, select it in the viewport or Scene Outliner and press **Delete**. File moves and file deletion are outside the scene undo history.

In Blender, export with **+Y Up** and mesh compression disabled. Embed all images. Previews use neutral shading and the default scene's static node transforms. They omit textures, animation, skinning and morph deformation. Draco, Meshopt and sparse position or index data are unsupported.

**Textures** and **Particles** support folder organization. Asset import is currently available only in **Models**.

## Lighting a level

Right-click the viewport and open **Lights**. Adding the first light replaces the default preview lighting for both models and geometry. Delete the last light to restore it. Each level supports two directional lights and one ambient light.

- **Directional Light** starts white at intensity 1. The arrow on its sun icon shows the direction the rays travel. Drag the rotation rings (**E**) to aim it. At zero rotation it shines straight down along negative Y.
- **Ambient Light** starts white at intensity 0.35. It adds the same amount of light to every surface. Use it to brighten areas facing away from a directional light.

Click a sprite or its Scene Outliner entry. In Properties, click the color swatch to open the Windows picker or enter integer RGB values from 0 to 255. Intensity accepts nonnegative numbers. Zero turns off that light's contribution. **W** moves the sprite without changing illumination. Both lights affect the whole level. Light edits support undo and redo.

## Creating level geometry

Right-click in the viewport and choose **Geometry**. Right-drag still looks around. Moving the camera or adjusting its speed while holding the right button suppresses the menu.

The click places the centre of the footprint on the Y = 0 plane, using the same snapping and five-metre fallback as a model drop. Solids extend upward along Y. The new shape is immediately selected in the Scene Outliner and outlined in amber.

| Shape | Initial settings |
| --- | --- |
| Plane | Width and depth of 1 m on the XZ plane |
| Cube | Side length of 1 m |
| Sphere | Radius of 0.5 m, 32 segments, 16 latitude intervals |
| Cylinder | Radius of 0.5 m, height of 1 m, 32 segments |
| Circle | Filled horizontal disk with radius of 0.5 m and 32 segments |
| Cone | Radius of 0.5 m, height of 1 m, 32 segments |

The lower-left panel previews valid changes as you type. Use **Tab** between fields, **Enter** to return to the viewport or **Esc** to restore the field's starting value. Dimensions accept 0.001–100000 m, segments 3–128 and sphere rings 2–64.

Click empty viewport space or select another object to dismiss the panel and keep the shape. Using a gizmo or editing a transform in Properties also finishes creation. You can reselect the shape at any time to transform it.

**Ctrl+Z** undoes creation and its initial settings in one step. **Ctrl+Y** restores the adjusted shape. Saving during creation starts a separate undo step for further adjustments.

## Placing models

Drag a thumbnail from **Models** into the viewport with the left mouse button. A crosshair indicates a valid drop. Release to place the model, or press **Esc** or release outside the viewport to cancel.

The exported origin lands on the Y = 0 plane under the pointer. If the ray misses the plane in front of the camera, placement falls back to five metres along that ray. Scale and orientation come from the GLB. For large rooms, move back with **S** to see the exterior.

Each drop adds a separate entry to the **Scene Outliner** and marks the level as modified. Repeated placements share mesh data. Press **Ctrl+S** to save. On reopen, missing or unreadable models appear as **[unavailable]** and keep their saved positions. Restore the file at its original path under `assets/models` and reopen the level to load it again.

## Selecting and deleting models

Left-click a visible model in the viewport or click its **Scene Outliner** row. The visible edges of that placement turn amber. Click empty viewport space to clear selection. A newly dropped model starts selected.

With the viewport or Scene Outliner focused, press **Delete** to remove the selected placement. Other copies and the source GLB remain intact. **Ctrl+S** saves the change. Selection alone leaves the level unchanged.

## Object Mode and Edit Mode

Start in **Object Mode**. Select one or more shapes or model placements, then press **Tab** or click **Object Mode** at the far left of the toolbar. The button changes to **Edit Mode**. Click it again or press **Tab** to return. In numeric fields, Tab still advances to the next field.

| Edit tool | Key | Selects |
| --- | --- | --- |
| Vertex | **1** | A corner or point |
| Edge | **2** | Both endpoints of an edge |
| Face | **3** | All vertices of a surface polygon |

Click a visible component to select it. **Shift+click** toggles additional components, including those on other objects selected before entering Edit Mode. Click empty space to clear the component selection. Changing tools clears the component selection too.

Use **W** to move, **E** to rotate or **R** to scale. The gizmo pivots around the average of the selected vertices, counting shared corners once. Rotation and scale need more than one distinct point to have a visible effect. World and Local axes and translation snapping work in both modes. Press **Esc** during a drag to cancel it. Each completed drag is one **Ctrl+Z** undo step. **Ctrl+Y** redoes it.

For example, create a cube, press **Tab**, press **3**, select the top face and drag the green translation handle to change the height while keeping the bottom fixed. Switch to Object Mode to duplicate, delete or edit whole objects in Properties. Changing the object selection in the Outliner also returns to Object Mode.

Generated geometry keeps its quad faces and round caps. GLBs expose triangle faces and group corners at identical source positions within each placement. Edits are saved in the level, leaving the source GLB and other placements unchanged. Keep the original vertex ordering when replacing a GLB. Lights, missing models and objects with zero scale are skipped.

### Deleting components and filling faces

In Edit Mode, **Delete** removes the selected components. Deleting a vertex also removes its incident edges and faces. Deleting an edge removes the faces that use it. Deleting a face leaves its boundary edges and vertices available for reuse. Even if you delete every vertex, the object stays in the Scene Outliner. Use Object Mode to delete the object itself.

To close a hole, select components on one object and press **F**.

- **Vertex (1) → Fill Face** needs at least three vertices. If existing edges do not define a single path around the perimeter, Shift+click the vertices in perimeter order.
- **Edge (2) → Fill Face** accepts a closed loop, an open chain of two or more edges, or two opposite edges. An open chain closes automatically.

The editor switches to Face mode and selects the new face. The **Face** menu is reserved for future tools. **Ctrl+Z** undoes each Delete or Fill Face operation and restores the prior selection. **Ctrl+Y** redoes it.

### Extruding edges and faces

In Edit Mode, choose **Edge (2)** or **Face (3)**, select the components and press **W**. Hold **Shift** as you start dragging a translation arrow. Edges extend into connected quads. Faces move out as a region, with new walls only around its boundary. The new rim or cap stays selected for another extrusion. A closed selection with no boundary cannot be extruded.

**Shift+click** still toggles selection. An extrusion starts after the pointer crosses the Windows drag threshold. Press **Esc** or finish at zero displacement to discard it. The whole extrusion is a single undo step.

With **Local** enabled in Face mode, the green **Y** handle follows the active face normal. Red and blue stay tangent to the face. When several faces are selected, the last one selected sets the direction for the group. On a nonplanar face the direction comes from the area-weighted triangle normals. Switch to **World** for fixed axes.

## Zoom to Selected

Select a model or level shape, then press **Z** or choose **View → Zoom to Selected**. The camera eases into place over 0.35 seconds, keeping a margin around the selection. It preserves your viewing direction unless a horizontal surface would be nearly edge-on. Right-drag, use the movement keys or press **Esc** to interrupt the move.

**Shift+left-click** objects in the viewport or rows in the Scene Outliner to add or remove them from a group. Press **Z** to frame the group together. A plain click returns to single selection. Use the gizmo to transform the group. Select one object to use numeric Properties or Delete.

The editor skips unavailable models and leaves the camera in place if there is nothing to frame. Camera changes are saved with the level. **Ctrl+Z** remains Undo.

## Transform toolbar

The toolbar spans the editor below the menu. Its settings apply to the current editor session. Changing them leaves existing placements untouched.

- **Snap** starts off with **1 m** selected. Click the grid icon to toggle snapping. Press **[** for a smaller step or **]** for a larger step. The choices are 0.01, 0.1, 1, 10 and 100 metres. The current step remains visible when snapping is off.
- **World / Local** starts in World. Click the globe or cube to switch between fixed world axes and the last selected object's rotated axes. The choice affects translation, rotation and scale.
- With snapping on, dropping a model rounds its position to the world grid. Numeric Position fields round the edited world coordinate. World translation snaps the active coordinate. Local translation snaps distance from the start of the drag along the rotated axis. Rotation and scale remain continuous.

The editor looks for `btn_snap_to_grid_off`, `btn_snap_to_grid_on`, `btn_transform_global` and `btn_transform_local` in `assets/textures/editor` at startup. It tries PNG, WebP and BMP in that order. Embedded icons provide a fallback if the files or Windows image codecs are unavailable.

## Transform gizmos

Select one or more models or level shapes and release the right mouse button. With the viewport or Scene Outliner focused, press a tool key and drag a handle with the left mouse button.

| Key | Tool | How to use it |
| --- | --- | --- |
| W | Translate | Drag an arrow along the selected axis. This is the starting tool. |
| Shift + drag a translation arrow in Object Mode | Duplicate | Hold Shift as you start dragging to move a copy of the selection. The originals stay in place. Escape or finishing at the starting position discards the copy. Undo and Redo treat the entire operation as one edit. |
| Shift + drag a translation arrow in Edit Mode | Extrude | Extend selected edges or faces. |
| E | Rotate | Drag around a ring to rotate around its axis. |
| R | Scale | Drag a square handle away from the pivot to enlarge along the selected axis or toward it to shrink. Drag the center square up or right to enlarge all axes together, down or left to shrink. |

Red controls X, green controls Y and blue controls Z. The active handle turns amber. For a single object, Properties update as you drag. Release to commit one undo step or press **Esc** to cancel.

The pivot is the exported origin for a model and the centre for a level shape. With multiple objects selected, the pivot is the average of their individual pivots. Rotation and scale change both the objects and their offsets from that point. Snapping rounds the group translation once, keeping the spacing intact. Local mode uses the last selected object's orientation for the entire group.

The gizmo keeps a constant screen size. For a single selection, the Properties panel displays world position, XYZ Euler angles and local scale. A ring drag can update multiple Euler angles. Use Properties to restore a zero scale or change its sign. If an axis points directly at the camera or the pivot is offscreen, move the camera for a better view.

## Undo and redo

Use **Edit → Undo** (**Ctrl+Z**) and **Edit → Redo** (**Ctrl+Y**) for placements, deletions, individual Properties edits and gizmo moves. An entire drag is one step. Selection and camera movement stay outside the edit history.

Saving keeps the history. Making a new edit after undo clears the redo steps. Creating or opening a level starts a fresh history. The level stores the resulting placements, transforms, level geometry and lights. Undo history stays in memory.

## Editing an object's transform

Select one model or level shape to show nine numeric fields in **Properties**. Each placement keeps its own transform.

| Group | X, Y and Z values |
| --- | --- |
| Position | World coordinates of the pivot in metres. Y points up. |
| Rotation | Degrees around the X, Y and Z axes. Change Y to turn a model on the ground. |
| Scale | Local multipliers. Use 1 for the original size, 0.5 for half size and 2 for double size. |

Press **Enter** or leave a field to apply its value. **Tab** and **Shift+Tab** move between fields. **Esc** restores the active field's previous value. **Ctrl+S** applies the active field and saves the level. Invalid numbers revert to the previous value.

The renderer scales in local space, applies any shear, rotates around fixed X, Y and Z axes in that order, then translates the model. Setting a scale to zero can flatten or hide the model. You can still select it in the Scene Outliner.

## Working with levels

The editor starts with an untitled view. Source levels live in `assets/levels` at the project root. Git ignores new files under `assets/`, including levels and models. Back up these files separately. Previously tracked assets remain tracked.

| File command | Shortcut | Action |
| --- | --- | --- |
| New Level | Ctrl+N | Name and create a blank level at the starting camera position. The editor adds `.lvl` automatically and rejects duplicate names. |
| Open Level | Ctrl+O | Search the list by filename, then double-click a level or select it and choose Open. |
| Save | Ctrl+S | Save the active view. The first save of an untitled view asks for a name. |

The title bar shows the current filename. An asterisk marks an unsaved view. Before creating or opening another level or closing the editor, choose **Yes** to save, **No** to discard changes or **Cancel** to stay in the current view.

Levels with custom surfaces use **version 9**, or **version 10** if any surface has loose edges or no triangles. Each edited placement stores its own surface with vertex positions, triangles and face groups. The original GLB stays unchanged and must still be available. Older editors cannot open versions newer than they support.

Levels with vertex edits and no extrusions use **version 8**. The vertices section stores only changed local coordinates by object and vertex index. Older editors cannot open version 8. Without vertex edits, levels with lights use **version 7**. The lights section stores each type, position, rotation, RGB color and intensity. Unedited shapes without lights use **version 6**. Each shape stores its centre, dimensions, subdivisions, rotation, scale and shear. Loading a version 5 file converts each original footprint to a centre without moving the shape. Save a backup before resaving if you need to open the file in an older editor.

To test, create a level, move the camera, save, and open a different level. Reopening the first level restores its camera. The editor opens versions 1 through 10. Levels without geometry, lights or vertex edits use version 3 or 4. Stretching a rotated model along a world axis can produce shear. Version 4 preserves shear and appends XY, XZ and YZ shear values to each model record. Older editors cannot read version 4. Older placements start with zero rotation and scale (1, 1, 1). The camera record stores X, Y, Z in metres followed by yaw and pitch in radians. A model count and one record per placement follow. Each record stores the path relative to `assets/models` followed by three XYZ groups for position in metres, rotation in degrees and scale.

```text
TYKAL_LEVEL 3
editor_camera 0 2 8 0 0
models 2
model "test_model.glb" 0 0 0 0 0 0 1 1 1
model "test_model.glb" 10 0 0 0 90 0 1 2 1
```

When launched from a build inside the repository, the editor locates the source folder from the executable path. For an external build, launch from the repository or one of its subfolders. A standalone copy outside a checkout uses `assets/levels` beside the executable.

## Editor appearance

The editor uses a dark theme by default. Use the named colors in [Theme.h](src/editor/Theme.h) for new controls and viewport surfaces. Keep Win32 drawing, menu styling and Windows high-contrast handling in [WinTheme.cpp](src/editor/WinTheme.cpp). The game has its own rendering settings.

## Editor viewport

The viewport and model thumbnails use backface culling for all surfaces. Only the front of a triangle is visible and pickable. Planes and circles face up (+Y) when created. Looking up from underneath lets you see and select objects above them. Edit Mode keeps vertex and edge overlays available from either side. Mirrored objects retain their outward-facing surfaces.

The camera starts facing the world origin. Three lines extend **0.5 metres** from the origin along positive X (red), Y (green) and Z (blue). Y is up. The lines stay in the world, so they can move off screen as you fly around.

Click the viewport to return keyboard focus after using a side panel.

| Input | Action |
| --- | --- |
| Z | Smoothly frame the selection. |
| Hold right mouse button and move the mouse | Look around. Release to restore the pointer. |
| Hold right mouse button and scroll in the viewport | Scroll up to speed up the camera or down to slow it down. |
| W / S | Fly forward / backward in the direction of view |
| A / D | Strafe left / right |
| Q / E | Move down / up along world Y |
| Home | Restore the starting view |
| Esc | Release mouse capture |

Hold the right mouse button for forward movement with **W** and upward movement with **E**. With it released, **W**, **E** and **R** select gizmos. **A**, **S**, **D** and **Q** continue to move the camera either way.

The **Camera** slider on the right of the toolbar controls movement speed from 0.1 to 100 m/s. It starts at 1.5 m/s and updates as you adjust speed with the wheel. Diagonal movement uses the same speed.

## Build and run on Windows 11 x64

Use **Visual Studio 2026** for the compiler and Windows SDK. The steps below use **Visual Studio Code** as the editor. The repository includes SDL3, so no separate SDL installation is needed.

### 1. Install the tools

- In Visual Studio Installer, install **Visual Studio 2026** or **Build Tools 2026**. Select **Desktop development with C++**, including MSVC x64/x86 build tools and a Windows SDK.
- Install [Git for Windows](https://git-scm.com/downloads/win) and [CMake](https://cmake.org/download/) using the Windows x64 installer. Add CMake to PATH. The [Visual Studio 2026 generator](https://cmake.org/cmake/help/latest/generator/Visual%20Studio%2018%202026.html) requires **CMake 4.2 or newer**.
- Install [VS Code](https://code.visualstudio.com/) and Microsoft's [C/C++](https://marketplace.visualstudio.com/items?itemName=ms-vscode.cpptools) and [CMake Tools](https://marketplace.visualstudio.com/items?itemName=ms-vscode.cmake-tools) extensions.

Open a new PowerShell terminal and check which CMake installation it uses.

```powershell
where.exe cmake
cmake --version
```

The included [build tasks](.vscode/tasks.json) use `C:\Program Files\CMake\bin\cmake.exe`. If MSYS2 appears first and reports an older version, move `C:\Program Files\CMake\bin` above `C:\msys64\mingw64\bin` in your Windows PATH, then restart VS Code. To change only the current terminal session, run the following command.

```powershell
$env:Path = "C:\Program Files\CMake\bin;$env:Path"
```

### 2. Open the project

For a fresh checkout, run these commands from the directory where you want to keep Tykal.

```powershell
git clone https://github.com/Luchador/Tykal.git
cd Tykal
code .
```

If you already have a checkout, use **File → Open Folder** in VS Code and select the directory containing `CMakeLists.txt`. Run all remaining commands from that directory.

### 3. Configure VS Code

Press **Ctrl+Shift+P** and choose **Preferences: Open Workspace Settings (JSON)**. Add these settings to the existing JSON object. Git ignores `.vscode/settings.json`, so each checkout can have its own local settings.

```json
{
    "cmake.cmakePath": "C:/Program Files/CMake/bin/cmake.exe",
    "cmake.generator": "Visual Studio 18 2026",
    "cmake.platform": "x64",
    "cmake.buildDirectory": "${workspaceFolder}/build",
    "cmake.configureOnOpen": true
}
```

If you installed CMake elsewhere, update both `cmake.cmakePath` and the two build commands in `.vscode/tasks.json`.

Run these commands from the Command Palette (**Ctrl+Shift+P**) in order.

1. **CMake: Select a Kit** — choose the Visual Studio 2026 **amd64** or **x64** kit. If it is missing, run **CMake: Scan for Kits** first.
2. **CMake: Select Variant** — choose **Release**.
3. **CMake: Configure** — wait for generation to finish. If the build directory was configured with another generator or compiler, use **CMake: Delete Cache and Reconfigure** instead.
4. **CMake: Set Build Target** — choose **ALL_BUILD** or **all**.
5. **CMake: Build** — build the game and editor.

The first build creates `Tykal.exe`, `TykalEditor.exe` and `SDL3.dll` in `build\bin\Release`. Keep the DLL beside both executables.

### 4. Build and launch from VS Code

Run **Tasks: Run Task** from the Command Palette, then choose **Run Tykal Editor** or **Run Tykal**. Each task builds its own target in **Release** before launching it, regardless of the variant selected in CMake Tools.

| Shortcut | Task | Executable |
| --- | --- | --- |
| **F5** | Run Tykal Editor | `TykalEditor.exe` |
| **F6** | Run Tykal | `Tykal.exe` |

To enable these shortcuts, open **Preferences: Open Keyboard Shortcuts (JSON)** from the Command Palette. Paste the following array into an empty file, or append the two objects inside the existing array. These [keyboard shortcuts](https://code.visualstudio.com/docs/editor/tasks#_binding-keyboard-shortcuts-to-tasks) are stored in your VS Code user profile.

```json
[
    {
        "key": "f5",
        "command": "workbench.action.tasks.runTask",
        "args": "Run Tykal Editor",
        "when": "resourcePath =~ /[\\\\\\/]Tykal[\\\\\\/]/i && !inDebugMode"
    },
    {
        "key": "f6",
        "command": "workbench.action.tasks.runTask",
        "args": "Run Tykal",
        "when": "resourcePath =~ /[\\\\\\/]Tykal[\\\\\\/]/i && !inDebugMode"
    }
]
```

Save the file, then open a source file such as `src/editor/main.cpp` and press **F5** or **F6**. The bindings apply when the active file is under a folder named `Tykal` and no debugging session is active. If you renamed the checkout, change `Tykal` in both `when` expressions to match the folder name.

Both tasks launch without attaching a debugger. To use breakpoints, switch to **Debug** with **CMake: Select Variant**, choose **CMake: Set Launch/Debug Target**, select `TykalEditor` or `Tykal`, then run **CMake: Debug**. Close the running copy of an application before rebuilding it so Windows can replace its executable.

## PowerShell quick reference

These commands also work independently of VS Code. Configure once per checkout, then repeat the build and launch commands as needed.

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release --parallel

# Launch either application or both
Start-Process .\build\bin\Release\TykalEditor.exe
Start-Process .\build\bin\Release\Tykal.exe
```

To build a single target, use one of the following commands.

```powershell
cmake --build build --config Release --target TykalEditor --parallel
cmake --build build --config Release --target Tykal --parallel
```

You can also double-click `build.bat` to build Release after configuring the project. For a Debug build, run `cmake --build build --config Debug --parallel`. The Debug executables and SDL3 runtime go into `build\bin\Debug`.

### Optional Ninja build

Run these commands in an x64 Native Tools Command Prompt with Ninja on PATH. A separate build directory keeps Ninja's cache independent of the Visual Studio build.

```bat
cmake -S . -B build-ninja -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-ninja
```

## Source guide

| Path | Purpose |
| --- | --- |
| `src/game/main.cpp` | SDL3 game window and event loop |
| `src/editor/main.cpp` | Win32 controls, mouse capture, DPI changes and SDL3 viewport |
| `src/common/Level.cpp` | Versioned source level format, filename validation and safe file replacement |
| `src/editor/LevelDocument.cpp` | Level dialogs, project folder discovery and unsaved changes |
| `src/editor/ContentBrowser.cpp` | Browser tabs, model picker and preview queue |
| `src/common/Geometry.cpp` | Primitive validation and surface generation |
| `src/editor/CreationPanel.cpp` | Initial shape settings in the lower-left corner of the viewport |
| `src/common/Model.cpp` | GLB geometry, discovery and import |
| `src/editor/ModelThumbnail.cpp` | Y-up software preview renderer |
| `src/editor/AssetPaths.cpp` | Shared project asset directory lookup |
| `src/editor/Layout.cpp` | Panel sizes, divider hit testing and drag limits |
| `src/editor/Navigation.cpp` | Viewport focus, mouse look and movement input |
| `src/editor/Camera.cpp` | Camera orientation, movement, perspective and clipping |
| `src/editor/TransformPanel.cpp` | Numeric properties for the selected model |
| `src/math/Transform.h` | Local scale, rotation and translation |
| `src/editor/Scene.cpp` | Placed model instances, shared geometry and edit history |
| `src/editor/SceneRenderer.cpp` | Perspective rendering and near-plane clipping |
| `src/editor/Rasterizer.h` | Depth-tested triangles for the viewport and thumbnails |
| `src/editor/Toolbar.cpp` | Snap distance and world/local buttons |
| `src/editor/Gizmo.h` | Transform handles, ring hit testing and drag calculations |
| `src/editor/Axes.cpp` | SDL3 drawing of the world axes and transform gizmos |
| `src/common/Viewport.h` | Game background and shared redraw events |
| `resources/Editor.rc` | Native menu and command IDs defined in `Resource.h` |
| `third_party/SDL3` | SDL 3.4.22 x64 DLL, headers, import libraries and license |

The editor owns the native child window in the center and attaches SDL3 to that handle. Both programs currently repaint on demand. Player movement, world loading, object interaction and teleportation are future work.

## Shared math

Both programs use the header-only C++17 target `TykalMath`. The headers have no SDL or Windows dependencies. Use double-precision vectors, metres for world positions and radians for angles.

```cpp
#include "math/Angles.h"
#include "math/Vector.h"

namespace math = tykal::math;
constexpr math::Vec3 forward{0, 0, -1};
constexpr math::Vec3 right = math::cross(forward, math::axisY);
constexpr double verticalFov = math::radians(60);
```

- `Vec2` and `Vec3` support addition, subtraction, negation, scalar multiplication and division.
- `dot` returns a scalar. `cross` follows the right-hand rule in 3D and returns the signed Z component in 2D. `perpendicular` rotates a 2D vector from (x, y) to (−y, x).
- `length`, `distance` and `normalized` work in both dimensions. Normalizing a zero vector returns zero. Use `lengthSquared` or `distanceSquared` for comparisons against squared thresholds.
- `lerp(a, b, t)` interpolates between two vectors and allows extrapolation outside [0, 1]. Use `radians` and `degrees` for angle conversion.

## Tests

After using the Visual Studio build above, run these commands to check vector math, panel layout, DPI scaling, camera movement, projection, level files, model imports, placement, occlusion and thumbnail rendering.

```powershell
cmake -S . -B build -DTYKAL_BUILD_TESTS=ON
cmake --build build --target MathTests LayoutTests CameraTests LevelTests ModelTests --config Release
ctest --test-dir build -C Release --output-on-failure
```

SDL is provided by the [SDL project](https://github.com/libsdl-org/SDL/releases/tag/release-3.4.22) under the [zlib license](third_party/SDL3/LICENSE.txt). The Windows headers, DLL and Visual C++ import library come from its VC development archive. The MinGW import library comes from the matching MinGW archive.

The bundled [cgltf 1.15](https://github.com/jkuhlmann/cgltf/tree/v1.15) parser includes jsmn. Both MIT notices are in [cgltf.h](third_party/cgltf/cgltf.h).
