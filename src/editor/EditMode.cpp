#include "EditMode.h"

namespace editor
{
using namespace tykal::math;

bool EditMode::enter(const Scene& scene, const std::vector<int>& objects)
{
    *this = {};
    for (int object : objects) {
        const auto* points = scene.positions(object);
        if (!points || points->empty()) continue;
        const auto& pose = *scene.pose(object);
        const Transform basis(pose.position, pose.rotationDegrees, pose.scale, pose.shear);
        const double det = dot(basis.x, cross(basis.y, basis.z));
        if (!std::isfinite(det) || det == 0) continue;
        bases.emplace(object, basis);

        // GLB normals and UV seams can split one corner into several indices.
        // Weld exact source positions within this placement for editing only.
        std::map<std::array<double, 3>, int> unique;
        std::vector<int> ids;
        for (size_t i = 0; i < points->size(); ++i) {
            const auto v = (*points)[i];
            const auto [it, added] = unique.try_emplace(std::array<double, 3>{v.x, v.y, v.z}, int(vertices.size()));
            if (added) vertices.push_back({object, {}});
            vertices[it->second].indices.push_back(i);
            ids.push_back(it->second);
        }

        auto& mapping = triangleFaces[object];
        std::set<std::pair<int, int>> seen;
        const auto build = [&](const auto& triangles, const std::vector<int>& sizes) {
            size_t t = 0, group = 0;
            while (t < triangles.size()) {
                const int count = sizes.empty() ? 1 : sizes[group++];
                std::set<int> corners;
                std::set<std::pair<int, int>> boundary;
                for (int j = 0; j < count; ++j) {
                    const auto& tri = triangles[t++];
                    mapping.push_back(int(faces.size()));
                    for (int k = 0; k < 3; ++k) {
                        const int a = ids[tri[k]], b = ids[tri[(k + 1) % 3]];
                        corners.insert(a);
                        if (a == b) continue;
                        const auto side = std::minmax(a, b);
                        // Cancel internal triangulation edges within a quad or cap.
                        if (!boundary.insert(side).second) boundary.erase(side);
                    }
                }
                faces.emplace_back(corners.begin(), corners.end());
                for (const auto& side : boundary)
                    if (seen.insert(side).second) edges.push_back({side.first, side.second});
            }
        };
        if (size_t(object) < scene.instances().size()) {
            build(scene.mesh(scene.instances()[object].filename)->triangles, {});
        } else {
            const auto& surface = scene.geometry()[size_t(object) - scene.instances().size()].surface;
            build(surface.triangles, surface.faceSizes);
        }
    }
    return active();
}

void EditMode::setKind(Component type)
{
    if (kind != type) {
        kind = type;
        select(-1, false);
    }
}

void EditMode::select(int id, bool toggle)
{
    const auto count = kind == Component::Vertex ? vertices.size() :
                       kind == Component::Edge ? edges.size() : faces.size();
    if (id >= 0 && size_t(id) >= count) return;
    selection.select(id, toggle);
    selectedVertices.clear();
    for (int item : selection.indices()) {
        if (kind == Component::Vertex) selectedVertices.insert(item);
        else if (kind == Component::Edge) selectedVertices.insert({edges[item].a, edges[item].b});
        else selectedVertices.insert(faces[item].begin(), faces[item].end());
    }
}

Vec3 EditMode::world(const Scene& scene, int id) const
{
    const auto& vertex = vertices[id];
    const auto index = vertex.indices.front();
    const auto& edits = scene.edits(vertex.object);
    const auto it = edits.find(index);
    const auto point = it == edits.end() ? (*scene.positions(vertex.object))[index] : it->second;
    return bases.at(vertex.object).point(point);
}

std::optional<tykal::ObjectTransform> EditMode::pivot(const Scene& scene) const
{
    if (selectedVertices.empty()) return std::nullopt;
    tykal::ObjectTransform result;
    for (int id : selectedVertices) result.position = result.position + world(scene, id);
    result.position = result.position / double(selectedVertices.size());
    const int item = selection.active();
    const int vertex = kind == Component::Vertex ? item :
                       kind == Component::Edge ? edges[item].a : faces[item].front();
    result.rotationDegrees = scene.pose(vertices[vertex].object)->rotationDegrees;
    return result;
}

void EditMode::begin(const Scene& scene)
{
    pending.clear();
    original.clear();
    for (int id : selectedVertices) {
        const auto& vertex = vertices[id];
        const auto& edits = scene.edits(vertex.object);
        for (auto index : vertex.indices) {
            Scene::VertexChange change{vertex.object, index, {}, {}};
            const auto it = edits.find(index);
            if (it != edits.end()) change.before = it->second;
            change.after = change.before;
            pending.push_back(change);
            original.push_back(change.before.value_or((*scene.positions(vertex.object))[index]));
        }
    }
}

void EditMode::update(Scene& scene, GizmoDrag& gesture, Vec2 mouse)
{
    const auto moved = gesture.update(mouse);
    for (size_t i = 0; i < pending.size(); ++i) {
        auto& change = pending[i];
        const auto& basis = bases.at(change.object);
        const auto start = basis.point(original[i]);
        const Vec3 delta = gesture.movePoint(start, moved) - start;
        // Invert the complete linear basis, including nonuniform scale and shear.
        const auto yz = cross(basis.y, basis.z);
        const Vec3 local = Vec3{dot(delta, yz), dot(delta, cross(basis.z, basis.x)),
                                dot(delta, cross(basis.x, basis.y))} / dot(basis.x, yz);
        const Vec3 result = original[i] + local;
        if (!std::isfinite(result.x) || !std::isfinite(result.y) || !std::isfinite(result.z)) return;
        if (lengthSquared(local) == 0) change.after = change.before;
        else if (distanceSquared(result, (*scene.positions(change.object))[change.index]) == 0)
            change.after.reset();
        else change.after = result;
    }
    scene.applyVertices(pending, true);
}

void EditMode::finish(Scene& scene, bool accept)
{
    if (!accept) scene.applyVertices(pending, false);
    else {
        pending.erase(std::remove_if(pending.begin(), pending.end(), [](const auto& change) {
            return change.before && change.after ? distanceSquared(*change.before, *change.after) == 0 :
                                                  !change.before && !change.after;
        }), pending.end());
        scene.commitVertices(std::move(pending));
    }
    pending.clear();
    original.clear();
}
}
