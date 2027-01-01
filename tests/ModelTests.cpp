#include "common/AssetFolders.h"
#include "editor/Lighting.h"
#include "editor/EditMode.h"
#include "editor/Gizmo.h"
#include "editor/Framing.h"
#include "editor/Selection.h"
#include "editor/Scene.h"
#include "editor/Rasterizer.h"
#include "editor/ModelFiles.h"
#include <iterator>
#include "editor/ModelThumbnail.h"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;

void check(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

void writeTriangle(const fs::path& path, bool mirrored = false)
{
    std::string json = R"({
        "asset":{"version":"2.0"},
        "buffers":[{"byteLength":36}],
        "bufferViews":[{"buffer":0,"byteLength":36}],
        "accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3",
                      "min":[0,0,0],"max":[1,1,0]}],
        "meshes":[{"primitives":[{"attributes":{"POSITION":0}}]}],
        "nodes":[{"children":[1],"translation":[0,2,0]},{"mesh":0,"translation":[1,0,3]}],
        "scenes":[{"nodes":[0]}],"scene":0
    })";
    if (mirrored) json.insert(json.find(R"("children")"), R"("scale":[-1,1,1],)");
    while (json.size() % 4) json += ' ';
    const auto size = static_cast<uint32_t>(json.size());
    const uint32_t header[] = {0x46546c67, 2, 28 + size + 36, size, 0x4e4f534a};
    const uint32_t bin[] = {36, 0x004e4942};
    const float vertices[] = {0,0,0, 1,0,0, 0,1,0};
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(header), sizeof(header));
    out << json;
    out.write(reinterpret_cast<const char*>(bin), sizeof(bin));
    out.write(reinterpret_cast<const char*>(vertices), sizeof(vertices));
}

void expectFailure(const fs::path& path, const fs::path& folder)
{
    try {
        tykal::importModel(path, folder);
    } catch (const std::runtime_error&) {
        return;
    }
    throw std::runtime_error("Unexpected import success");
}

