#include "EditMode.h"
#include <tuple>

namespace editor
{
using namespace tykal::math;

bool EditMode::enter(const Scene& scene, const std::vector<int>& objects)
{
    *this = {};
    targets = objects;
    for (int object : objects) {
        const auto* points = scene.positions(object);
        if (!points) continue;
        const auto& pose = *scene.pose(object);
        const Transform basis(pose.position, pose.rotationDegrees, pose.scale, pose.shear);
        const double det = dot(basis.x, cross(basis.y, basis.z));
        if (!std::isfinite(det) || det == 0) continue;
        bases.emplace(object, basis);

        // GLB normals and UV seams can split one corner into several indices.
        // Weld exact source positions within this placement for editing only.
        const auto& custom = scene.meshState(object).custom;
        std::map<std::array<double, 3>, int> unique;
        std::vector<int> ids;
        for (size_t i = 0; i < points->size(); ++i) {
            // New rim vertices coincide with their originals at drag start.
            // A custom surface already has explicit vertex identities.
            if (custom) {
                ids.push_back(int(vertices.size()));
                vertices.push_back({object, {i}});
                continue;
            }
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
                faceTriangles.emplace_back();
                std::set<int> corners;
                std::set<std::pair<int, int>> boundary;
                for (int j = 0; j < count; ++j) {
                    const auto& tri = triangles[t++];
                    faceTriangles.back().push_back({ids[tri[0]], ids[tri[1]], ids[tri[2]]});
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
        if (custom) {
            build(custom->triangles, custom->faceSizes);
            for (const auto& edge : custom->looseEdges) {
                const int a = ids[edge[0]], b = ids[edge[1]];
                if (seen.insert(std::minmax(a, b)).second) edges.push_back({a, b});
            }
        } else if (size_t(object) < scene.instances().size()) {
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
    gatherVertices();
}

void EditMode::selectAll(const std::vector<int>& ids)
{
    const auto count = kind == Component::Vertex ? vertices.size() :
                       kind == Component::Edge ? edges.size() : faces.size();
    for (int id : ids) if (size_t(id) < count) selection.select(id, true);
    gatherVertices();
}

void EditMode::gatherVertices()
{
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
    if (kind == Component::Face) {
        // Sum oriented triangle areas in world space so scale and shear are
        // already accounted for. The active face defines the shared frame.
        Vec3 area{}, tangent{};
        for (const auto& tri : faceTriangles[item]) {
            const auto a = world(scene, tri[0]);
            const auto ab = world(scene, tri[1]) - a;
            const auto ac = world(scene, tri[2]) - a;
            area = area + cross(ab, ac);
            if (lengthSquared(tangent) == 0 && lengthSquared(cross(ab, ac)) > 0) tangent = ab;
        }
        const auto& basis = bases.at(vertices[vertex].object);
        if (dot(basis.x, cross(basis.y, basis.z)) < 0) area = -area;
        Transform frame({}, {}, {1, 1, 1});
        frame.y = normalized(area);
        frame.z = normalized(cross(tangent, frame.y));
        frame.x = cross(frame.y, frame.z);
        if (lengthSquared(frame.x) > 0.5)
            result.rotationDegrees = eulerNear(frame, result.rotationDegrees);
    }
    return result;
}

// Build one surface per affected placement. A selected face keeps its original
// triangle group, with its boundary redirected to the new rim. Interior vertices
// (including cap centres) move with the region and need no duplicate.
bool EditMode::extrude(Scene& scene)
{
    if (selection.active() < 0 || kind == Component::Vertex || extrusion) return false;
    using Side = std::pair<int, int>;
    struct Part
    {
        std::shared_ptr<tykal::Surface> mesh = std::make_shared<tykal::Surface>();
        std::map<int, int> local, rim;
        std::map<Side, Edge> walls;
        std::map<int, size_t> caps;
    };
    auto step = startEdit();
    const bool faceMode = kind == Component::Face;
    std::map<int, Part> parts;
    for (int id : selectedVertices) parts.try_emplace(vertices[id].object);
    for (size_t i = 0; i < vertices.size(); ++i) {
        const auto& vertex = vertices[i];
        const auto found = parts.find(vertex.object);
        if (found == parts.end()) continue;
        auto& part = found->second;
        const auto index = vertex.indices.front();
        const auto& edits = scene.edits(vertex.object);
        const auto value = edits.find(index);
        part.local[int(i)] = int(part.mesh->positions.size());
        part.mesh->positions.push_back(value == edits.end() ?
            (*scene.positions(vertex.object))[index] : value->second);
    }

    // Preserve other loose edges. An extruded loose edge becomes a side of its new quad.
    for (auto& [object, part] : parts) {
        const auto& source = scene.meshState(object).custom;
        if (!source) continue;
        std::set<Side> consumed;
        if (!faceMode) {
            for (int id : selection.indices()) {
                const auto edge = edges[id];
                if (vertices[edge.a].object == object)
                    consumed.insert(std::minmax(part.local.at(edge.a), part.local.at(edge.b)));
            }
        }
        for (const auto& edge : source->looseEdges)
            if (!consumed.count(std::minmax(edge[0], edge[1]))) part.mesh->looseEdges.push_back(edge);
    }

    // Count undirected edges, retaining winding for the connecting quads.
    // Shared edges and internal triangulation diagonals produce no wall.
    std::map<Side, int> uses;
    if (!faceMode) {
        for (int id : selection.indices()) {
            auto edge = edges[id];
            parts.at(vertices[edge.a].object).walls.emplace(std::minmax(edge.a, edge.b), edge);
        }
    }
    for (size_t i = 0; i < faces.size(); ++i) {
        auto found = parts.find(vertices[faces[i].front()].object);
        if (found == parts.end() || (faceMode && !selection.contains(int(i)))) continue;
        auto& walls = found->second.walls;
        for (const auto& tri : faceTriangles[i]) {
            for (int j = 0; j < 3; ++j) {
                const int a = tri[j], b = tri[(j + 1) % 3];
                if (a == b) continue;
                const Side key = std::minmax(a, b);
                if (faceMode) {
                    if (++uses[key] == 1) walls[key] = {a, b};
                    else walls.erase(key);
                } else if (walls.count(key) && ++uses[key] == 1) {
                    walls[key] = {b, a};
                }
            }
        }
    }
    for (auto& entry : parts) {
        auto& part = entry.second;
        if (part.walls.empty()) return false;
        for (const auto& wall : part.walls) {
            for (int id : {wall.second.a, wall.second.b}) {
                if (part.rim.count(id)) continue;
                part.rim[id] = int(part.mesh->positions.size());
                const auto point = part.mesh->positions[part.local.at(id)];
                part.mesh->positions.push_back(point);
            }
        }
    }
    for (size_t i = 0; i < faces.size(); ++i) {
        auto found = parts.find(vertices[faces[i].front()].object);
        if (found == parts.end()) continue;
        auto& part = found->second;
        const bool cap = faceMode && selection.contains(int(i));
        if (cap) part.caps[int(i)] = part.mesh->triangles.size();
        part.mesh->faceSizes.push_back(int(faceTriangles[i].size()));
        for (auto tri : faceTriangles[i]) {
            for (auto& v : tri) v = cap && part.rim.count(v) ? part.rim.at(v) : part.local.at(v);
            part.mesh->triangles.push_back(tri);
        }
    }
    for (auto& [object, part] : parts) {
        for (const auto& wall : part.walls) {
            const auto edge = wall.second;
            const int a = part.local.at(edge.a), b = part.local.at(edge.b);
            const int c = part.rim.at(edge.b), d = part.rim.at(edge.a);
            part.mesh->faceSizes.push_back(2);
            part.mesh->triangles.push_back({a, b, c});
            part.mesh->triangles.push_back({a, c, d});
        }
        step.changes.push_back({object, scene.meshState(object), {part.mesh, {}}});
    }

    scene.applyTopology(step, true);
    EditMode next;
    next.enter(scene, targets);
    next.kind = kind;
    // Preserve selection order so the active face continues to define local axes.
    std::map<std::tuple<int, size_t, size_t>, int> edgeIds;
    if (!faceMode) {
        for (size_t i = 0; i < next.edges.size(); ++i) {
            const auto e = next.edges[i];
            const auto& a = next.vertices[e.a];
            const auto& b = next.vertices[e.b];
            edgeIds[{a.object, a.indices.front(), b.indices.front()}] = int(i);
        }
    }
    for (int id : step.beforeSelection) {
        if (faceMode) {
            const int object = vertices[faces[id].front()].object;
            step.afterSelection.push_back(next.triangleFaces.at(object).at(parts.at(object).caps.at(id)));
        } else {
            const auto edge = edges[id];
            const int object = vertices[edge.a].object;
            const auto& rim = parts.at(object).rim;
            const auto ends = std::minmax(rim.at(edge.a), rim.at(edge.b));
            step.afterSelection.push_back(edgeIds.at({object, size_t(ends.first), size_t(ends.second)}));
        }
    }
    next.selectAll(step.afterSelection);
    next.extrusion = std::move(step);
    next.begin(scene);
    *this = std::move(next);
    return true;
}

void EditMode::restore(const Scene& scene, const Scene::TopologyEdit& step, bool forward)
{
    enter(scene, step.objects);
    kind = forward ? step.afterKind : step.beforeKind;
    // A deleted GLB can change the component numbering between history steps.
    std::vector<int> available;
    for (const auto& entry : bases) available.push_back(entry.first);
    if (available != step.editable) return;
    selectAll(forward ? step.afterSelection : step.beforeSelection);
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
    if (extrusion) {
        auto step = std::move(*extrusion);
        extrusion.reset();
        if (!accept || scene.edits(step.changes.front().object).empty()) {
            scene.applyTopology(step, false);
            restore(scene, step, false);
        } else scene.commitTopology(std::move(step));
    } else if (!accept) scene.applyVertices(pending, false);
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
