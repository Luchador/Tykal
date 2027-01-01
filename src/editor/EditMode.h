#pragma once

#include "Gizmo.h"
#include "Scene.h"
#include "Selection.h"
#include <set>

namespace editor
{
// Component IDs are transient. Rebuild them after a topology change.
class EditMode
{
public:
    struct Vertex
    {
        int object;
        std::vector<size_t> indices;
    };
    struct Edge { int a, b; };
    std::vector<Vertex> vertices;
    std::vector<Edge> edges;
    std::vector<std::vector<int>> faces;
    std::map<int, std::vector<int>> triangleFaces;
    ObjectSelection selection;
    Component kind = Component::Vertex;

    bool enter(const Scene& scene, const std::vector<int>& objects);
    bool active() const { return !bases.empty(); }
    void setKind(Component type);
    void select(int id, bool toggle);
    Vec3 world(const Scene& scene, int id) const;
    std::optional<tykal::ObjectTransform> pivot(const Scene& scene) const;
    bool deleteSelected(Scene& scene);
    bool canFill() const;
    const wchar_t* fillFace(Scene& scene); // Null on success, otherwise a user-facing explanation.
    bool extrude(Scene& scene);
    void restore(const Scene& scene, const Scene::TopologyEdit& step, bool forward);
    void begin(const Scene& scene);
    void update(Scene& scene, GizmoDrag& gesture, tykal::math::Vec2 mouse);
    void finish(Scene& scene, bool accept);

private:
    std::vector<int> targets;
    std::vector<std::vector<std::array<int, 3>>> faceTriangles;
    std::optional<Scene::TopologyEdit> extrusion;
    Scene::TopologyEdit startEdit() const;
    using Triangle = std::array<int, 3>;
    std::shared_ptr<tykal::Surface> rebuild(const Scene& scene, int object,
        const std::set<int>& removed, const std::vector<Triangle>& fill) const;
    void selectAll(const std::vector<int>& ids);
    void gatherVertices();
    std::set<int> selectedVertices;
    Scene::VertexBatch pending;
    std::vector<Vec3> original;
    std::map<int, tykal::math::Transform> bases;
};
}
