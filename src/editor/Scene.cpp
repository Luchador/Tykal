#include "Scene.h"
#include "Gizmo.h"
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

static bool sameTransform(const tykal::ObjectTransform& a, const tykal::ObjectTransform& b)
{
    const auto same = [](tykal::math::Vec3 lhs, tykal::math::Vec3 rhs) {
        return lhs.x == rhs.x && lhs.y == rhs.y && lhs.z == rhs.z;
    };
    return same(a.position, b.position) && same(a.rotationDegrees, b.rotationDegrees) && same(a.scale, b.scale) &&
           same(a.shear, b.shear);
}

const Scene::Pose* Scene::pose(int index) const
{
    if (index < 0) return nullptr;
    if (size_t(index) < placed.size()) return &placed[index];
    const auto i = size_t(index) - placed.size();
    return i < solids.size() ? &solids[i].primitive.transform : nullptr;
}

std::optional<Scene::Pose> Scene::pivot(const std::vector<int>& indices) const
{
    if (indices.empty()) return std::nullopt;
    Pose result;
    for (int index : indices) {
        const auto* value = pose(index);
        if (!value) return std::nullopt;
        if (indices.size() == 1) return *value;
        result.position = result.position + value->position;
        result.rotationDegrees = value->rotationDegrees;
    }
    result.position = result.position / double(indices.size());
    return result;
}

void Scene::assign(int index, const Pose& value)
{
    if (size_t(index) < placed.size()) static_cast<Pose&>(placed[index]) = value;
    else solids[size_t(index) - placed.size()].primitive.transform = value;
}

bool Scene::setTransform(int index, const Pose& values)
{
    const auto* old = pose(index);
    if (!old || !values.validTransform() || sameTransform(*old, values)) return false;
    if (drag) {
        if (drag->targets.size() != 1 || drag->targets.front() != index) return false;
    } else {
        record(TransformEdit{{index}, {index}, {*old}, {values}});
    }
    assign(index, values);
    return true;
}

int Scene::createGeometry(const tykal::Primitive& p)
{
    if (drag || !p.valid()) return -1;
    const int index = int(solids.size());
    solids.push_back({p, tykal::buildLocalSurface(p)});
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
    solids[i] = {p, tykal::buildLocalSurface(p)};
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
    restored.clear();
    if (const auto* group = std::get_if<TransformEdit>(&change)) {
        restore(*group, forward);
        return restored.back();
    }
    if (const auto* shape = std::get_if<GeometryEdit>(&change)) {
        const auto& target = forward ? shape->after : shape->before;
        const auto it = solids.begin() + shape->index;
        if (!target) {
            solids.erase(it);
            return -1;
        }
        Geometry object{*target, tykal::buildLocalSurface(*target)};
        if (shape->before && shape->after) *it = std::move(object);
        else solids.insert(it, std::move(object));
        return int(placed.size()) + shape->index;
    }
    const auto& edit = std::get<Edit>(change);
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

// Models precede shapes in the outliner. Adding models shifts every shape's
// display index, so use the original counts to resolve all source objects.
void Scene::appendCopies(const TransformEdit& edit)
{
    for (int source : edit.sources) {
        if (size_t(source) < edit.modelCount) placed.push_back(placed[source]);
        else solids.push_back(solids[size_t(source) - edit.modelCount]);
    }
}

void Scene::restore(const TransformEdit& edit, bool forward)
{
    if (edit.duplicate && !forward) {
        placed.resize(edit.modelCount);
        solids.resize(edit.shapeCount);
    } else {
        if (edit.duplicate) appendCopies(edit);
        const auto& values = forward ? edit.after : edit.before;
        for (size_t i = 0; i < values.size(); ++i) assign(edit.targets[i], values[i]);
    }
    restored = forward ? edit.targets : edit.sources;
}

int Scene::beginDrag(int index, bool duplicate)
{
    return beginDrag(std::vector<int>{index}, duplicate);
}

int Scene::beginDrag(const std::vector<int>& indices, bool duplicate)
{
    if (drag || indices.empty()) return -1;
    TransformEdit edit;
    edit.sources = indices;
    edit.duplicate = duplicate;
    edit.modelCount = placed.size();
    edit.shapeCount = solids.size();
    int nextModel = int(placed.size());
    int nextShape = nextModel + int(solids.size());
    if (duplicate) {
        for (int i : indices) if (i < int(placed.size())) ++nextShape;
    }
    for (int i : indices) {
        const auto* original = pose(i);
        if (!original) return -1;
        edit.before.push_back(*original);
        edit.targets.push_back(!duplicate ? i : size_t(i) < placed.size() ? nextModel++ : nextShape++);
    }
    if (duplicate) appendCopies(edit);
    restored = edit.targets;
    drag = std::move(edit);
    return restored.back();
}

bool Scene::updateDrag(GizmoDrag& gesture, tykal::math::Vec2 mouse)
{
    if (!drag) return false;
    const auto pivotResult = gesture.update(mouse);
    auto& edit = *drag;
    edit.after.clear();
    bool changedAny = false;
    for (size_t i = 0; i < edit.targets.size(); ++i) {
        const auto& current = *pose(edit.targets[i]);
        const auto next = edit.targets.size() == 1 ? pivotResult :
            gesture.member(edit.before[i], current.rotationDegrees, pivotResult);
        if (!next.validTransform()) return false;
        edit.after.push_back(next);
        if (!sameTransform(current, next)) changedAny = true;
    }
    if (changedAny) {
        for (size_t i = 0; i < edit.targets.size(); ++i) assign(edit.targets[i], edit.after[i]);
    }
    return changedAny;
}

bool Scene::moved() const
{
    for (size_t i = 0; i < drag->targets.size(); ++i) {
        if (!sameTransform(*pose(drag->targets[i]), drag->before[i])) return true;
    }
    return false;
}

int Scene::endDrag(bool accept)
{
    if (!drag) return -1;
    if (accept && moved()) {
        drag->after.clear();
        for (int i : drag->targets) drag->after.push_back(*pose(i));
        record(std::move(*drag));
    } else {
        restore(*drag, false);
    }
    drag.reset();
    return restored.back();
}

void Scene::load(const fs::path& directory, Instances models, std::vector<tykal::Primitive> shapes)
{
    Scene next;
    for (const auto& p : shapes) next.solids.push_back({p, tykal::buildLocalSurface(p)});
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
