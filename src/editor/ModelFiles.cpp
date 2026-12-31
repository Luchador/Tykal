#include "ModelFiles.h"
#include "common/AssetFolders.h"
#include "common/Model.h"
#include "common/Level.h"

#include <chrono>
#include <fstream>
#include <iterator>
#include <system_error>

namespace editor
{
namespace fs = std::filesystem;

namespace
{
std::string readBytes(const fs::path& file)
{
    std::ifstream input(file, std::ios::binary);
    if (!input) throw std::runtime_error("Cannot open level.");
    std::string data{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    if (data.size() != fs::file_size(file)) throw std::runtime_error("Incomplete level read.");
    return data;
}

struct Change
{
    fs::path file, backup, replacement;
};

void moveWithoutReplacing(const fs::path& source, const fs::path& destination)
{
#ifdef _WIN32
    if (!MoveFileW(source.c_str(), destination.c_str()))
        throw std::system_error(int(GetLastError()), std::system_category(), "Could not move model");
#else
    fs::create_hard_link(source, destination);
    try {
        fs::remove(source);
    } catch (...) {
        std::error_code ignored;
        fs::remove(destination, ignored);
        throw;
    }
#endif
}
}

fs::path checkedModelFile(const fs::path& assets, const fs::path& name)
{
    const auto file = tykal::assetPath(tykal::assetPath(assets, "models"), name);
    if (!tykal::isGlb(name))
        throw std::runtime_error("Select a GLB model.");
    if (!fs::is_regular_file(file)) throw std::runtime_error("Model file unavailable.");
    return file;
}

void moveModelFile(const fs::path& assets, const fs::path& from, const fs::path& to)
{
    const auto source = checkedModelFile(assets, from);
    if (tykal::sameAsset(from, to)) return;
    const auto destination = tykal::assetPath(assets / "models", to);
    if (to.filename() != from.filename() || !fs::is_directory(destination.parent_path()))
        throw std::runtime_error("Select a destination folder in Models.");
    if (fs::exists(destination)) throw std::runtime_error("A model with this name already exists in that folder.");

    const auto levels = tykal::assetPath(assets, "levels");
    const auto stage = assets / (".moving-" + std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    std::vector<Change> changes;
    size_t installed = 0;
    bool staged = false;
    std::error_code ignored;
    try {
        // Inspect saved bytes independently from the open scene, which may have unsaved edits.
        if (fs::exists(levels)) {
            for (fs::recursive_directory_iterator it(levels), end; it != end; ++it) {
                const auto& file = it->path();
                if (tykal::assetLink(file)) {
                    it.disable_recursion_pending();
                    continue;
                }
                auto extension = file.extension().u8string();
                for (auto& c : extension) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
                if (extension != ".lvl" || !it->is_regular_file()) continue;
                try {
                    const auto original = readBytes(file);
                    auto data = original;
                    if (!tykal::rewriteModelReferences(data, from, to)) continue;
                    if (!staged) {
                        if (!fs::create_directory(stage)) throw std::runtime_error("Could not stage asset move.");
                        staged = true;
                    }
                    const auto id = std::to_string(changes.size());
                    const auto backup = stage / "originals" / file.lexically_relative(levels);
                    fs::create_directories(backup.parent_path());
                    changes.push_back({file, backup, stage / (id + ".new")});
                    const auto& change = changes.back();
                    fs::copy_file(file, change.backup);
                    if (readBytes(change.backup) != original)
                        throw std::runtime_error("Level changed while preparing the move.");
                    std::ofstream output(change.replacement, std::ios::binary);
                    output << data;
                    output.close();
                    if (!output || readBytes(change.replacement) != data)
                        throw std::runtime_error("Could not stage updated level.");
                } catch (const std::exception& error) {
                    throw std::runtime_error("Cannot update " + file.u8string() + ": " + error.what());
                }
            }
        }
        for (const auto& change : changes) {
            if (readBytes(change.file) != readBytes(change.backup))
                throw std::runtime_error("A level was changed externally. Retry the move.");
            fs::rename(change.replacement, change.file);
            ++installed;
        }
        moveWithoutReplacing(source, destination);
    } catch (...) {
        bool recovered = true;
        while (installed) {
            const auto& change = changes[--installed];
            fs::rename(change.backup, change.file, ignored);
            if (ignored) recovered = false;
        }
        if (!recovered) throw std::runtime_error("Restore level backups from " + stage.u8string());
        if (staged) fs::remove_all(stage, ignored);
        throw;
    }
    if (staged) fs::remove_all(stage, ignored);
}
}