void testAssetMove(const fs::path& assets)
{
    const auto models = assets / "models";
    const auto levels = assets / "levels";
    const fs::path from = "Room.glb";
    const auto to = fs::u8path(u8"Props/Big \u6c34/Room.glb");
    fs::create_directories(models / to.parent_path());
    fs::create_directories(levels / "Extra");
    writeTriangle(models / from);
    const auto a = levels / "First.lvl";
    const auto b = levels / "Extra/Second.lvl";
    const auto read = [](const fs::path& path) {
        std::ifstream input(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
    };
    const std::string legacy = "TYKAL_LEVEL 2\r\neditor_camera 0.000 0 0 0 0\r\nmodels 2\r\n"
                               "model \"Room.glb\" 1 2 3\r\nmodel \"Other/Room.glb\" 7 8 9\r\n";
    std::ofstream(a, std::ios::binary) << legacy;
    tykal::Level saved{};
    saved.models = {{from, {1, 2, 3}}, {from, {4, 5, 6}}};
    saved.lights.emplace_back();
    tykal::writeLevel(b, saved, tykal::SaveMode::Create);
    const auto original = read(b);
    const auto glb = read(models / from);
    const auto expectRefusal = [&](const fs::path& destination) {
        bool failed = false;
        try { editor::moveModelFile(assets, from, destination); }
        catch (const std::exception&) { failed = true; }
        check(failed && read(a) == legacy && read(b) == original && read(models / from) == glb,
              "Rejected move changed saved data");
    };
    expectRefusal("../Room.glb");
    std::ofstream(models / to) << "Existing";
    expectRefusal(to);
    check(read(models / to) == "Existing", "Overwrote destination");
    fs::remove(models / to);
    std::ofstream(levels / "Bad.lvl") << "Bad level";
    expectRefusal(to);
    fs::remove(levels / "Bad.lvl");

    editor::Scene live;
    live.add(models / from, {9, 8, 7}, models);
    live.markSaved();
    live.add(models / from, {}, models);
    live.undo();
    editor::moveModelFile(assets, from, to);
    live.moveModel(from, to);
    check(!fs::exists(models / from) && read(models / to) == glb, "GLB not moved intact");
    const auto updated = tykal::readLevel(b);
    check(updated.models[0].filename == to && updated.models[1].filename == to &&
          updated.models[0].position.x == 1 && updated.lights.size() == 1, "Saved placements changed");
    check(!live.changed() && live.mesh(to) && !live.mesh(from) && live.instances()[0].position.x == 9,
          "Move disrupted live scene");
    live.redo();
    check(live.instances()[1].filename == to && live.changed(), "Redo lost model path");
    auto expected = legacy;
    expected.replace(expected.find("Room.glb"), 8, to.generic_u8string());
    check(read(a) == expected, "Legacy level changed outside the matching path");
    editor::moveModelFile(assets, to, from);
    check(read(a) == legacy && read(b) == original, "Move back to root");
    live.forgetModel(to);
    live.undo();
    live.redo();
    check(!live.mesh(to) && live.instances().size() == 2, "Undo resurrected deleted mesh");
    check(live.erase(0), "Could not remove missing placement");
}

void testDeleteAndFill(const fs::path& root)
{
    using namespace editor;
    using namespace tykal::math;
    Scene scene;
    EditMode edit;
    const auto reset = [&](tykal::Shape shape, Component type) {
        scene.load(root, {}, {{shape}});
        check(edit.enter(scene, {0}), "Enter mesh edit");
        edit.setKind(type);
    };
    const auto replay = [&](bool forward) {
        const auto* step = scene.topologyHistory(!forward);
        check(step != nullptr, "Missing topology operation");
        if (forward) scene.redo();
        else scene.undo();
        edit.restore(scene, *step, forward);
    };
    reset(tykal::Shape::Cube, Component::Face);
    edit.select(5, false);
    check(edit.deleteSelected(scene) && edit.faces.size() == 5 && edit.edges.size() == 12 &&
          edit.vertices.size() == 8, "Deleting cube top removed boundary");
    edit.setKind(Component::Vertex);
    for (int id : {4, 6, 7, 5}) edit.select(id, true);
    check(!edit.fillFace(scene) && edit.kind == Component::Face && edit.faces.size() == 6 &&
          edit.faces[edit.selection.active()].size() == 4, "Fill unordered corners of cube");
    check(distance(Transform({}, edit.pivot(scene)->rotationDegrees, {1, 1, 1}).y, axisY) < 1e-9,
          "Filled face normal");
    replay(false);
    check(edit.kind == Component::Vertex && edit.selection.indices().size() == 4 &&
          edit.faces.size() == 5, "Restore vertex selection");
    replay(false);
    check(edit.kind == Component::Face && edit.selection.active() == 5 && !scene.changed(),
          "Restore deleted face and clean save point");
    replay(true);
    replay(true);
    check(edit.kind == Component::Face && edit.faces.size() == 6, "Redo fill");
    edit.setKind(Component::Vertex);
    for (int id : {4, 5, 6, 7}) edit.select(id, true);
    check(edit.fillFace(scene) && edit.faces.size() == 6, "Reject duplicate face");
    edit.select(0, false);
    check(edit.deleteSelected(scene) && edit.faces.size() == 3 && edit.vertices.size() == 7 &&
          edit.edges.size() == 9, "Delete vertex and incident faces and edges");
    replay(false);
    check(edit.kind == Component::Vertex && edit.selection.active() == 0, "Undo vertex removal");
    edit.setKind(Component::Edge);
    edit.select(0, false);
    check(edit.deleteSelected(scene) && edit.faces.size() == 4 && edit.edges.size() == 11 &&
          edit.vertices.size() == 8, "Delete edge and incident faces");

    reset(tykal::Shape::Plane, Component::Face);
    edit.select(0, false);
    check(edit.deleteSelected(scene) && edit.faces.empty() && edit.edges.size() == 4, "Loose plane edges");
    const auto save = [&](const char* filename) {
        tykal::Level level{};
        level.geometry.push_back(scene.geometry().front().primitive);
        const auto file = root / filename;
        tykal::writeLevel(file, level, tykal::SaveMode::Create);
        auto loaded = tykal::readLevel(file);
        scene.load(root, {}, loaded.geometry);
        check(edit.enter(scene, {0}), "Reload edited mesh");
    };
    save("Wire.lvl");
    check(edit.edges.size() == 4 && edit.faces.empty(), "Loose edge round trip");
    edit.setKind(Component::Edge);
    for (int id : {2, 0, 3, 1}) edit.select(id, true);
    check(!edit.fillFace(scene) && edit.faces.size() == 1 && edit.edges.size() == 4 &&
          scene.meshState(0).custom->looseEdges.empty(), "Fill closed edge loop");
    replay(false);
    edit.select(0, false);
    edit.select(1, true);
    check(!edit.fillFace(scene) && edit.faces.front().size() == 3 && edit.edges.size() == 5,
          "Close an open two-edge chain");
    replay(false);
    edit.select(0, false);
    edit.select(3, true);
    check(!edit.fillFace(scene) && edit.faces.front().size() == 4, "Bridge opposite edges");
    edit.setKind(Component::Vertex);
    for (int i = 0; i < 4; ++i) edit.select(i, true);
    check(edit.deleteSelected(scene) && edit.vertices.empty(), "Delete all vertices");
    replay(false);
    check(edit.vertices.size() == 4, "Undo empty mesh");
    replay(true);
    save("Empty.lvl");
    check(edit.vertices.empty() && edit.faces.empty(), "Reload empty mesh");

    auto custom = std::make_shared<tykal::Surface>();
    custom->positions = {{0,0,0},{2,0,0},{2,2,0},{1,0.6,0},{0,2,0}};
    tykal::Primitive polygon;
    polygon.custom = custom;
    scene.load(root, {}, {polygon});
    edit.enter(scene, {0});
    for (int id : {0, 2, 1, 4}) edit.select(id, true);
    check(edit.fillFace(scene) && !scene.changed(), "Reject crossed outline without history");
    edit.select(-1, false);
    for (int id : {0, 1, 2, 3, 4}) edit.select(id, true);
    check(!edit.fillFace(scene) && edit.faces.size() == 1 && edit.edges.size() == 5 &&
          scene.meshState(0).custom->triangles.size() == 3, "Concave polygon fill");
    save("Concave.lvl");
    check(edit.faces.size() == 1 && edit.edges.size() == 5, "Preserve polygon grouping");

    writeTriangle(root / "Fill.glb");
    scene.load(root, {{"Fill.glb", {}}, {"Fill.glb", {}}}, {{tykal::Shape::Plane}});
    edit.enter(scene, {0, 2});
    for (int id : {0, 1, 3}) edit.select(id, true);
    check(edit.fillFace(scene) && !scene.changed(), "Reject cross-object fill");
    edit.setKind(Component::Face);
    edit.select(0, false);
    edit.select(1, true);
    check(edit.deleteSelected(scene) && edit.faces.empty() && !scene.meshState(1).custom,
          "Multi-object delete modified an unselected instance");
    replay(false);
    check(edit.faces.size() == 2 && edit.selection.multiple(), "Multi-object deletion undo");
}

void testExtrusion(const fs::path& root)
{
    using namespace editor;
    using namespace tykal::math;
    Scene scene;
    const auto view = Camera({3, 3, 6}, -0.46, -0.42).projection(800, 600);
    scene.createGeometry({tykal::Shape::Cube, {0, -0.5, 0}});
    scene.markSaved();
    EditMode edit;
    check(edit.enter(scene, {0}), "Enter edit mode");
    edit.setKind(Component::Face);
    const Vec3 expected[] = {-axisY, axisZ, axisX, -axisZ, -axisX, axisY};
    for (int i = 0; i < 6; ++i) {
        edit.select(i, false);
        const auto angles = edit.pivot(scene)->rotationDegrees;
        check(distance(Transform({}, angles, {1, 1, 1}).y, expected[i]) < 1e-9, "Cube face orientation");
    }
    edit.select(5, false);
    const auto drag = [&](bool accept, bool local, double distance) {
        const auto pivot = *edit.pivot(scene);
        const Gizmo handles(view, pivot.position, 1, GizmoMode::Translate, pivot.rotationDegrees,
                            {false, local});
        check(handles.handles[1].length > 0, "Missing translation handle");
        GizmoDrag gesture{handles, handles.center, pivot, 1};
        check(edit.extrude(scene), "Start extrusion");
        edit.update(scene, gesture, handles.center + handles.handles[1].direction * distance);
        edit.finish(scene, accept);
    };
    drag(false, true, 30);
    drag(true, true, 0);
    check(!scene.changed() && !scene.meshState(0).custom && edit.faces.size() == 6 &&
          edit.selection.active() == 5, "Cancel or zero distance left extrusion behind");
    const auto top = edit.pivot(scene)->position;
    drag(true, true, 35);
    check(edit.vertices.size() == 12 && edit.faces.size() == 10 && edit.edges.size() == 20 &&
          edit.pivot(scene)->position.y > top.y && edit.selection.active() == 5, "Extruded cube cap");
    const auto redo = [&](bool forward) {
        const auto* step = scene.topologyHistory(!forward);
        check(step != nullptr, "Missing topology history");
        if (forward) scene.redo();
        else scene.undo();
        edit.restore(scene, *step, forward);
    };
    redo(false);
    check(!scene.changed() && edit.faces.size() == 6, "Undo extrusion in one step");
    redo(true);
    drag(true, true, 25);
    check(edit.faces.size() == 14 && edit.vertices.size() == 16, "Repeated extrusion");
    redo(false);
    redo(false);
    edit.select(1, true);
    drag(true, false, 25);
    check(edit.faces.size() == 12 && edit.vertices.size() == 14 && edit.selection.multiple(),
          "Adjacent faces must have six perimeter walls");
    redo(false);

    auto pose = *scene.pose(0);
    pose.scale = {-1.4, 0.8, 1.9};
    pose.shear = {0.23, -0.3, 0.4};
    pose.rotationDegrees = {13, -20, 24};
    scene.setTransform(0, pose);
    edit.enter(scene, {0});
    edit.setKind(Component::Face);
    edit.select(5, false);
    edit.select(1, true);
    const auto pivot = *edit.pivot(scene);
    const Vec3 normal = Transform({}, pivot.rotationDegrees, {1, 1, 1}).y;
    const Transform basis({}, pose.rotationDegrees, pose.scale, pose.shear);
    check(std::abs(dot(basis.x, normal)) < 1e-9 && std::abs(dot(basis.y, normal)) < 1e-9 &&
          dot(normal, basis.z) > 0, "Active face normal on mirrored and sheared object");
    drag(true, true, 32);
    const auto motion = edit.pivot(scene)->position - pivot.position;
    check(length(cross(motion, normal)) < 1e-9 && dot(motion, normal) > 0, "Local extrusion direction");

    scene.load(root, {}, {{tykal::Shape::Plane}});
    edit.enter(scene, {0});
    edit.setKind(Component::Edge);
    edit.select(0, false);
    edit.select(1, true);
    drag(true, false, 25);
    check(edit.vertices.size() == 7 && edit.faces.size() == 3 && edit.selection.multiple(),
          "Two adjacent edge extrusions should share one corner");
    drag(true, false, 20);
    check(edit.vertices.size() == 10 && edit.faces.size() == 5, "New rim edges selected");
    const auto plane = scene.geometry()[0].primitive;
    const auto file = root / "Extruded.glb";
    writeTriangle(file);
    scene.load(root, {{file.filename(), {-1, -2, -3}}, {file.filename(), {}}}, {plane});
    edit.enter(scene, {0});
    edit.setKind(Component::Face);
    edit.select(0, false);
    drag(true, true, 22);
    check(edit.faces.size() == 4 && !scene.instances()[1].custom, "Independent GLB extrusion");
    tykal::Level level{};
    level.models = scene.instances();
    level.geometry.push_back(plane);
    const auto path = root / "Extrusion.lvl";
    tykal::writeLevel(path, level, tykal::SaveMode::Create);
    const auto loaded = tykal::readLevel(path);
    scene.load(root, loaded.models, loaded.geometry);
    check(edit.enter(scene, {0, 2}) && edit.faces.size() == 9 && edit.vertices.size() == 16 &&
          !scene.instances()[1].custom && scene.edits(0).size() == 3, "Custom topology round trip");
    edit.setKind(Component::Face);
    edit.select(0, false);
    edit.select(4, true);
    drag(true, false, 18);
    check(edit.faces.size() == 16 && edit.selection.multiple(), "Extrude GLB and plane together");
    redo(false);
    check(edit.faces.size() == 9 && edit.selection.multiple(), "Restore mixed extrusion selection");
    auto bad = std::make_shared<tykal::Surface>(*plane.custom);
    bad->triangles.front()[0] = 999;
    level.geometry[0].custom = bad;
    bool rejected = false;
    try { tykal::writeLevel(path, level, tykal::SaveMode::Replace); }
    catch (const std::runtime_error&) { rejected = true; }
    check(rejected, "Invalid topology was accepted");
}

void testComponents(const fs::path& root)
{
    using namespace editor;
    using namespace tykal::math;
    const auto file = root / "Instance.glb";
    writeTriangle(file);
    Scene scene;
    scene.add(file, {}, root);
    scene.add(file, {}, root);
    const auto cube = scene.createGeometry({tykal::Shape::Cube, {0, -0.5, 0}});
    auto pose = *scene.pose(cube);
    pose.rotationDegrees = {12, 27, -5};
    pose.scale = {1, 2, -1};
    pose.shear = {0.2, 0.1, 0};
    scene.setTransform(cube, pose);
    scene.markSaved();
    EditMode edit;
    check(edit.enter(scene, {cube}) && edit.faces.size() == 6 && edit.edges.size() == 12 &&
          edit.vertices.size() == 8, "Cube edit topology");
    const auto view = Camera({0, 1, 10}, 0, -0.1).projection(800, 600);
    const auto gesture = [&](GizmoMode mode, int axis, bool accept) {
        const auto pivot = *edit.pivot(scene);
        const Gizmo handles(view, pivot.position, 1, mode, pivot.rotationDegrees);
        check(handles.depth > 0, "Test pivot must be on screen");
        const Vec2 start = mode == GizmoMode::Rotate ? handles.center + handles.rings[axis].point(0) : handles.center;
        GizmoDrag drag{handles, start, pivot, axis};
        edit.begin(scene);
        const auto end = mode == GizmoMode::Rotate ? handles.center + handles.rings[axis].point(24) :
                         axis == 3 ? start + Vec2{100, 0} : start + handles.handles[axis].direction * 40;
        edit.update(scene, drag, end);
        edit.finish(scene, accept);
    };
    edit.select(0, false);
    const auto before = edit.world(scene, 0);
    gesture(GizmoMode::Translate, 0, false);
    check(!scene.changed() && scene.edits(cube).empty(), "Cancel vertex move");
    gesture(GizmoMode::Translate, 0, true);
    const auto delta = edit.world(scene, 0) - before;
    check(std::abs(delta.x) > 0.01 && std::abs(delta.y) + std::abs(delta.z) < 1e-9 &&
          scene.edits(cube).size() == 1, "Translate in world coordinates under shear");
    scene.undo();
    check(!scene.changed() && scene.edits(cube).empty(), "Undo vertex edit");
    edit.setKind(Component::Edge);
    edit.select(0, false);
    const auto side = edit.edges[0];
    const auto lengthBefore = distance(edit.world(scene, side.a), edit.world(scene, side.b));
    gesture(GizmoMode::Scale, 3, true);
    check(scene.edits(cube).size() == 2 &&
          std::abs(distance(edit.world(scene, side.a), edit.world(scene, side.b)) - 2 * lengthBefore) < 1e-9,
          "Scale edge from midpoint");
    scene.undo();
    edit.setKind(Component::Face);
    edit.select(5, false);
    const auto centre = edit.pivot(scene)->position;
    gesture(GizmoMode::Rotate, 1, true);
    check(scene.edits(cube).size() == 4 && distance(centre, edit.pivot(scene)->position) < 1e-9, "Rotate quad");
    scene.undo();
    scene.redo();
    check(scene.edits(cube).size() == 4, "Redo face edit");
    check(edit.enter(scene, {0, cube}), "Mixed edit");
    edit.select(0, false);
    edit.select(3, true);
    gesture(GizmoMode::Translate, 0, true);
    check(scene.edits(0).size() == 1 && scene.edits(1).empty() && scene.edits(cube).size() == 5,
          "Placement independence and mixed selection");
    scene.undo();
    check(scene.edits(0).empty() && scene.edits(cube).size() == 4, "Single undo for mixed components");
    scene.redo();
    tykal::Level level{};
    level.models = scene.instances();
    level.geometry.push_back(scene.geometry().front().primitive);
    const auto path = root / "Component.lvl";
    tykal::writeLevel(path, level, tykal::SaveMode::Create);
    const auto loaded = tykal::readLevel(path);
    scene.load(root, loaded.models, loaded.geometry);
    check(scene.edits(cube).size() == 5 && scene.edits(0).size() == 1 && scene.edits(1).empty() &&
          scene.mesh(file.filename()) && distance(scene.edits(0).at(0), level.models[0].edits.at(0)) == 0,
          "Round-trip model and primitive edits");
    level.geometry[0].edits[8] = {};
    try { tykal::writeLevel(path, level, tykal::SaveMode::Replace); }
    catch (const std::runtime_error&) { return; }
    throw std::runtime_error("Accepted invalid cube vertex");
}

void test(const fs::path& root)
{
    const auto folder = root / "models";
    const auto source = root / "Test Room.GLB";
    check(tykal::listModels(folder).empty(), "Missing directory");
    writeTriangle(source);
    const auto target = tykal::importModel(source, folder);
    check(fs::file_size(source) == fs::file_size(target), "Copy size");
    expectFailure(source, folder);
    fs::remove(source);
    check(tykal::importModel(target, folder) == target, "Existing asset");
    std::ofstream(folder / "ignore.txt") << "Other file";
    std::ofstream(root / "broken.glb") << "Invalid GLB";
    expectFailure(root / "broken.glb", folder);
    const auto models = tykal::listModels(folder);
    check(models.size() == 1 && models.front() == target, "Rescan after import");
    {
        for (const auto* tab : {"models", "textures", "particles"}) {
            const auto directory = root / tab;
            auto parent = tykal::createAssetFolder(directory, {}, "Rooms");
            auto nested = tykal::createAssetFolder(directory, parent, fs::u8path(u8"Hall \u6c34"));
            check(fs::is_directory(directory / nested) && tykal::assetFolders(directory, parent).at(0) == nested,
                  "Folder tree does not match disk");
            bool rejected = false;
            try { tykal::createAssetFolder(directory, {}, parent); }
            catch (const std::runtime_error&) { rejected = true; }
            check(rejected && fs::is_directory(directory / nested), "Duplicate folder");
        }
        for (auto name : {"", ".", "..", "../escape", "X/Y", "X\\Y", "D:", "NUL", "COM1.txt", "x.", "x "})
            check(!tykal::validAssetName(name), "Invalid Windows folder accepted");
        const auto room = tykal::assetFolders(folder, "Rooms").at(0);
        const auto nestedFile = tykal::importModel(target, folder / room);
        check(tykal::listModels(folder / room).at(0) == nestedFile &&
              tykal::listModels(folder).size() == 1, "Thumbnails should be scoped to the current folder");
        editor::Scene nestedScene;
        nestedScene.add(target, {}, folder);
        nestedScene.add(nestedFile, {}, folder);
        nestedScene.load(folder, nestedScene.instances());
        const auto key = room / target.filename();
        check(nestedScene.mesh(key) && nestedScene.mesh(target.filename()) &&
              nestedScene.mesh(key) != nestedScene.mesh(target.filename()), "Models with identical basenames merged");
        std::error_code ec;
        fs::create_directory_symlink(root / "textures", folder / "Link", ec);
        if (!ec) {
            check(tykal::assetFolders(folder, {}).size() == 1, "Linked folder visible");
            bool blocked = false;
            try { tykal::createAssetFolder(folder, "Link", "Forbidden"); }
            catch (const std::runtime_error&) { blocked = true; }
            check(blocked && !fs::exists(root / "textures/Forbidden"), "Followed folder link");
            fs::remove(folder / "Link");
        }
    }
    editor::Scene scene;
    scene.add(target, {}, folder);
    scene.add(target, {1, 2, 3}, folder);
    check(scene.instances().size() == 2 && scene.mesh(target.filename()), "Repeated drops");
    auto changed = scene.instances()[0];
    check(!scene.setTransform(0, changed), "Unchanged placement marked dirty");
    changed.position.x = -7;
    changed.rotationDegrees.y = 90;
    changed.scale.z = 0.5;
    check(scene.setTransform(0, changed) && scene.instances()[0].rotationDegrees.y == 90 &&
          scene.instances()[1].rotationDegrees.y == 0 && scene.instances()[1].scale.z == 1,
          "Transform changed another placement");
    auto instances = scene.instances();
    instances.push_back({"missing.glb", {}});
    scene.load(folder, instances);
    check(scene.instances().size() == 3 && scene.mesh(target.filename()) && !scene.mesh("missing.glb"),
          "Unresolved instance lost");
    {
        using namespace editor;
        Camera start;
        check(!frameSelection(scene, {}, start, 640, 480) &&
              !frameSelection(scene, {2}, start, 640, 480) &&
              !frameSelection(scene, {0}, start, 0, 480), "Empty or unavailable target");
        Scene mixed;
        auto instance = instances[0];
        instance.position = {21, 17, 32};
        instance.rotationDegrees = {12, 53, 90};
        instance.shear = {0.5, -0.125, 0.75};
        instance.scale = {-4, 3, 1.5};
        mixed.load(folder, {instance}, {{tykal::Shape::Sphere, {14, 8, 18}, 2}});
        const tykal::math::Transform transform(instance.position, instance.rotationDegrees,
                                                instance.scale, instance.shear);
        for (int width : {240, 1280}) {
            for (const auto& group : {std::vector<int>{0}, std::vector<int>{1}, std::vector<int>{0, 1}}) {
                const auto goal = frameSelection(mixed, group, start, width, 600);
                check(goal && goal->yawRadians() == start.yawRadians() &&
                      goal->pitchRadians() == start.pitchRadians(), "Framing changed direction");
                const auto view = goal->projection(width, 600);
                double extent = 0;
                const auto verify = [&](Vec3 point) {
                    const auto v = view.toView(point);
                    check(v.z >= Projection::nearPlane, "Target behind near plane");
                    const auto screen = view.screen(v);
                    extent = std::max({extent, std::abs(screen.x / view.centerX - 1),
                                      std::abs(screen.y / view.centerY - 1)});
                };
                if (group.front() == 0) {
                    for (auto v : mixed.mesh(instance.filename)->positions) verify(transform.point(v));
                }
                if (group.back() == 1) {
                    for (auto v : mixed.geometry()[0].surface.positions) verify(v + mixed.pose(1)->position);
                }
                check(std::abs(extent - 0.8) < 1e-8, "Incorrect framing margin");
                const auto midpoint = zoomStep(start, *goal, 0.175);
                check(zoomStep(start, *goal, 0).sameView(start) && zoomStep(start, *goal, 0.4).sameView(*goal) &&
                      tykal::math::distance(midpoint.position(), (start.position() + goal->position()) * 0.5) < 1e-9,
                      "Zoom interpolation");
            }
        }
        mixed.load(folder, {}, {{tykal::Shape::Plane}});
        const auto floorView = frameSelection(mixed, {0}, Camera({0, 2, 3}, 0, 0), 800, 600);
        check(floorView && floorView->pitchRadians() < 0 && !mixed.changed(), "Edge-on floor");
    }
    check(!scene.erase(-1) && !scene.erase(3), "Invalid selection deleted an instance");
    check(scene.erase(0) && scene.instances().size() == 2 && scene.instances()[0].position.x == 1 &&
          scene.mesh(target.filename()), "Deleting one placement affected its sibling");
    check(scene.erase(1) && scene.erase(0) && !scene.mesh(target.filename()) &&
          fs::exists(target), "Removing placements must preserve the source file");
    scene.add(target, {}, folder);
    scene.load(folder, {});
    check(scene.instances().empty() && !scene.mesh(target.filename()), "Stale scene after reload");

    check(!scene.canUndo() && !scene.changed(), "Load did not clear history");
    scene.add(target, {}, folder);
    check(scene.changed() && scene.canUndo(), "Addition not recorded");
    scene.undo();
    check(scene.instances().empty() && !scene.changed(), "Undo placement");
    check(scene.redo() == 0 && scene.mesh(target.filename()), "Redo placement");
    scene.markSaved();
    auto stretched = scene.instances()[0];
    stretched.shear.x = 0.375;
    scene.beginDrag(0);
    scene.setTransform(0, stretched);
    scene.endDrag(true);
    scene.undo();
    check(!scene.changed() && scene.instances()[0].shear.x == 0, "Undo world stretch");
    scene.redo();
    check(scene.instances()[0].shear.x == 0.375, "Redo world stretch");
    scene.undo();
    auto rotated = scene.instances()[0];
    rotated.rotationDegrees.z = 27;
    scene.beginDrag(0);
    scene.setTransform(0, rotated);
    scene.endDrag(true);
    check(scene.changed() && scene.instances()[0].rotationDegrees.z == 27, "Rotation drag");
    scene.undo();
    check(!scene.changed() && scene.instances()[0].rotationDegrees.z == 0, "Undo rotation");
    scene.redo();
    auto resized = scene.instances()[0];
    resized.scale.y = 0.25;
    scene.beginDrag(0);
    scene.setTransform(0, resized);
    scene.endDrag(false);
    check(scene.instances()[0].scale.y == 1, "Cancel scale");
    scene.beginDrag(0);
    scene.setTransform(0, resized);
    scene.endDrag(true);
    scene.undo();
    check(scene.instances()[0].scale.y == 1 && scene.instances()[0].rotationDegrees.z == 27, "Undo scale");
    scene.redo();
    check(scene.instances()[0].scale.y == 0.25, "Redo scale");
    scene.undo();
    scene.undo();
    auto update = scene.instances()[0];
    scene.beginDrag(0);
    for (int step = 1; step <= 50; ++step) {
        update.position.x = step;
        scene.setTransform(0, update);
    }
    scene.endDrag(true);
    check(scene.undo() == 0 && scene.instances()[0].position.x == 0 && !scene.changed(),
          "Whole drag should undo in one step");
    scene.beginDrag(0);
    scene.setTransform(0, update);
    scene.endDrag(false);
    check(!scene.changed() && scene.canRedo() && scene.instances()[0].position.x == 0,
          "Cancelled drag affected history");
    scene.redo();
    check(scene.instances()[0].position.x == 50 && scene.changed(), "Redo drag");
    update.rotationDegrees.y = 45;
    update.scale.z = 2;
    scene.setTransform(0, update);
    scene.markSaved();
    scene.undo();
    check(scene.instances()[0].scale.z == 1 && scene.changed(), "Undo properties");
    scene.redo();
    check(scene.instances()[0].rotationDegrees.y == 45 && !scene.changed(), "Saved redo state");
    scene.undo();
    scene.erase(0);
    check(!scene.canRedo() && scene.changed(), "Branch retained stale save point or redo");
    check(scene.undo() == 0 && scene.mesh(target.filename()) && scene.instances()[0].position.x == 50,
          "Undo last deletion");
    scene.redo();
    check(scene.instances().empty(), "Redo deletion");
    scene.load(folder, instances);
    scene.erase(1);
    scene.undo();
    check(scene.instances()[1].position.y == 2 && scene.instances()[2].filename == "missing.glb",
          "Deletion changed row order");
    scene.erase(2);
    scene.undo();
    check(!scene.mesh("missing.glb") && scene.instances().size() == 3, "Missing asset history");

    instances[0].shear.x = 0.125;
    scene.load(folder, instances);
    const auto* originalMesh = scene.mesh(target.filename());
    const int copy = scene.beginDrag(0, true);
    check(copy == 3 && scene.instances().size() == 4, "Duplicate should append a placement");
    auto movedCopy = scene.instances()[copy];
    check(movedCopy.filename == target.filename() && movedCopy.rotationDegrees.y == 90 &&
          movedCopy.scale.z == 0.5 && movedCopy.shear.x == 0.125, "Duplicate lost the original transform");
    movedCopy.position.x = 8;
    scene.setTransform(copy, movedCopy);
    movedCopy.position.x = 12;
    scene.setTransform(copy, movedCopy);
    check(scene.endDrag(true) == copy && scene.instances()[0].position.x == -7 &&
          scene.instances()[copy].position.x == 12 && scene.changed(), "Duplicate moved the original");
    check(scene.undo() == 0 && !scene.changed() && !scene.canUndo() && scene.instances().size() == 3,
          "Undo should remove the copy and reselect the original");
    scene.beginDrag(0, true);
    scene.setTransform(copy, movedCopy);
    check(scene.endDrag(false) == 0 && scene.instances().size() == 3 && !scene.changed() && scene.canRedo(),
          "Cancelled duplication affected history");
    scene.beginDrag(0, true);
    check(scene.endDrag(true) == 0 && scene.instances().size() == 3 && !scene.changed(),
          "Shift-click created a duplicate without movement");
    scene.beginDrag(0, true);
    scene.setTransform(copy, movedCopy);
    scene.setTransform(copy, instances[0]);
    check(scene.endDrag(true) == 0 && scene.instances().size() == 3 && scene.canRedo(),
          "Returning to the starting position left a duplicate");
    check(scene.redo() == copy && scene.instances()[copy].position.x == 12 &&
          scene.mesh(target.filename()) == originalMesh, "Redo should restore the final copy and reuse its mesh");

    scene.load(folder, {instances[0]});
    tykal::Primitive cylinder{tykal::Shape::Cylinder};
    check(scene.createGeometry(cylinder) == 1 && scene.changed(), "Create alongside GLB");
    cylinder.segments = 6;
    check(scene.refineGeometry(1, cylinder) && scene.geometry()[0].surface.triangles.size() == 24,
          "Segment edit did not rebuild the surface");
    check(scene.undo() == -1 && !scene.changed() && scene.geometry().empty() && !scene.canUndo(),
          "Creation and initial edits must undo together");
    check(scene.redo() == 1 && scene.geometry()[0].primitive.segments == 6, "Redo lost initial parameters");
    scene.markSaved();
    cylinder.height = 3;
    check(scene.refineGeometry(1, cylinder) && scene.changed(), "Adjustment after saving");
    check(scene.undo() == 1 && !scene.changed() && scene.geometry()[0].primitive.height == 1,
          "Refinement overwrote the saved state");
    check(scene.erase(0) && scene.geometry().size() == 1 && !scene.canRedo(), "Model deletion affected geometry");
    check(scene.erase(0) && scene.geometry().empty(), "Geometry deletion after model count changed");
    check(scene.undo() == 0 && scene.undo() == 0 && !scene.changed() && scene.geometry().size() == 1,
          "Mixed scene undo");
    scene.load(folder, {}, {cylinder});
    check(scene.geometry()[0].surface.triangles.size() == 24 && !scene.canUndo(), "Load geometry only");
    scene.load(folder, {});
    check(scene.geometry().empty(), "Stale geometry after load");

    {
        using namespace editor;
        using namespace tykal::math;
        Scene group;
        group.load(folder, {{target.filename(), {-1, 0, 0}}}, {{tykal::Shape::Cube, {1, -0.5, 0}}});
        const std::vector<int> ids{1, 0};
        const auto pivot = *group.pivot(ids);
        check(length(pivot.position) == 0, "Mixed selection centre");
        const auto view = Camera{}.projection(800, 600);
        const Gizmo turn(view, pivot.position, 1, GizmoMode::Rotate);
        GizmoDrag rotate{turn, turn.center + turn.rings[1].point(0), pivot, 1};
        group.beginDrag(ids, false);
        group.updateDrag(rotate, turn.center + turn.rings[1].point(12));
        group.updateDrag(rotate, turn.center + turn.rings[1].point(24));
        group.endDrag(true);
        check(distance(group.pose(0)->position, {0, 0, 1}) < 1e-9 &&
              distance(group.pose(1)->position, {0, 0, -1}) < 1e-9, "Group orbit");
        for (int i : ids) {
            const Transform basis({}, group.pose(i)->rotationDegrees, {1, 1, 1});
            check(distance(basis.x, {0, 0, -1}) < 1e-9, "Group orientation");
        }
        group.undo();
        check(!group.changed() && !group.canUndo() && group.restoredSelection() == ids,
              "Group should undo as one action");
        group.redo();
        const auto rotatedPivot = *group.pivot(ids);
        const Gizmo local(view, {}, 1, GizmoMode::Scale, rotatedPivot.rotationDegrees, {false, true});
        GizmoDrag stretchDrag{local, local.center, rotatedPivot, 0};
        group.beginDrag(ids, false);
        group.updateDrag(stretchDrag, local.center + local.handles[0].direction * 100);
        check(distance(group.pose(1)->position, {0, 0, -2}) < 1e-9 &&
              std::abs(group.pose(0)->scale.x - 2) < 1e-9, "Local group stretch");
        group.endDrag(false);
        check(distance(group.pose(1)->position, {0, 0, -1}) < 1e-9, "Group cancel");
        group.undo();
        const Gizmo move(view, {}, 1, GizmoMode::Translate, {}, {true, false});
        GizmoDrag translate{move, move.center, pivot, 0};
        const auto dest = view.screen(view.toView({0.7, 0, 0}));
        group.beginDrag(ids, true);
        group.updateDrag(translate, dest);
        group.endDrag(false);
        check(group.canRedo() && group.geometry().size() == 1 && group.instances().size() == 1,
              "Cancel group copy");
        group.beginDrag(ids, true);
        group.updateDrag(translate, dest);
        group.endDrag(true);
        check(group.restoredSelection() == std::vector<int>{3, 1} && group.pose(0)->position.x == -1 &&
              group.pose(1)->position.x == 0 && group.pose(2)->position.x == 1 &&
              group.pose(3)->position.x == 2, "Mixed duplicate and snapped pivot");
        group.undo();
        check(!group.changed() && group.restoredSelection() == ids && !group.pose(2), "Undo mixed copy");
        group.redo();
        check(group.pose(3)->position.x == 2 && group.pose(1)->position.x == 0, "Redo mixed copy");
        auto pose = *group.pose(3);
        pose.rotationDegrees = {0, 0, 45};
        pose.scale = {1, 2, 1};
        check(group.setTransform(3, pose), "Numeric geometry transform");
        const Gizmo resize(view, pose.position, 1, GizmoMode::Scale);
        GizmoDrag uniform{resize, resize.center, pose, 3};
        group.beginDrag(3);
        group.updateDrag(uniform, resize.center + Vec2{100, 0});
        group.endDrag(true);
        check(group.pose(3)->scale.y == 4 && group.pose(2)->scale.y == 1, "Scale one shape");
        group.undo();
        check(group.pose(3)->scale.y == 2, "Undo one shape");
    }

    {
        using namespace editor;
        using namespace tykal::math;
        Scene lit;
        const auto fallback = Lighting(lit.lights()).shade(axisY);
        tykal::Light sun, sky;
        sky.type = tykal::LightType::Ambient;
        check(lit.createLight(sun) == 0 && lit.setLighting(0, {200, 0, 0}, 0.5), "Add and tint sun");
        check(distance(Lighting(lit.lights()).shade(axisY), {100, 0, 0}) == 0, "Replace default");
        lit.undo();
        check(lit.light(0)->intensity == 1, "Undo lighting");
        lit.redo();
        check(frameSelection(lit, {0}, Camera{}, 800, 600).has_value(), "Frame light");
        const Gizmo turn(Camera{}.projection(800, 600), {}, 1, GizmoMode::Rotate);
        GizmoDrag spin{turn, turn.center + turn.rings[0].point(0), *lit.pose(0), 0};
        lit.beginDrag(0);
        lit.updateDrag(spin, turn.center + turn.rings[0].point(24));
        lit.endDrag(true);
        check(length(Lighting(lit.lights()).shade(axisY)) < 1e-8, "Rotate sun");
        lit.undo();
        sky.color = {0, 40, 20};
        check(lit.createLight(sky) == 1 && lit.createLight(sky) < 0 && lit.beginDrag(1, true) < 0,
              "Ambient cap");
        check(lit.createLight(sun) == 2 && lit.createLight(sun) < 0 && lit.beginDrag(0, true) < 0,
              "Directional cap");
        check(distance(Lighting(lit.lights()).shade(axisY), {355, 295, 275}) == 0 &&
              distance(Lighting(lit.lights()).shade(-axisY), sky.color) == 0, "Additive lighting");
        lit.erase(2);
        lit.erase(1);
        lit.erase(0);
        check(distance(Lighting(lit.lights()).shade(axisY), fallback) == 0, "Restore default");
        lit.undo();
        lit.createGeometry({tykal::Shape::Cube, {}});
        check(lit.beginDrag({1, 0}, true) == 1 && lit.light(3) && lit.light(2), "Mixed light copy");
        lit.endDrag(false);
        check(lit.light(1) && !lit.pose(2), "Cancel mixed light copy");
    }

    std::vector<double> depth(16);
    int pixels[16]{};
    std::vector<int> owners(16, -1);
    for (double z : {0.5, 1.0, 0.25}) {
        editor::rasterize({{0,0},z}, {{4,0},z}, {{0,4},z}, int(100*z), 4, 4, depth, pixels, 4, owners.data(), int(z * 10));
    }
    check(pixels[0] == 100 && pixels[15] == 0, "Occlusion or triangle bounds");
    check(owners[0] == 10 && owners[15] == -1, "Picking must follow the nearest visible triangle");

    std::vector<int> mask(25, -1);
    for (int y = 1; y < 4; ++y) {
        for (int x = 1; x < 4; ++x) mask[y * 5 + x] = 0;
    }
    mask[7] = 1;
    std::uint32_t output[30]{};
    editor::ObjectSelection selection;
    selection.select(0);
    editor::outlineSelection(mask, 5, 5, selection, 1, output, 6, 42);
    check(output[8] == 0 && output[14] == 42 && output[0] == 0, "Outline crossed an occluder");
    selection.select(1, true);
    check(selection.multiple() && selection.single() == -1 && selection.active() == 1, "Group selection");
    editor::outlineSelection(mask, 5, 5, selection, 1, output, 6, 42);
    check(output[8] == 42 && output[14] == 42, "Missing group outline");
    selection.select(1, true);
    check(selection.single() == 0 && !selection.contains(1), "Toggle selection");
    mask[7] = 0;
    output[14] = 0;
    editor::outlineSelection(mask, 5, 5, selection, 1, output, 6, 42);
    check(output[14] == 0 && output[8] == 42, "Outline filled the model interior");
    const auto model = tykal::readModel(target);
    check(model.triangles.size() == 1 && model.positions.size() == 3, "Triangle geometry");
    const auto p = model.positions[2];
    check(p.x == 1 && p.y == 3 && p.z == 3, "Y-up parent and child transforms");
    const auto image = editor::renderThumbnail(model, 96);
    check(image.size() == 96 * 96 && std::count_if(image.begin(), image.end(),
          [](uint32_t pixel) { return (pixel & 255) > 80; }) > 100, "Empty preview");

    auto reversed = model;
    std::swap(reversed.triangles[0][0], reversed.triangles[0][1]);
    const auto back = editor::renderThumbnail(reversed, 96);
    check(std::none_of(back.begin(), back.end(), [](uint32_t pixel) { return (pixel & 255) > 80; }),
          "Backface visible in preview");
    const auto reflected = root / "Reflected.glb";
    writeTriangle(reflected, true);
    const auto reflectedModel = tykal::readModel(reflected);
    const auto [ia, ib, ic] = reflectedModel.triangles.front();
    const auto& points = reflectedModel.positions;
    check(editor::frontNormal(points[ia], points[ib], points[ic], {0, 0, 1}).has_value(),
          "Mirrored parent reversed GLB front face");
}

int main()
{
    const auto root = fs::temp_directory_path() /
        ("tykal-models-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directory(root)) return 1;
    try {
        testDeleteAndFill(root);
        testExtrusion(root);
        testComponents(root);
        testAssetMove(root / "MoveTest");
        test(root);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        fs::remove_all(root);
        return 1;
    }
    fs::remove_all(root);
    std::cout << "Model tests passed.\n";
}
