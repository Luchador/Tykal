# Tykal

This first version contains two separate Windows x64 applications. Both use C++17 and SDL3.

- **Tykal.exe** opens a resizable game window with a blank charcoal view.
- **TykalEditor.exe** opens a native Windows editor. Drag the vertical dividers to change the Content Browser and right column widths. Drag the horizontal divider to change the height of Scene Outliner and Properties. Use **File → Close** or **Alt+F4** to exit.

The panels start empty. The two right panels share a width. Divider settings last until the editor closes. The game and editor can run at the same time.

## Build on Windows 11

Install Visual Studio 2022 or its Build Tools with **Desktop development with C++**, a Windows SDK and **C++ CMake tools for Windows**. The project includes the SDL3 development files needed for an offline build.

Double-click **build.bat** in the extracted project folder. Open **build\\bin\\Release** to run either application. Keep **SDL3.dll** beside the executables.

For a Visual Studio solution, these commands also work from the project root with CMake 3.21 or newer on PATH.

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
```

For Ninja, run the following from an x64 Native Tools Command Prompt. Use a separate build directory when changing generators.

```bat
cmake -S . -B build-ninja -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-ninja
```

## Source guide

| Path | Purpose |
| --- | --- |
| `src/game/main.cpp` | SDL3 game window and event loop |
| `src/editor/main.cpp` | Win32 controls, mouse capture, DPI changes and SDL3 viewport |
| `src/editor/Layout.cpp` | Panel sizes, divider hit testing and drag limits |
| `src/common/Viewport.h` | Shared background drawing for both views |
| `resources/Editor.rc` | Native menu and command IDs defined in `Resource.h` |
| `third_party/SDL3` | SDL 3.4.22 x64 DLL, headers, import libraries and license |

The editor owns the native child window in the center and attaches SDL3 to that handle. Both programs currently repaint on demand. Movement, world loading, object interaction and teleportation are future work.

## Layout tests

After using the Visual Studio build above, run these commands to check dragging, narrow windows and DPI scaling.

```powershell
cmake -S . -B build -DTYKAL_BUILD_TESTS=ON
cmake --build build --target LayoutTests --config Release
ctest --test-dir build -C Release --output-on-failure
```

SDL is provided by the [SDL project](https://github.com/libsdl-org/SDL/releases/tag/release-3.4.22) under the [zlib license](third_party/SDL3/LICENSE.txt). The Windows headers, DLL and Visual C++ import library come from its VC development archive. The MinGW import library comes from the matching MinGW archive.
