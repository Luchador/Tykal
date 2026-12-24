#pragma once

#include "common/Level.h"
#include "common/Model.h"
#include <map>
#include <memory>
#include <optional>

namespace editor
{
class Scene
{
public:
    using Instances = std::vector<tykal::ModelInstance>;
    const Instances& instances() const { return placed; }
    const tykal::Model* mesh(const std::filesystem::path& name) const;
    void add(const std::filesystem::path& file, tykal::math::Vec3 position);
    bool setTransform(int index, const tykal::ModelInstance& values);
    bool erase(int index);
    void load(const std::filesystem::path& directory, Instances models);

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
    std::vector<Edit> history;
    size_t cursor = 0;
    std::optional<size_t> saved = 0;
    std::optional<Edit> drag;
    bool moved() const;
    void record(Edit edit);
    void remove(int index);
    int replay(const Edit& edit, bool forward);

    Instances placed;
    std::map<std::filesystem::path, Mesh> meshes;
};
}
