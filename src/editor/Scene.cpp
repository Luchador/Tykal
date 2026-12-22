#include "Scene.h"
#include <stdexcept>
#include <algorithm>

namespace editor
{
namespace fs = std::filesystem;

const tykal::Model* Scene::mesh(const fs::path& name) const
{
    const auto it = meshes.find(name);
    return it == meshes.end() || it->second.triangles.empty() ? nullptr : &it->second;
}

static tykal::Model loadMesh(const fs::path& file)
{
    if (fs::is_symlink(file) || !fs::is_regular_file(file)) {
        throw std::runtime_error("Model file unavailable.");
    }
    return tykal::readModel(file);
}

void Scene::add(const fs::path& file, tykal::math::Vec3 position)
{
    const auto name = file.filename();
    if (!mesh(name)) meshes.insert_or_assign(name, loadMesh(file));
    placed.push_back({name, position});
}

bool Scene::setTransform(int index, const tykal::ModelInstance& values)
{
    if (index < 0 || size_t(index) >= placed.size() || !values.validTransform()) return false;
    auto& model = placed[index];
    const auto same = [](tykal::math::Vec3 a, tykal::math::Vec3 b) {
        return a.x == b.x && a.y == b.y && a.z == b.z;
    };
    if (same(model.position, values.position) && same(model.rotationDegrees, values.rotationDegrees) &&
        same(model.scale, values.scale)) return false;
    model.position = values.position;
    model.rotationDegrees = values.rotationDegrees;
    model.scale = values.scale;
    return true;
}

bool Scene::erase(int index)
{
    if (index < 0 || size_t(index) >= placed.size()) return false;
    const auto name = placed[index].filename;
    placed.erase(placed.begin() + index);
    if (std::none_of(placed.begin(), placed.end(), [&](const auto& other) { return other.filename == name; })) {
        meshes.erase(name);
    }
    return true;
}

void Scene::load(const fs::path& directory, Instances models)
{
    Scene next;
    for (const auto& model : models) {
        auto [entry, inserted] = next.meshes.try_emplace(model.filename);
        if (!inserted) continue;
        try {
            entry->second = loadMesh(directory / model.filename);
        } catch (const std::runtime_error&) {
            // Keep unresolved references in the outliner and on subsequent saves.
        }
    }
    next.placed = std::move(models);
    *this = std::move(next);
}
}
