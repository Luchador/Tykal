#pragma once

#include "Camera.h"
#include "Scene.h"
#include <windows.h>
#include <filesystem>

namespace editor
{
class LevelDocument
{
public:
    const Scene& scene() const { return current; }
    int createGeometry(const tykal::Primitive& p) { return current.createGeometry(p); }
    bool refineGeometry(int index, const tykal::Primitive& p) { return current.refineGeometry(index, p); }
    int beginDrag(int index, bool duplicate) { return current.beginDrag(index, duplicate); }
    int endDrag(bool accept) { return current.endDrag(accept); }
    int undo() { return current.undo(); }
    int redo() { return current.redo(); }
    bool place(HWND frame, const std::filesystem::path& model, Vec3 position, const Camera& camera);
    void updateTitle(HWND frame, const Camera& camera);
    bool confirmChanges(HWND frame, const Camera& camera);
    bool setTransform(int index, const tykal::ModelInstance& values);
    bool erase(HWND frame, int index, const Camera& camera);
    // True only when a new or opened scene replaces the current one.
    bool command(HWND frame, unsigned id, Camera& camera);

private:
    std::filesystem::path file;
    Scene current;
    Camera saved;
    bool modified = false;

    bool save(HWND frame, const Camera& camera, bool create);
    void commit(HWND frame, const std::filesystem::path& path, const Camera& camera);
};
}
