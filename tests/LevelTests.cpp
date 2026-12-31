#include "common/Level.h"
#include "editor/Camera.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace fs = std::filesystem;

namespace
{
void check(bool ok, const char* message)
{
    if (!ok) throw std::runtime_error(message);
}

template<class Operation>
void expectError(Operation operation)
{
    try {
        operation();
    } catch (const std::exception&) {
        return;
    }
    throw std::runtime_error("Expected a level error");
}

void test(const fs::path& root)
{
    using namespace tykal;
    check(levelFilename(L"The Library") == L"The Library.lvl", "Extension missing");
    check(levelFilename(L"Hall.v2.LVL") == L"Hall.v2.lvl", "Extension duplicated");
    check(levelFilename(L"\u6c34") == L"\u6c34.lvl", "Unicode was lost");
    for (const auto* invalid : {L"", L".lvl", L"..", L"../room", L"..\\room", L"X:room",
                                L"name*", L"hall.", L"room ", L" ", L"aux", L"CoM1.note", L"NUL.lvl"}) {
        expectError([&] { levelFilename(invalid); });
    }

    const auto folder = root / "assets" / "levels";
    const auto path = folder / "Gallery.lvl";
    editor::Camera camera;
    camera.look(17, -23);
    camera.move(1, 1, 0, 0.347);
    const Level first{camera.position(), camera.yawRadians(), camera.pitchRadians()};
    writeLevel(path, first, SaveMode::Create);
    const auto loaded = readLevel(path);
    check(camera.sameView(editor::Camera(loaded.editorEye, loaded.editorYaw, loaded.editorPitch)),
          "Camera failed to round-trip");

    const Level second{{-3.25, 11, 0}, 0.125, -0.25};
    expectError([&] { writeLevel(path, second, SaveMode::Create); });
    check(readLevel(path).editorYaw == first.editorYaw, "Duplicate replaced original");
    writeLevel(folder / "Neighbor.lvl", first, SaveMode::Create);
    writeLevel(path, second, SaveMode::Replace);
    check(readLevel(path).editorYaw == second.editorYaw, "Replacement failed");
    check(readLevel(folder / "Neighbor.lvl").editorYaw == first.editorYaw, "Wrong file changed");
    check(std::distance(fs::directory_iterator(folder), fs::directory_iterator{}) == 2,
          "Temporary files left behind");

    std::ofstream(path) << "TYKAL_LEVEL 1\neditor_camera 1 2 3 0 0\n";
    check(readLevel(path).models.empty(), "Legacy level not empty");
    std::ofstream(path) << "TYKAL_LEVEL 2\neditor_camera 1 2 3 0 0\nmodels 1\nmodel \"old.glb\" 4 5 6\n";
    const auto legacy = readLevel(path).models.at(0);
    check(legacy.position.y == 5 && math::lengthSquared(legacy.rotationDegrees) == 0 &&
          math::distance(legacy.scale, {1, 1, 1}) == 0, "Wrong legacy transform");
    auto placed = second;
    const auto name = fs::u8path(u8"Room \u6c34.glb");
    placed.models = {{name, {1.25, 0, -3}}, {name, {-2, 5, 0.123456789012345}}};
    placed.models[1].rotationDegrees = {-45, 30.75, 190};
    placed.models[1].scale = {0.5, 1.23456789012345, -2};
    writeLevel(path, placed, SaveMode::Replace);
    const auto copy = readLevel(path);
    check(copy.models.size() == 2 && copy.models[0].filename == name && copy.models[1].filename == name &&
          copy.models[0].position.x == 1.25 && copy.models[1].position.y == 5 &&
          copy.models[1].position.z == placed.models[1].position.z, "Instance round-trip failed");
    check(math::distance(copy.models[1].rotationDegrees, placed.models[1].rotationDegrees) == 0 &&
          math::distance(copy.models[1].scale, placed.models[1].scale) == 0, "Transform round-trip");
    placed.models[1].shear = {0.5, -0.1, 0.25};
    writeLevel(path, placed, SaveMode::Replace);
    check(math::distance(readLevel(path).models[1].shear, placed.models[1].shear) == 0,
          "World stretch did not round-trip");
    {
        auto nested = placed;
        nested.models[0].filename = fs::path("Furniture") / "Tables" / name;
        writeLevel(path, nested, SaveMode::Replace);
        const auto restored = readLevel(path);
        check(restored.models[0].filename == nested.models[0].filename &&
              restored.models[1].filename == name, "Nested paths lost on save");
        for (auto badPath : {"../X.glb", "A/../X.glb", "A/./X.glb", "A/NUL/X.glb", "A /X.glb",
                             "/outside/X.glb", "C:/X.glb", "A/..\\X.glb", "dir:/X.glb"}) {
            nested.models[0].filename = badPath;
            expectError([&] { writeLevel(path, nested, SaveMode::Replace); });
        }
    }
    // A mixed level stores parametric shapes alongside existing model records.
    const size_t triangles[] = {2, 12, 48, 32, 8, 16};
    for (int i = 0; i < int(Shape::Count); ++i) {
        Primitive p{static_cast<Shape>(i), {2, -1, 3}, 0.75, 2.25, 8, 4};
        p.transform.rotationDegrees = {17, 34, -23};
        p.transform.scale = {2, -0.25, 0.75};
        p.transform.shear = {0.5, -0.1, 0.25};
        placed.geometry.push_back(p);
        const auto surface = buildLocalSurface(p);
        check(surface.triangles.size() == triangles[i], "Wrong triangle count");
        const bool flat = p.shape == Shape::Plane || p.shape == Shape::Circle;
        auto inside = -p.centreOffset();
        inside.y += 0.25;
        for (const auto& [a, b, c] : surface.triangles) {
            const auto v = surface.positions.at(a);
            const auto n = math::cross(surface.positions.at(b) - v, surface.positions.at(c) - v);
            check(flat ? n.y > 0 : math::dot(n, v - inside) > 0, "Degenerate or reversed triangle");
        }
    }
    writeLevel(path, placed, SaveMode::Replace);
    const auto mixed = readLevel(path);
    check(mixed.models.size() == 2 && mixed.models[1].shear.x == 0.5 && mixed.geometry.size() == 6,
          "Lost models or geometry");
    for (int i = 0; i < int(Shape::Count); ++i) {
        const auto& p = mixed.geometry[i];
        check(int(p.shape) == i && math::distance(p.transform.position - p.centreOffset(), {2, -1, 3}) == 0 && p.size == 0.75 &&
              p.height == 2.25 && p.segments == 8 && p.rings == 4, "Primitive round-trip");
        check(math::distance(p.transform.rotationDegrees, {17, 34, -23}) == 0 &&
              math::distance(p.transform.scale, {2, -0.25, 0.75}) == 0 &&
              math::distance(p.transform.shear, {0.5, -0.1, 0.25}) == 0, "Primitive transform round-trip");
    }
    auto broken = mixed;
    broken.geometry[0].size = 0;
    expectError([&] { writeLevel(path, broken, SaveMode::Replace); });
    check(readLevel(path).geometry.size() == 6, "Invalid geometry overwrote level");
    placed.models[0].scale.x = std::numeric_limits<double>::quiet_NaN();
    expectError([&] { writeLevel(path, placed, SaveMode::Replace); });
    placed.models[0].scale.x = 1;
    placed.models[0].position.y = std::numeric_limits<double>::infinity();
    expectError([&] { writeLevel(path, placed, SaveMode::Replace); });
    check(readLevel(path).models.size() == 2, "Invalid placement changed original");
    auto invalid = second;
    invalid.editorPitch = std::numeric_limits<double>::quiet_NaN();
    expectError([&] { writeLevel(path, invalid, SaveMode::Replace); });
    check(readLevel(path).editorYaw == second.editorYaw, "Invalid save changed original");
    expectError([&] { readLevel(folder / "missing.lvl"); });
    std::ofstream(path) << "TYKAL_LEVEL 5\neditor_camera 0 0 0 0 0\nmodels 0\ngeometry 1\nprimitive 1 4 5 6 2 1 32 16";
    const auto oldShape = readLevel(path).geometry.at(0);
    check(math::distance(oldShape.transform.position, {4, 6, 6}) == 0 &&
          math::distance(oldShape.transform.scale, {1, 1, 1}) == 0, "Version 5 base-to-centre conversion");
    std::ofstream(path) << "TYKAL_LEVEL 6\neditor_camera 0 0 0 0 0\nmodels 0\ngeometry 1\nprimitive 1 4 5 6 2 1 32 16";
    expectError([&] { readLevel(path); });
    {
        Light sun;
        sun.transform.position = {1, 2, 3};
        sun.transform.rotationDegrees = {-24, 56, 90};
        sun.color = {220, 0, 89};
        sun.intensity = 1.25;
        Light sky;
        sky.type = LightType::Ambient;
        auto lit = mixed;
        lit.lights = {sun, sky, sun};
        writeLevel(path, lit, SaveMode::Replace);
        const auto loaded = readLevel(path);
        check(loaded.geometry.size() == 6 && loaded.models.size() == 2 && loaded.lights.size() == 3 &&
              loaded.lights[1].type == LightType::Ambient && loaded.lights[0].intensity == 1.25 &&
              math::distance(loaded.lights[0].transform.rotationDegrees, sun.transform.rotationDegrees) == 0 &&
              math::distance(loaded.lights[2].color, sun.color) == 0, "Mixed lighting round-trip");
        lit.geometry.clear();
        lit.models.clear();
        writeLevel(path, lit, SaveMode::Replace);
        check(readLevel(path).lights.at(0).transform.position.z == 3, "Lights-only round-trip");
        lit.lights = {sun, sun, sun};
        expectError([&] { writeLevel(path, lit, SaveMode::Replace); });
        for (auto text : {"4", "1\\nambient 0 0 0 0 0 0 0 256 0 1",
                          "1\\ndirectional 0 0 0 0 0 0 1 1 1 -1",
                          "2\\nambient 0 0 0 0 0 0 1 1 1 1\\nambient 0 0 0 0 0 0 1 1 1 1"}) {
            std::ofstream(path) << "TYKAL_LEVEL 7\\neditor_camera 0 0 0 0 0\\nmodels 0\\ngeometry 0\\nlights " << text;
            expectError([&] { readLevel(path); });
        }
    }
    for (const char* record : {"6 0 0 0 1 1 32 16", "2 0 0 0 1 1 2 4", "3 0 0 0 1 1 32 999", "0 1"}) {
        std::ofstream(path) << "TYKAL_LEVEL 5\neditor_camera 0 0 0 0 0\nmodels 0\ngeometry 1\nprimitive " << record;
        expectError([&] { readLevel(path); });
    }
    for (const auto* body : {"model \"../escape.glb\" 1 2 3", "model \"a.txt\" 0 0 0",
                             "model \"a.glb\" 1 2", "invalid"}) {
        std::ofstream(path) << "TYKAL_LEVEL 2\neditor_camera 0 0 0 0 0\nmodels 1\n" << body;
        expectError([&] { readLevel(path); });
    }
    std::ofstream(path) << "TYKAL_LEVEL 3\neditor_camera 1 2 3 0 0\nmodels 1\nmodel \"a.glb\" 0 0 0 1 2 3 1 1";
    expectError([&] { readLevel(path); });
    for (const auto* text : {"", "TYKAL_LEVEL 2\neditor_camera 1 2 3 0 0",
                             "TYKAL_LEVEL 1\neditor_camera 1 2",
                             "TYKAL_LEVEL 1\neditor_camera 0 0 0 0 4",
                             "TYKAL_LEVEL 1\neditor_camera 0 0 0 0 0\nunknown"}) {
        std::ofstream(path) << text;
        expectError([&] { readLevel(path); });
    }
}
}

int main()
{
    const auto root = fs::temp_directory_path() / ("tykal-test-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directory(root)) return 1;
    try {
        test(root);
        fs::remove_all(root);
        std::cout << "Level tests passed.\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        fs::remove_all(root);
        return 1;
    }
}
