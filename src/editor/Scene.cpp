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
    record(Edit{int(placed.size() - 1), std::nullopt, placed.back(), meshes.at(name)});
}

static bool sameTransform(const tykal::ModelInstance& a, const tykal::ModelInstance& b)
{
    const auto same = [](tykal::math::Vec3 lhs, tykal::math::Vec3 rhs) {
        return lhs.x == rhs.x && lhs.y == rhs.y && lhs.z == rhs.z;
    };
    return same(a.position, b.position) && same(a.rotationDegrees, b.rotationDegrees) && same(a.scale, b.scale) &&
           same(a.shear, b.shear);
}

bool Scene::setTransform(int index, const tykal::ModelInstance& values)
{
    if (index < 0 || size_t(index) >= placed.size() || !values.validTransform()) return false;
    if (drag && drag->index != index) return false;
    auto& model = placed[index];
    if (sameTransform(model, values)) return false;
    const auto before = model;
    model.position = values.position;
    model.rotationDegrees = values.rotationDegrees;
    model.scale = values.scale;
    model.shear = values.shear;
    if (!drag) record(Edit{index, before, model, {}});
    return true;
}

int Scene::createGeometry(const tykal::Primitive& p)
{
    if (drag || !p.valid()) return -1;
    const int index = int(solids.size());
    solids.push_back({p, tykal::buildSurface(p)});
    record(GeometryEdit{index, std::nullopt, p});
    return int(placed.size()) + index;
}

bool Scene::refineGeometry(int index, const tykal::Primitive& p)
{
    if (drag || !p.valid() || index < int(placed.size())) return false;
    const int i = index - int(placed.size());
    if (size_t(i) >= solids.size()) return false;
    const auto old = solids[i].primitive;
    if (old.shape != p.shape || (old.size == p.size && old.height == p.height &&
        old.segments == p.segments && old.rings == p.rings)) return false;
    solids[i] = {p, tykal::buildSurface(p)};
    // Typing a new size refines the creation action. Never overwrite a save point.
    if (cursor && cursor == history.size() && saved != cursor) {
        auto* edit = std::get_if<GeometryEdit>(&history.back());
        if (edit && edit->index == i && edit->after) {
            edit->after = p;
            return true;
        }
    }
    record(GeometryEdit{i, old, p});
    return true;
}

bool Scene::erase(int index)
{
    if (drag || index < 0) return false;
    if (size_t(index) >= placed.size()) {
        const int i = index - int(placed.size());
        if (size_t(i) >= solids.size()) return false;
        record(GeometryEdit{i, solids[i].primitive, std::nullopt});
        solids.erase(solids.begin() + i);
        return true;
    }
    record(Edit{index, placed[index], std::nullopt, meshes.at(placed[index].filename)});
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

void Scene::record(Change change)
{
    // A new edit after undo abandons the redo branch, including any save point on it.
    if (saved && *saved > cursor) saved.reset();
    history.erase(history.begin() + cursor, history.end());
    history.push_back(std::move(change));
    ++cursor;
}

int Scene::replay(const Change& change, bool forward)
{
    if (const auto* shape = std::get_if<GeometryEdit>(&change)) {
        const auto& target = forward ? shape->after : shape->before;
        const auto it = solids.begin() + shape->index;
        if (!target) {
            solids.erase(it);
            return -1;
        }
        Geometry object{*target, tykal::buildSurface(*target)};
        if (shape->before && shape->after) *it = std::move(object);
        else solids.insert(it, std::move(object));
        return int(placed.size()) + shape->index;
    }
    const auto& edit = std::get<Edit>(change);
    const auto& value = forward ? edit.after : edit.before;
    if (!value) {
        remove(edit.index);
        return edit.source;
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

int Scene::beginDrag(int index, bool duplicate)
{
    if (drag || index < 0 || size_t(index) >= placed.size()) return -1;
    drag = Edit{index, placed[index], std::nullopt, {}};
    if (duplicate) {
        drag->source = index;
        drag->index = int(placed.size());
        placed.push_back(*drag->before);
    }
    return drag->index;
}

bool Scene::moved() const
{
    return !sameTransform(placed[drag->index], *drag->before);
}

int Scene::endDrag(bool accept)
{
    if (!drag) return -1;
    int selection = drag->index;
    if (accept && moved()) {
        drag->after = placed[selection];
        if (drag->source >= 0) {
            // Record only the final insertion so one undo removes the copy.
            drag->geometry = meshes.at(drag->after->filename);
            drag->before.reset();
        }
        record(std::move(*drag));
    } else if (drag->source >= 0) {
        placed.pop_back();
        selection = drag->source;
    } else if (!accept) {
        placed[selection] = *drag->before;
    }
    drag.reset();
    return selection;
}

void Scene::load(const fs::path& directory, Instances models, std::vector<tykal::Primitive> shapes)
{
    Scene next;
    for (const auto& p : shapes) next.solids.push_back({p, tykal::buildSurface(p)});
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
