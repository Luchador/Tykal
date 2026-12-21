#include "AssetPaths.h"
#include <stdexcept>

namespace editor
{
namespace fs = std::filesystem;

// Find the source tree even when launched by Explorer from build/bin/Debug.
fs::path assetsDirectory()
{
    std::wstring exe(32768, L'\0');
    const auto count = GetModuleFileNameW(nullptr, exe.data(), static_cast<DWORD>(exe.size()));
    if (!count || count == exe.size()) throw std::runtime_error("Cannot locate the editor.");
    exe.resize(count);
    const auto bin = fs::path(exe).parent_path();
    std::error_code ec;
    for (auto root : {bin, fs::current_path(ec)}) {
        while (!root.empty()) {
            if (fs::is_regular_file(root / "CMakeLists.txt", ec) &&
                fs::is_regular_file(root / "src/editor/main.cpp", ec)) {
                return root / "assets";
            }
            if (root == root.parent_path()) break;
            root = root.parent_path();
        }
    }
    return bin / "assets";
}

void showError(HWND owner, const fs::path& path, const std::exception& error)
{
    const char* message = error.what();
    std::wstring text(message, message + std::char_traits<char>::length(message));
    if (!path.empty()) text += L"\n\n" + path.wstring();
    MessageBoxW(owner, text.c_str(), L"Tykal Editor", MB_OK | MB_ICONERROR);
}
}
