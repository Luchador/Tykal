#pragma once

#include "common/Level.h"
#include "common/Model.h"
#include <map>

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

private:
    Instances placed;
    std::map<std::filesystem::path, tykal::Model> meshes;
};
}
