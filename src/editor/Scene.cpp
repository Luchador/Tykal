#include "common/AssetFolders.h"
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

void Scene::add(const fs::path& file, tykal::math::Vec3 position, const fs::path& modelRoot)
{
    if (drag) throw std::logic_error("Finish moving the current model first.");
    const auto name = file.lexically_relative(modelRoot);
    if (name.empty()) throw std::runtime_error("Model is outside the Models folder.");
    const auto source = tykal::assetPath(modelRoot, name);
    if (!mesh(name)) meshes.insert_or_assign(name, loadMesh(source));
    placed.push_back({name, position});
    record(Edit{int(placed.size() - 1), std::nullopt, placed.back(), meshes.at(name)});
}

// Asset management is independent of level undo. Replay must use the new path
// even for a placement currently held only in the redo branch.
void Scene::moveModel(const fs::path& from, const fs::path& to)
{
    Mesh geometry;
    for (auto it = meshes.begin(); it != meshes.end();) {
        if (tykal::sameAsset(it->first, from)) {
            if (it->second) geometry = it->second;
            it = meshes.erase(it);
        } else ++it;
    }
    for (auto& instance : placed) {
        if (tykal::sameAsset(instance.filename, from)) {
            instance.filename = to;
            meshes.insert_or_assign(to, geometry);
        }
    }
    for (auto& change : history) {
        if (auto* edit = std::get_if<Edit>(&change)) {
            for (auto* value : {&edit->before, &edit->after})
                if (*value && tykal::sameAsset((*value)->filename, from)) (*value)->filename = to;
        }
    }
}

void Scene::forgetModel(const fs::path& name)
{
    // Keep the key and placement so the missing model can still be selected and saved.
    for (auto& entry : meshes) if (tykal::sameAsset(entry.first, name)) entry.second.reset();
    for (auto& change : history) {
        if (auto* edit = std::get_if<Edit>(&change)) {
            for (const auto* value : {&edit->before, &edit->after})
                if (*value && tykal::sameAsset((*value)->filename, name)) edit->geometry.reset();
        }
    }
}

const tykal::MeshState& Scene::meshState(int object) const
{
    if (size_t(object) < placed.size()) return placed[object];
    return solids[size_t(object) - placed.size()].primitive;
}

void Scene::applyTopology(const TopologyEdit& edit, bool forward)
{
    for (const auto& change : edit.changes) {
        const auto i = size_t(change.object);
        auto& state = i < placed.size() ? static_cast<tykal::MeshState&>(placed[i]) :
            static_cast<tykal::MeshState&>(solids[i - placed.size()].primitive);
        state = forward ? change.after : change.before;
    }
}

void Scene::commitTopology(TopologyEdit edit)
{
    for (auto& change : edit.changes) change.after = meshState(change.object);
    record(std::move(edit));
}

const Scene::TopologyEdit* Scene::topologyHistory(bool undoing) const
{
    if (!(undoing ? canUndo() : canRedo())) return nullptr;
    return std::get_if<TopologyEdit>(&history[undoing ? cursor - 1 : cursor]);
}

const tykal::VertexEdits& Scene::edits(int object) const
{
    return meshState(object).edits;
}

const std::vector<tykal::math::Vec3>* Scene::positions(int object) const
{
    if (object < 0 || object >= firstLight()) return nullptr;
    const auto& custom = meshState(object).custom;
    if (size_t(object) >= placed.size())
        return custom ? &custom->positions : &solids[size_t(object) - placed.size()].surface.positions;
    const auto* model = mesh(placed[object].filename);
    if (!model) return nullptr;
    return custom ? &custom->positions : &model->positions;
}

void Scene::applyVertices(const VertexBatch& changes, bool forward)
{
    for (const auto& change : changes) {
        const auto i = size_t(change.object);
        auto& values = i < placed.size() ? placed[i].edits : solids[i - placed.size()].primitive.edits;
        const auto& value = forward ? change.after : change.before;
        if (value) values[change.index] = *value;
        else values.erase(change.index);
    }
}

void Scene::commitVertices(VertexBatch changes)
{
    if (!changes.empty()) record(std::move(changes));
}

bool Scene::vertexHistory(bool undoing) const
{
    return (undoing ? canUndo() : canRedo()) &&
           std::holds_alternative<VertexBatch>(history[undoing ? cursor - 1 : cursor]);
}

static bool sameTransform(const tykal::ObjectTransform& a, const tykal::ObjectTransform& b)
{
    const auto same = [](tykal::math::Vec3 lhs, tykal::math::Vec3 rhs) {
        return lhs.x == rhs.x && lhs.y == rhs.y && lhs.z == rhs.z;
    };
    return same(a.position, b.position) && same(a.rotationDegrees, b.rotationDegrees) && same(a.scale, b.scale) &&
           same(a.shear, b.shear);
}

const tykal::Light* Scene::light(int index) const
{
    if (index < firstLight()) return nullptr;
    const auto i = size_t(index - firstLight());
    return i < lamps.size() ? &lamps[i] : nullptr;
}

