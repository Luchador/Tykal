#include "EditMode.h"
#include <numeric>

namespace editor
{
namespace
{
using namespace tykal::math;
using Side = std::pair<int, int>;
using Triangle = std::array<int, 3>;

Side side(int a, int b) { return std::minmax(a, b); }

// Triangle diagonals occur twice inside a logical face. Only the perimeter
// participates in edge deletion, loop matching and loose-edge storage.
std::set<Side> boundary(const std::vector<Triangle>& triangles)
{
    std::set<Side> result;
    for (const auto& tri : triangles) {
        for (int i = 0; i < 3; ++i) {
            const auto key = side(tri[i], tri[(i + 1) % 3]);
            if (!result.insert(key).second) result.erase(key);
        }
    }
    return result;
}

using Links = std::map<int, std::vector<int>>;

// Walk a single chain or cycle regardless of the order in which edges were clicked.
std::vector<int> walk(const Links& links, int first)
{
    int ends = 0;
    for (const auto& [id, neighbours] : links) {
        if (neighbours.size() > 2) return {};
        if (neighbours.size() == 1) {
            first = id;
            ++ends;
        }
    }
    if ((ends && ends != 2) || !links.count(first)) return {};
    int previous = -1, current = first;
    std::vector<int> loop;
    do {
        loop.push_back(current);
        const auto& neighbours = links.at(current);
        int next = neighbours.front();
        if (previous == next) {
            if (neighbours.size() == 1) break;
            next = neighbours.back();
        }
        previous = current;
        current = next;
    } while (current != first);
    if (loop.size() != links.size()) return {};
    return loop;
}

// Project along the dominant normal axis for the 2D tests. Ear clipping
// keeps concave outlines intact and preserves the original 3D coordinates.
std::vector<Triangle> triangulate(const std::vector<int>& loop, const std::vector<Vec3>& points)
{
    const size_t n = loop.size();
    Vec3 area{};
    double extent = 0;
    for (size_t i = 0; i < n; ++i) {
        const auto delta = points[i] - points.front();
        area = area + cross(delta, points[(i + 1) % n] - points.front());
        extent = std::max(extent, lengthSquared(delta));
    }
    const double tolerance = extent * 1e-12;
    if (!(length(area) > tolerance)) return {};
    const auto x = std::abs(area.x), y = std::abs(area.y), z = std::abs(area.z);
    std::vector<Vec2> plane;
    for (auto p : points)
        plane.push_back(x >= y && x >= z ? Vec2{p.y, p.z} : y >= z ? Vec2{p.z, p.x} : Vec2{p.x, p.y});
    const double sign = (x >= y && x >= z ? area.x : y >= z ? area.y : area.z) > 0 ? 1 : -1;
    const auto turn = [&](size_t a, size_t b, size_t c) {
        return sign * cross(plane[b] - plane[a], plane[c] - plane[a]);
    };
    const auto straddles = [&](size_t a, size_t b, size_t c, size_t d) {
        const double u = turn(a, b, c), v = turn(a, b, d);
        return (u <= tolerance && v >= -tolerance) || (v <= tolerance && u >= -tolerance);
    };
    for (size_t a = 0; a < n; ++a) {
        const auto b = (a + 1) % n;
        if (distanceSquared(plane[a], plane[b]) <= tolerance * 1e-12) return {};
        for (size_t c = a + 1; c < n; ++c) {
            const auto d = (c + 1) % n;
            if (c == b || d == a) continue;
            const auto apart = [&](double Vec2::*axis) {
                return std::max(plane[a].*axis, plane[b].*axis) < std::min(plane[c].*axis, plane[d].*axis) ||
                       std::max(plane[c].*axis, plane[d].*axis) < std::min(plane[a].*axis, plane[b].*axis);
            };
            if (!apart(&Vec2::x) && !apart(&Vec2::y) &&
                straddles(a, b, c, d) && straddles(c, d, a, b)) return {};
        }
    }
    std::vector<Triangle> result;
    std::vector<size_t> ring(n);
    std::iota(ring.begin(), ring.end(), size_t(0));
    while (ring.size() >= 3) {
        bool clipped = false;
        for (size_t i = 0; i < ring.size(); ++i) {
            const auto a = ring[(i + ring.size() - 1) % ring.size()];
            const auto b = ring[i], c = ring[(i + 1) % ring.size()];
            if (turn(a, b, c) <= tolerance) continue;
            bool blocked = false;
            for (auto v : ring) {
                if (v == a || v == b || v == c) continue;
                if (turn(a, b, v) >= -tolerance && turn(b, c, v) >= -tolerance &&
                    turn(c, a, v) >= -tolerance) {
                    blocked = true;
                    break;
                }
            }
            if (blocked) continue;
            result.push_back({loop[a], loop[b], loop[c]});
            ring.erase(ring.begin() + i);
            clipped = true;
            break;
        }
        if (!clipped) return {};
    }
    return result;
}
}

Scene::TopologyEdit EditMode::startEdit() const
{
    Scene::TopologyEdit step;
    step.objects = targets;
    for (const auto& entry : bases) step.editable.push_back(entry.first);
    step.beforeKind = step.afterKind = kind;
    step.beforeSelection = selection.indices();
    return step;
}

std::shared_ptr<tykal::Surface> EditMode::rebuild(const Scene& scene, int object,
    const std::set<int>& removed, const std::vector<Triangle>& fill) const
{
    auto mesh = std::make_shared<tykal::Surface>();
    const auto& edits = scene.edits(object);
    const auto& points = *scene.positions(object);
    std::map<int, int> local;
    for (size_t i = 0; i < vertices.size(); ++i) {
        if (vertices[i].object != object) continue;
        if (fill.empty() && kind == Component::Vertex && selection.contains(int(i))) continue;
        const auto index = vertices[i].indices.front();
        local[int(i)] = int(mesh->positions.size());
        const auto value = edits.find(index);
        mesh->positions.push_back(value == edits.end() ? points[index] : value->second);
    }

    std::set<Side> loose;
    for (size_t i = 0; i < edges.size(); ++i) {
        const auto edge = edges[i];
        if (fill.empty() && kind == Component::Edge && selection.contains(int(i))) continue;
        if (local.count(edge.a) && local.count(edge.b)) loose.insert(side(edge.a, edge.b));
    }
    const auto append = [&](const std::vector<Triangle>& triangles) {
        for (auto key : boundary(triangles)) loose.erase(key);
        mesh->faceSizes.push_back(int(triangles.size()));
        for (auto tri : triangles) {
            for (auto& v : tri) v = local.at(v);
            mesh->triangles.push_back(tri);
        }
    };
    for (size_t i = 0; i < faces.size(); ++i)
        if (vertices[faces[i].front()].object == object && !removed.count(int(i))) append(faceTriangles[i]);
    if (!fill.empty()) append(fill);
    for (auto [a, b] : loose) mesh->looseEdges.push_back({local.at(a), local.at(b)});
    return mesh;
}

bool EditMode::deleteSelected(Scene& scene)
{
    if (selection.active() < 0 || extrusion || !pending.empty()) return false;
    auto step = startEdit();
    std::set<int> objects, removed;
    std::set<Side> cut;
    for (int id : selectedVertices) objects.insert(vertices[id].object);
    if (kind == Component::Edge)
        for (int id : selection.indices()) cut.insert(side(edges[id].a, edges[id].b));
    for (size_t i = 0; i < faces.size(); ++i) {
        if (kind == Component::Face) {
            if (selection.contains(int(i))) removed.insert(int(i));
        } else if (kind == Component::Vertex) {
            for (int id : faces[i]) if (selection.contains(id)) removed.insert(int(i));
        } else {
            for (auto key : boundary(faceTriangles[i])) if (cut.count(key)) removed.insert(int(i));
        }
    }
    for (int object : objects)
        step.changes.push_back({object, scene.meshState(object), {rebuild(scene, object, removed, {}), {}}});
    scene.applyTopology(step, true);
    restore(scene, step, true);
    scene.commitTopology(std::move(step));
    return true;
}

bool EditMode::canFill() const
{
    return !extrusion && pending.empty() && kind != Component::Face && selectedVertices.size() >= 3;
}

const wchar_t* EditMode::fillFace(Scene& scene)
{
    if (!canFill()) return L"Select at least three vertices or a chain of edges.";
    const int object = vertices[*selectedVertices.begin()].object;
    for (int id : selectedVertices)
        if (vertices[id].object != object) return L"Select components on a single object.";

    Links links;
    for (size_t i = 0; i < edges.size(); ++i) {
        auto [a, b] = edges[i];
        if (kind == Component::Edge && !selection.contains(int(i))) continue;
        if (!selectedVertices.count(a) || !selectedVertices.count(b)) continue;
        links[a].push_back(b);
        links[b].push_back(a);
    }
    const int start = kind == Component::Vertex ? selection.indices().front() : edges[selection.indices().front()].a;
    auto loop = walk(links, start);
    if (kind == Component::Vertex) {
        if (loop.size() != selectedVertices.size()) loop = selection.indices();
    } else if (loop.empty() && selection.indices().size() == 2) {
        // Bridge two opposite edges with the shorter pair of connecting sides.
        const auto [a, b] = edges[selection.indices()[0]];
        auto [c, d] = edges[selection.indices()[1]];
        const auto span = [&](int i, int j) { return distance(world(scene, i), world(scene, j)); };
        if (span(b, c) + span(a, d) > span(b, d) + span(a, c)) std::swap(c, d);
        loop = {a, b, c, d};
    }
    if (loop.size() != selectedVertices.size()) return L"Select one unbranched chain or a single edge loop.";

    // Match winding to the adjacent surfaces so Local Y points out of the hole.
    std::map<Side, int> directions;
    for (size_t i = 0; i < faces.size(); ++i) {
        if (vertices[faces[i].front()].object != object) continue;
        std::set<int> rim;
        for (auto [a, b] : boundary(faceTriangles[i])) {
            rim.insert(a);
            rim.insert(b);
        }
        if (rim == selectedVertices) return L"That face already exists.";
        for (const auto& tri : faceTriangles[i]) {
            for (int j = 0; j < 3; ++j) {
                const int a = tri[j], b = tri[(j + 1) % 3];
                if (selectedVertices.count(a) && selectedVertices.count(b))
                    directions[side(a, b)] += a < b ? 1 : -1;
            }
        }
    }
    int winding = 0;
    for (size_t i = 0; i < loop.size(); ++i) {
        const int a = loop[i], b = loop[(i + 1) % loop.size()];
        winding += directions[side(a, b)] * (a < b ? 1 : -1);
    }
    if (winding > 0) std::reverse(loop.begin(), loop.end());
    std::vector<Vec3> points;
    for (int id : loop) points.push_back(world(scene, id));
    const auto triangles = triangulate(loop, points);
    if (triangles.empty()) return L"Select a face outline with no crossings or overlapping vertices.";

    auto step = startEdit();
    step.afterKind = Component::Face;
    step.changes.push_back({object, scene.meshState(object), {rebuild(scene, object, {}, triangles), {}}});
    scene.applyTopology(step, true);
    restore(scene, step, true);
    step.afterSelection.push_back(triangleFaces.at(object).back());
    select(step.afterSelection.front(), false);
    scene.commitTopology(std::move(step));
    return nullptr;
}
}
