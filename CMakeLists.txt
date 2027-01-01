cmake_minimum_required(VERSION 3.21)
project(Tykal VERSION 0.1.0 LANGUAGES CXX)

if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR
   CMAKE_SYSTEM_PROCESSOR MATCHES "^(ARM|arm|aarch)" OR
   CMAKE_GENERATOR_PLATFORM MATCHES "^(ARM|arm)")
    message(FATAL_ERROR "The bundled SDL3 development files require a Windows x64 target.")
endif()
enable_language(RC)

# Only the x64 runtime, headers and import libraries from SDL 3.4.22 are needed.
set(sdl_dir "${CMAKE_CURRENT_SOURCE_DIR}/third_party/SDL3")
set(sdl_lib "${sdl_dir}/lib/x64")
add_library(SDL3::SDL3 SHARED IMPORTED)
set_target_properties(SDL3::SDL3 PROPERTIES
    INTERFACE_INCLUDE_DIRECTORIES "${sdl_dir}/include"
    IMPORTED_LOCATION "${sdl_lib}/SDL3.dll"
    IMPORTED_IMPLIB "${sdl_lib}/SDL3.lib")
if(MINGW)
    set_target_properties(SDL3::SDL3 PROPERTIES IMPORTED_IMPLIB "${sdl_lib}/libSDL3.dll.a")
endif()

add_library(TykalMath INTERFACE)
target_include_directories(TykalMath INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_features(TykalMath INTERFACE cxx_std_17)
target_sources(TykalMath INTERFACE src/math/Angles.h src/math/Vector.h src/math/Transform.h)

add_library(TykalModels STATIC src/common/AssetFolders.h src/common/Model.cpp src/common/Model.h)
target_include_directories(TykalModels SYSTEM PRIVATE third_party/cgltf)
target_link_libraries(TykalModels PUBLIC TykalMath)

add_executable(Tykal WIN32 src/game/main.cpp)
add_executable(TykalEditor WIN32
    src/editor/main.cpp
    src/editor/EditMode.cpp
    src/editor/MeshEditing.cpp
    src/editor/EditMode.h
    src/editor/Gizmo.h
    src/editor/Toolbar.cpp
    src/editor/Toolbar.h
    src/editor/TransformOps.h
    src/editor/TransformSettings.h
    src/editor/TransformPanel.cpp
    src/editor/TransformPanel.h
    src/common/Geometry.cpp
    src/common/Geometry.h
    src/editor/CreationPanel.cpp
    src/editor/CreationPanel.h
    src/editor/Scene.cpp
    src/editor/Scene.h
    src/editor/Framing.h
    src/editor/Lighting.h
    src/editor/SceneRenderer.cpp
    src/editor/SceneRenderer.h
    src/editor/Rasterizer.h
    src/editor/Selection.h
    src/editor/AssetPaths.cpp
    src/editor/AssetPaths.h
    src/editor/ModelFiles.cpp
    src/editor/ModelFiles.h
    src/editor/ContentBrowser.cpp
    src/editor/ContentBrowser.h
    src/editor/ModelThumbnail.cpp
    src/editor/ModelThumbnail.h
    src/common/Level.cpp
    src/common/Level.h
    src/editor/LevelDocument.cpp
    src/editor/LevelDocument.h
    src/editor/Theme.h
    src/editor/WinTheme.h
    src/editor/WinTheme.cpp
    src/editor/Axes.cpp
    src/editor/Axes.h
    src/editor/Camera.cpp
    src/editor/Camera.h
    src/editor/CameraSpeed.h
    src/editor/Navigation.cpp
    src/editor/Navigation.h
    src/editor/Layout.cpp
    src/editor/Layout.h
    resources/Editor.rc)
target_link_libraries(TykalEditor PRIVATE TykalModels shell32 ole32 windowscodecs comdlg32 comctl32 uxtheme dwmapi)

# Both programs share an output folder and one copy of SDL3.dll.
set(bin_dir "${CMAKE_BINARY_DIR}/bin/$<CONFIG>")
add_custom_target(TykalRuntime
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${bin_dir}"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "$<TARGET_FILE:SDL3::SDL3>" "${bin_dir}"
    VERBATIM)

foreach(app IN ITEMS Tykal TykalEditor)
    target_sources(${app} PRIVATE src/common/Viewport.h resources/App.rc)
    target_include_directories(${app} PRIVATE src resources)
    target_link_libraries(${app} PRIVATE SDL3::SDL3 TykalMath)
    target_compile_features(${app} PRIVATE cxx_std_17)
    target_compile_definitions(${app} PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0A00)
    set_target_properties(${app} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${bin_dir}")
    add_dependencies(${app} TykalRuntime)
    if(MSVC)
        target_compile_options(${app} PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:/W4;/permissive-;/utf-8>")
        # App.rc already embeds our DPI and common controls manifest.
        target_link_options(${app} PRIVATE /MANIFEST:NO)
    elseif(MINGW)
        target_compile_options(${app} PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic>")
        target_link_options(${app} PRIVATE -municode -static)
    endif()
endforeach()

set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT TykalEditor)

option(TYKAL_BUILD_TESTS "Build math, layout, camera, model and level tests" OFF)
if(TYKAL_BUILD_TESTS)
    enable_testing()
    add_executable(LayoutTests tests/LayoutTests.cpp src/editor/Layout.cpp)
    add_executable(CameraTests tests/CameraTests.cpp src/editor/Camera.cpp)
    add_executable(MathTests tests/MathTests.cpp)
    target_link_libraries(CameraTests PRIVATE TykalMath)
    target_link_libraries(MathTests PRIVATE TykalMath)
    add_executable(LevelTests src/common/Geometry.cpp tests/LevelTests.cpp src/common/Level.cpp src/editor/Camera.cpp)
    target_link_libraries(LevelTests PRIVATE TykalMath)
    target_compile_definitions(LevelTests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    add_executable(ModelTests src/editor/MeshEditing.cpp src/editor/EditMode.cpp src/editor/ModelFiles.cpp src/common/Level.cpp src/editor/Camera.cpp src/common/Geometry.cpp tests/ModelTests.cpp src/editor/Scene.cpp src/editor/ModelThumbnail.cpp)
    target_link_libraries(ModelTests PRIVATE TykalModels)
    target_compile_definitions(ModelTests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_include_directories(ModelTests PRIVATE "${sdl_dir}/include")
    add_test(NAME Model COMMAND ModelTests)
    foreach(test IN ITEMS LayoutTests CameraTests MathTests LevelTests ModelTests)
        target_include_directories(${test} PRIVATE src)
        target_compile_features(${test} PRIVATE cxx_std_17)
        if(MINGW)
            target_link_options(${test} PRIVATE -static)
        endif()
    endforeach()
    add_test(NAME Level COMMAND LevelTests)
    add_test(NAME Math COMMAND MathTests)
    add_test(NAME Camera COMMAND CameraTests)
    add_test(NAME Layout COMMAND LayoutTests)
endif()