int Scene::createLight(const tykal::Light& value)
{
    if (drag || !value.valid() || !tykal::canAddLight(lamps, value.type)) return -1;
    const int i = int(lamps.size());
    lamps.push_back(value);
    record(LightEdit{i, std::nullopt, value});
    return firstLight() + i;
}

bool Scene::setLighting(int index, tykal::math::Vec3 color, double intensity)
{
    const auto* old = light(index);
    if (drag || !old || (tykal::math::distanceSquared(old->color, color) == 0 && old->intensity == intensity))
        return false;
    auto next = *old;
    next.color = color;
    next.intensity = intensity;
    if (!next.valid()) return false;
    const int i = index - firstLight();
    record(LightEdit{i, *old, next});
    lamps[i] = next;
    return true;
}

const Scene::Pose* Scene::pose(int index) const
{
    if (index < 0) return nullptr;
    if (const auto* lamp = light(index)) return &lamp->transform;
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
    else if (index >= firstLight()) lamps[index - firstLight()].transform = value;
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
    if (const auto* lamp = light(index)) {
        const int i = index - firstLight();
        record(LightEdit{i, *lamp, std::nullopt});
        lamps.erase(lamps.begin() + i);
        return true;
    }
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
    if (const auto* edit = std::get_if<TopologyEdit>(&change)) {
        applyTopology(*edit, forward);
        restored = edit->objects;
        return restored.back();
    }
    if (const auto* batch = std::get_if<VertexBatch>(&change)) {
        applyVertices(*batch, forward);
        for (const auto& vertex : *batch)
            if (restored.empty() || restored.back() != vertex.object) restored.push_back(vertex.object);
        return restored.back();
    }
    if (const auto* group = std::get_if<TransformEdit>(&change)) {
        restore(*group, forward);
        return restored.back();
    }
    if (const auto* lamp = std::get_if<LightEdit>(&change)) {
        const auto& target = forward ? lamp->after : lamp->before;
        const auto it = lamps.begin() + lamp->index;
        if (!target) {
            lamps.erase(it);
            return -1;
        }
        if (lamp->before && lamp->after) *it = *target;
        else lamps.insert(it, *target);
        return firstLight() + lamp->index;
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

// Adding models shifts geometry IDs, and both shift light IDs. Resolve
// sources against the original counts even during a mixed duplication.
void Scene::appendCopies(const TransformEdit& edit)
{
    for (int source : edit.sources) {
        if (size_t(source) < edit.modelCount) placed.push_back(placed[source]);
        else if (size_t(source) >= edit.modelCount + edit.shapeCount)
            lamps.push_back(lamps[size_t(source) - edit.modelCount - edit.shapeCount]);
        else solids.push_back(solids[size_t(source) - edit.modelCount]);
    }
}

void Scene::restore(const TransformEdit& edit, bool forward)
{
    if (edit.duplicate && !forward) {
        placed.resize(edit.modelCount);
        solids.resize(edit.shapeCount);
        lamps.resize(edit.lightCount);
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
    edit.lightCount = lamps.size();
    int nextModel = int(placed.size());
    int nextShape = nextModel + int(solids.size());
    int nextLight = firstLight() + int(lamps.size());
    if (duplicate) {
        auto prospective = lamps;
        for (int i : indices) {
            if (const auto* lamp = light(i)) {
                if (!tykal::canAddLight(prospective, lamp->type)) return -1;
                prospective.push_back(*lamp);
            } else {
                if (i < int(placed.size())) ++nextShape;
                ++nextLight;
            }
        }
    }
    for (int i : indices) {
        const auto* original = pose(i);
        if (!original) return -1;
        edit.before.push_back(*original);
        if (!duplicate) edit.targets.push_back(i);
        else if (i >= firstLight()) edit.targets.push_back(nextLight++);
        else edit.targets.push_back(size_t(i) < placed.size() ? nextModel++ : nextShape++);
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
        auto next = edit.targets.size() == 1 ? pivotResult :
            gesture.member(edit.before[i], current.rotationDegrees, pivotResult);
        // A group can move the sprite, but a global light has no physical size.
        if (const auto* lamp = light(edit.targets[i])) {
            next.scale = {1, 1, 1};
            next.shear = {};
            if (gesture.gizmo.mode != GizmoMode::Rotate || lamp->type == tykal::LightType::Ambient)
                next.rotationDegrees = edit.before[i].rotationDegrees;
        }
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

void Scene::load(const fs::path& directory, Instances models, std::vector<tykal::Primitive> shapes,
                 std::vector<tykal::Light> lights)
{
    if (!tykal::validLights(lights)) throw std::runtime_error("Invalid scene lights.");
    Scene next;
    next.lamps = std::move(lights);
    for (const auto& p : shapes) next.solids.push_back({p, tykal::buildLocalSurface(p)});
    for (const auto& model : models) {
        auto [entry, inserted] = next.meshes.try_emplace(model.filename);
        if (!inserted) continue;
        try {
            entry->second = loadMesh(tykal::assetPath(directory, model.filename));
        } catch (const std::runtime_error&) {
            // Keep unresolved references in the outliner and on subsequent saves.
        }
    }
    next.placed = std::move(models);
    *this = std::move(next);
}
}
