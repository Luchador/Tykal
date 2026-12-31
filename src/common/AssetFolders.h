#pragma once

#include <algorithm>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#endif

namespace tykal
{
// Check one Windows filename component, including when reading levels on other hosts.
inline bool validAssetName(const std::filesystem::path& name)
{
    auto text = name.u8string();
    if (text.empty() || text.back() == '.' || text.back() == ' ' ||
        text.find_first_of("<>:\"/\\|?*") != std::string::npos) return false;
    for (unsigned char c : text) if (c < 32) return false;
    auto base = text.substr(0, text.find('.'));
    while (!base.empty() && base.back() == ' ') base.pop_back();
    for (auto& c : base) if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
    if (base == "CON" || base == "PRN" || base == "AUX" || base == "NUL" ||
        base == "CONIN$" || base == "CONOUT$") return false;
    if (base.compare(0, 3, "COM") == 0 || base.compare(0, 3, "LPT") == 0) {
        const auto suffix = base.substr(3);
        if ((suffix.size() == 1 && suffix[0] >= '0' && suffix[0] <= '9') ||
            suffix == u8"\u00b9" || suffix == u8"\u00b2" || suffix == u8"\u00b3") return false;
    }
    return true;
}

inline bool validAssetPath(const std::filesystem::path& relative)
{
    if (relative.empty() || relative.has_root_path()) return false;
    for (const auto& part : relative) if (!validAssetName(part)) return false;
    return true;
}

// Level files use forward slashes. Windows paths can also use backslashes and
// different letter casing for the same model.
inline bool sameAsset(const std::filesystem::path& a, const std::filesystem::path& b)
{
#ifdef _WIN32
    const auto left = a.generic_wstring(), right = b.generic_wstring();
    return CompareStringOrdinal(left.c_str(), -1, right.c_str(), -1, TRUE) == CSTR_EQUAL;
#else
    return a == b;
#endif
}

inline bool assetLink(const std::filesystem::path& path)
{
#ifdef _WIN32
    // Junctions can also redirect an asset folder outside the project.
    const DWORD flags = GetFileAttributesW(path.c_str());
    return flags != INVALID_FILE_ATTRIBUTES && (flags & FILE_ATTRIBUTE_REPARSE_POINT);
#else
    return std::filesystem::is_symlink(path);
#endif
}

// Recheck each component before opening a previously selected folder or a saved model.
inline std::filesystem::path assetPath(const std::filesystem::path& root,
                                       const std::filesystem::path& relative)
{
    if (!relative.empty() && !validAssetPath(relative)) throw std::runtime_error("Invalid asset path.");
    auto result = root;
    if (assetLink(root)) throw std::runtime_error("Linked asset directories are not supported.");
    for (const auto& part : relative) {
        result /= part;
        if (assetLink(result)) throw std::runtime_error("Linked assets are not supported.");
    }
    return result;
}

inline std::filesystem::path createAssetFolder(const std::filesystem::path& root,
                                               const std::filesystem::path& parent,
                                               const std::filesystem::path& name)
{
    if (!validAssetName(name)) throw std::invalid_argument("Enter a valid Windows folder name without a path.");
    const auto directory = assetPath(root, parent);
    if (parent.empty()) std::filesystem::create_directories(root);
    if (!std::filesystem::create_directory(directory / name))
        throw std::runtime_error("That folder already exists. Choose another name.");
    return parent / name;
}

inline std::vector<std::filesystem::path> assetFolders(const std::filesystem::path& root,
                                                       const std::filesystem::path& parent)
{
    namespace fs = std::filesystem;
    std::vector<fs::path> result;
    const auto directory = assetPath(root, parent);
    if (fs::exists(directory)) {
        for (const auto& entry : fs::directory_iterator(directory, fs::directory_options::skip_permission_denied)) {
            std::error_code ec;
            if (!assetLink(entry.path()) && entry.is_directory(ec) && validAssetName(entry.path().filename()))
                result.push_back(parent / entry.path().filename());
        }
    }
    std::sort(result.begin(), result.end());
    return result;
}
}
