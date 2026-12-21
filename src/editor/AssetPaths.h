#pragma once

#include <windows.h>
#include <filesystem>

namespace editor
{
std::filesystem::path assetsDirectory();
void showError(HWND owner, const std::filesystem::path& path, const std::exception& error);
}
