#include "Scene.h"
#include <stdexcept>
#include <algorithm>

namespace editor
{
namespace fs = std::filesystem;

const tykal::Model* Scene::mesh(const fs::path& name) const
{
    const auto it = meshes.find(name);
    return it == meshes.end() ? nullptr : it->second.get();
}

static std::shared_ptr<const tykal::Model> loadMesh(const fs::path& file)
{
    if (fs::is_symlink(file) || !fs::is_regular_file(file)) {
        throw std::runtime_error("Model file unavailable.");
    }
    return std::make_shared<tykal::Model>(tykal::readModel(file));
}

void Scene::add(const fs::path& file, tykal::math::Vec3 position)
{
    if (drag) throw std::logic_error("Finish moving the current model first.");
    const auto name = file.filename();
    if (!mesh(name)) meshes.insert_or_assign(name, loadMesh(file));
    placed.push_back({name, position});
    record({int(placed.size() - 1), std::nullopt, placed.back(), meshes.at(name)});
}

bool Scene::setTransform(int index, const tykal::ModelInstance& values)
{
    if (index < 0 || size_t(index) >= placed.size() || !values.validTransform()) return false;
    if (drag && drag->index != index) return false;
    auto& model = placed[index];
    const auto same = [](tykal::math::Vec3 a, tykal::math::Vec3 b) {
        return a.x == b.x && a.y == b.y && a.z == b.z;
    };
    if (same(model.position, values.position) && same(model.rotationDegrees, values.rotationDegrees) &&
        same(model.scale, values.scale)) return false;
    if (drag) {
        // Mouse movement only previews translation. Commit once on release.
        if (same(model.position, values.position)) return false;
        model.position = values.position;
        return true;
    }
    const auto before = model;
    model.position = values.position;
    model.rotationDegrees = values.rotationDegrees;
    model.scale = values.scale;
    record({index, before, model, {}});
    return true;
}

bool Scene::erase(int index)
{
    if (drag || index < 0 || size_t(index) >= placed.size()) return false;
    record({index, placed[index], std::nullopt, meshes.at(placed[index].filename)});
    remove(index);
    return true;
}

void Scene::remove(int index)
{
    const auto name = placed[index].filename;
    placed.erase(placed.begin() + index);
    if (std::none_of(placed.begin(), placed.end(), [&](const auto& other) { return other.filename == name; })) {
        meshes.erase(name);
    }
}

void Scene::record(Edit edit)
{
    // A new edit after undo abandons the redo branch, including any save point on it.
    if (saved && *saved > cursor) saved.reset();
    history.resize(cursor);
    history.push_back(std::move(edit));
    ++cursor;
}

int Scene::replay(const Edit& edit, bool forward)
{
    const auto& value = forward ? edit.after : edit.before;
    if (!value) {
        remove(edit.index);
        return -1;
    }
    if (edit.before && edit.after) {
        placed[edit.index] = *value;
    } else {
        placed.insert(placed.begin() + edit.index, *value);
        if (edit.geometry || !mesh(value->filename)) meshes[value->filename] = edit.geometry;
    }
    return edit.index;
}

int Scene::undo()
{
    return canUndo() && !drag ? replay(history[--cursor], false) : -1;
}

int Scene::redo()
{
    return canRedo() && !drag ? replay(history[cursor++], true) : -1;
}

void Scene::beginDrag(int index)
{
    if (!drag && index >= 0 && size_t(index) < placed.size())
        drag = Edit{index, placed[index], std::nullopt, {}};
}

bool Scene::moved() const
{
    const auto delta = placed[drag->index].position - drag->before->position;
    return delta.x != 0 || delta.y != 0 || delta.z != 0;
}

void Scene::endDrag(bool accept)
{
    if (!drag) return;
    if (!accept) {
        placed[drag->index] = *drag->before;
    } else if (moved()) {
        drag->after = placed[drag->index];
        record(std::move(*drag));
    }
    drag.reset();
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
