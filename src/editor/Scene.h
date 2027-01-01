#pragma once

#include "common/Level.h"
#include "common/Model.h"
#include <map>
#include <memory>
#include <optional>
#include <variant>

namespace editor
{
enum class Component { Vertex, Edge, Face };
struct GizmoDrag;

class Scene
{
public:
    struct Geometry
    {
        tykal::Primitive primitive;
        tykal::Surface surface;
    };
    // Outliner and picking IDs list imported models first, then geometry, then lights.
    const std::vector<Geometry>& geometry() const { return solids; }
    int createGeometry(const tykal::Primitive& p);
    bool refineGeometry(int index, const tykal::Primitive& p);
    int firstLight() const { return int(placed.size() + solids.size()); }
    const std::vector<tykal::Light>& lights() const { return lamps; }
    const tykal::Light* light(int index) const;
    int createLight(const tykal::Light& value);
    bool setLighting(int index, tykal::math::Vec3 color, double intensity);
    using Instances = std::vector<tykal::ModelInstance>;
    const Instances& instances() const { return placed; }
    const tykal::Model* mesh(const std::filesystem::path& name) const;
    void add(const std::filesystem::path& file, tykal::math::Vec3 position,
             const std::filesystem::path& modelRoot);
    void moveModel(const std::filesystem::path& from, const std::filesystem::path& to);
    void forgetModel(const std::filesystem::path& name);
    struct TopologyEdit
    {
        struct Change
        {
            int object;
            tykal::MeshState before, after;
        };
        std::vector<Change> changes;
        std::vector<int> objects, editable, beforeSelection, afterSelection;
        Component beforeKind = Component::Vertex, afterKind = Component::Vertex;
    };
    const tykal::MeshState& meshState(int object) const;
    void applyTopology(const TopologyEdit& edit, bool forward);
    void commitTopology(TopologyEdit edit);
    const TopologyEdit* topologyHistory(bool undoing) const;
    struct VertexChange
    {
        int object;
        size_t index;
        std::optional<tykal::math::Vec3> before, after;
    };
    using VertexBatch = std::vector<VertexChange>;
    const tykal::VertexEdits& edits(int object) const;
    const std::vector<tykal::math::Vec3>* positions(int object) const;
    void applyVertices(const VertexBatch& changes, bool forward);
    void commitVertices(VertexBatch changes);
    bool vertexHistory(bool undoing) const;
    using Pose = tykal::ObjectTransform;
    const Pose* pose(int index) const;
    std::optional<Pose> pivot(const std::vector<int>& indices) const;
    bool updateDrag(GizmoDrag& gesture, tykal::math::Vec2 mouse);
    int beginDrag(const std::vector<int>& indices, bool duplicate);
    const std::vector<int>& restoredSelection() const { return restored; }
    bool setTransform(int index, const tykal::ObjectTransform& values);
    bool erase(int index);
    void load(const std::filesystem::path& directory, Instances models, std::vector<tykal::Primitive> shapes = {},
              std::vector<tykal::Light> lights = {});

    bool canUndo() const { return cursor > 0; }
    bool canRedo() const { return cursor < history.size(); }
    bool changed() const { return saved != cursor || (drag && moved()); }
    void markSaved() { saved = cursor; }
    int undo();
    int redo();
    // Return the instance to select at each end of the drag.
    int beginDrag(int index, bool duplicate = false);
    int endDrag(bool accept);

private:
    using Instance = tykal::ModelInstance;
    using Mesh = std::shared_ptr<const tykal::Model>;
    struct Edit
    {
        int index;
        std::optional<Instance> before, after;
        Mesh geometry; // Keep deleted meshes available without rereading the GLB.
    };
    struct GeometryEdit
    {
        int index; // Relative to solids, independent of the model count.
        std::optional<tykal::Primitive> before, after;
    };
    struct LightEdit
    {
        int index; // Relative to lamps, just like GeometryEdit uses a relative index.
        std::optional<tykal::Light> before, after;
    };
    struct TransformEdit
    {
        std::vector<int> sources, targets;
        std::vector<Pose> before, after;
        size_t modelCount = 0, shapeCount = 0, lightCount = 0;
        bool duplicate = false;
    };
    using Change = std::variant<Edit, GeometryEdit, LightEdit, TransformEdit, VertexBatch, TopologyEdit>;
    std::vector<Change> history;
    std::vector<Geometry> solids;
    std::vector<tykal::Light> lamps;
    size_t cursor = 0;
    std::optional<size_t> saved = 0;
    std::optional<TransformEdit> drag;
    std::vector<int> restored;
    void appendCopies(const TransformEdit& edit);
    void restore(const TransformEdit& edit, bool forward);
    void assign(int index, const Pose& value);
    bool moved() const;
    void record(Change change);
    void remove(int index);
    int replay(const Change& change, bool forward);

    Instances placed;
    std::map<std::filesystem::path, Mesh> meshes;
};
}
