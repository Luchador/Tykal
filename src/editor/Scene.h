#pragma once

#include "common/Level.h"
#include "common/Model.h"
#include <map>
#include <memory>
#include <optional>
#include <variant>

namespace editor
{
class Scene
{
public:
    struct Geometry
    {
        tykal::Primitive primitive;
        tykal::Surface surface;
    };
    // Outliner and picking IDs list imported models first, then geometry.
    const std::vector<Geometry>& geometry() const { return solids; }
    int createGeometry(const tykal::Primitive& p);
    bool refineGeometry(int index, const tykal::Primitive& p);
    using Instances = std::vector<tykal::ModelInstance>;
    const Instances& instances() const { return placed; }
    const tykal::Model* mesh(const std::filesystem::path& name) const;
    void add(const std::filesystem::path& file, tykal::math::Vec3 position);
    bool setTransform(int index, const tykal::ModelInstance& values);
    bool erase(int index);
    void load(const std::filesystem::path& directory, Instances models, std::vector<tykal::Primitive> shapes = {});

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
        int source = -1; // Restore the original selection when undoing a duplicate.
    };
    struct GeometryEdit
    {
        int index; // Relative to solids, independent of the model count.
        std::optional<tykal::Primitive> before, after;
    };
    using Change = std::variant<Edit, GeometryEdit>;
    std::vector<Change> history;
    std::vector<Geometry> solids;
    size_t cursor = 0;
    std::optional<size_t> saved = 0;
    std::optional<Edit> drag;
    bool moved() const;
    void record(Change change);
    void remove(int index);
    int replay(const Change& change, bool forward);

    Instances placed;
    std::map<std::filesystem::path, Mesh> meshes;
};
}
