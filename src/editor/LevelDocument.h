#pragma once

#include "EditMode.h"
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
    int createLight(const tykal::Light& light) { return current.createLight(light); }
    bool setLighting(int index, Vec3 color, double intensity) { return current.setLighting(index, color, intensity); }
    int createGeometry(const tykal::Primitive& p) { return current.createGeometry(p); }
    bool refineGeometry(int index, const tykal::Primitive& p) { return current.refineGeometry(index, p); }
    bool deleteSelected(EditMode& edit) { return edit.deleteSelected(current); }
    const wchar_t* fillFace(EditMode& edit) { return edit.fillFace(current); }
    bool extrude(EditMode& edit) { return edit.extrude(current); }
    void preview(EditMode& edit, GizmoDrag& gesture, tykal::math::Vec2 mouse) { edit.update(current, gesture, mouse); }
    void finish(EditMode& edit, bool accept) { edit.finish(current, accept); }
    int beginDrag(const std::vector<int>& indices, bool duplicate) { return current.beginDrag(indices, duplicate); }
    bool updateDrag(GizmoDrag& drag, tykal::math::Vec2 mouse) { return current.updateDrag(drag, mouse); }
    int endDrag(bool accept) { return current.endDrag(accept); }
    int undo() { return current.undo(); }
    int redo() { return current.redo(); }
    bool moveModel(HWND frame, const std::filesystem::path& source, const std::filesystem::path& folder);
    bool deleteModel(HWND frame, const std::filesystem::path& source);
    bool place(HWND frame, const std::filesystem::path& model, Vec3 position, const Camera& camera);
    void updateTitle(HWND frame, const Camera& camera);
    bool confirmChanges(HWND frame, const Camera& camera);
    bool setTransform(int index, const tykal::ObjectTransform& values);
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
