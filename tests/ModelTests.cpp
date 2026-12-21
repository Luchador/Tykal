#include "editor/Scene.h"
#include "editor/Rasterizer.h"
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

void writeTriangle(const fs::path& path)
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
    editor::Scene scene;
    scene.add(target, {});
    scene.add(target, {1, 2, 3});
    check(scene.instances().size() == 2 && scene.mesh(target.filename()), "Repeated drops");
    auto instances = scene.instances();
    instances.push_back({"missing.glb", {}});
    scene.load(folder, instances);
    check(scene.instances().size() == 3 && scene.mesh(target.filename()) && !scene.mesh("missing.glb"),
          "Unresolved instance lost");
    scene.load(folder, {});
    check(scene.instances().empty() && !scene.mesh(target.filename()), "Stale scene after reload");

    std::vector<double> depth(16);
    int pixels[16]{};
    for (double z : {0.5, 1.0, 0.25}) {
        editor::rasterize({{0,0},z}, {{4,0},z}, {{0,4},z}, int(100*z), 4, 4, depth, pixels, 4);
    }
    check(pixels[0] == 100 && pixels[15] == 0, "Occlusion or triangle bounds");
    const auto model = tykal::readModel(target);
    check(model.triangles.size() == 1 && model.positions.size() == 3, "Triangle geometry");
    const auto p = model.positions[2];
    check(p.x == 1 && p.y == 3 && p.z == 3, "Y-up parent and child transforms");
    const auto image = editor::renderThumbnail(model, 96);
    check(image.size() == 96 * 96 && std::count_if(image.begin(), image.end(),
          [](uint32_t pixel) { return (pixel & 255) > 80; }) > 100, "Empty preview");
}

int main()
{
    const auto root = fs::temp_directory_path() /
        ("tykal-models-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directory(root)) return 1;
    try {
        test(root);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        fs::remove_all(root);
        return 1;
    }
    fs::remove_all(root);
    std::cout << "Model tests passed.\n";
}
