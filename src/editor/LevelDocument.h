#pragma once

#include "Camera.h"
#include <windows.h>
#include <filesystem>

namespace editor
{
class LevelDocument
{
public:
    void updateTitle(HWND frame, const Camera& camera);
    bool confirmChanges(HWND frame, const Camera& camera);
    void command(HWND frame, unsigned id, Camera& camera);

private:
    std::filesystem::path file;
    Camera saved;
    bool modified = false;

    bool save(HWND frame, const Camera& camera, bool create);
    void commit(HWND frame, const std::filesystem::path& path, const Camera& camera);
};
}
