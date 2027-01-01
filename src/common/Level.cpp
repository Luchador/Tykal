#include "common/AssetFolders.h"
#include "Level.h"
#include "math/Angles.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cwctype>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <stdexcept>

#ifdef _WIN32
#include <windows.h>
#endif

namespace tykal
{
namespace fs = std::filesystem;

namespace
{
std::wstring uppercase(std::wstring text);

void validate(const Level& level)
{
    const auto checkEdits = [](const VertexEdits& edits, size_t limit) {
        for (const auto& [index, point] : edits)
            if (index >= limit || !std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z))
                throw std::runtime_error("Invalid vertex edit.");
    };
    const auto checkMesh = [&](const MeshState& state, size_t originalCount) {
        if (!state.custom) {
            checkEdits(state.edits, originalCount);
            return;
        }
        const auto& surface = *state.custom;
        const auto count = surface.positions.size();
        if (count > INT32_MAX || surface.looseEdges.size() > INT32_MAX)
            throw std::runtime_error("Invalid custom surface.");
        for (const auto& p : surface.positions)
            if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z))
                throw std::runtime_error("Invalid surface position.");
        size_t remaining = surface.triangles.size();
        for (int size : surface.faceSizes) {
            if (size <= 0 || size_t(size) > remaining) throw std::runtime_error("Invalid face size.");
            remaining -= size;
        }
        if (remaining) throw std::runtime_error("Incomplete surface.");
        for (const auto& triangle : surface.triangles)
            for (int index : triangle)
                if (index < 0 || size_t(index) >= count) throw std::runtime_error("Invalid surface index.");
        for (const auto& edge : surface.looseEdges) {
            if (edge[0] == edge[1] || size_t(edge[0]) >= count || size_t(edge[1]) >= count)
                throw std::runtime_error("Invalid loose edge.");
        }
        checkEdits(state.edits, count);
    };
    for (const auto& model : level.models) checkMesh(model, UINT32_MAX);
    for (const auto& primitive : level.geometry) {
        if (!primitive.valid()) throw std::runtime_error("Invalid level geometry.");
        checkMesh(primitive, primitive.custom || primitive.edits.empty() ? 0 :
                  buildLocalSurface(primitive).positions.size());
    }
    if (!validLights(level.lights)) throw std::runtime_error("Invalid light settings or too many lights.");
    for (const auto& instance : level.models) {
        const auto& name = instance.filename;
        if (!validAssetPath(name) || uppercase(name.extension().wstring()) != L".GLB" ||
            !instance.validTransform()) {
            throw std::runtime_error("Invalid model filename or transform.");
        }
    }
    const auto& eye = level.editorEye;
    if (!std::isfinite(eye.x) || !std::isfinite(eye.y) || !std::isfinite(eye.z) ||
        !std::isfinite(level.editorYaw) || !std::isfinite(level.editorPitch) ||
        std::abs(level.editorPitch) > math::radians(89)) {
        throw std::runtime_error("Invalid camera coordinates or angles.");
    }
}

std::wstring uppercase(std::wstring text)
{
    for (auto& c : text) c = std::towupper(c);
    return text;
}
}

std::wstring levelFilename(std::wstring name)
{
    if (name.size() >= 4 && uppercase(name.substr(name.size() - 4)) == L".LVL") {
        name.resize(name.size() - 4);
    }
    if (name.empty() || name.size() > 251 || name.front() == L' ' || name.back() == L' ' ||
        name.back() == L'.' || name.find_first_of(L"<>:\"/\\|?*") != std::wstring::npos) {
        throw std::invalid_argument("Enter a valid level name without a folder path.");
    }
    for (auto c : name) {
        if (c < 32) throw std::invalid_argument("Invalid character in level name.");
    }
    auto base = uppercase(name.substr(0, name.find(L'.')));
    while (!base.empty() && base.back() == L' ') base.pop_back();
    if (base == L"CON" || base == L"PRN" || base == L"AUX" || base == L"NUL" ||
        base == L"CONIN$" || base == L"CONOUT$" ||
        (base.size() == 4 && (base.substr(0, 3) == L"COM" || base.substr(0, 3) == L"LPT") &&
         std::wstring(L"0123456789\u00b9\u00b2\u00b3").find(base.back()) != std::wstring::npos)) {
        throw std::invalid_argument("This name is reserved by Windows.");
    }
    return name + L".lvl";
}

namespace
{
struct ModelToken
{
    std::streamoff begin, end;
};

Level parseLevel(std::istream& input, std::vector<ModelToken>* tokens)
{
    input.imbue(std::locale::classic());
    if (!input) throw std::runtime_error("Could not open the level file.");
    std::string magic, tag;
    int version;
    if (!(input >> std::setw(32) >> magic >> version) || magic != "TYKAL_LEVEL") {
        throw std::runtime_error("This is not a Tykal level.");
    }
    if (version < 1 || version > 10) throw std::runtime_error("Unsupported level format version.");

    Level result{};
    auto& eye = result.editorEye;
    if (!(input >> std::setw(32) >> tag >> eye.x >> eye.y >> eye.z >>
          result.editorYaw >> result.editorPitch) || tag != "editor_camera") {
        throw std::runtime_error("Missing or invalid editor camera.");
    }
    if (version >= 2) {
        size_t count;
        if (!(input >> std::setw(32) >> tag >> count) || tag != "models") {
            throw std::runtime_error("Missing model count.");
        }
        for (size_t i = 0; i < count; ++i) {
            std::string name;
            math::Vec3 p;
            if (!(input >> std::setw(32) >> tag >> std::ws) || tag != "model")
                throw std::runtime_error("Invalid model record.");
            ModelToken token{};
            if (tokens) token.begin = input.tellg();
            if (!(input >> std::quoted(name))) throw std::runtime_error("Invalid model filename.");
            if (tokens) {
                token.end = input.tellg();
                tokens->push_back(token);
            }
            if (!(input >> p.x >> p.y >> p.z)) throw std::runtime_error("Invalid model position.");
            ModelInstance model{fs::u8path(name), p};
            auto& r = model.rotationDegrees;
            auto& s = model.scale;
            if (version >= 3 && !(input >> r.x >> r.y >> r.z >> s.x >> s.y >> s.z)) {
                throw std::runtime_error("Missing or invalid model rotation or scale.");
            }
            auto& h = model.shear;
            if (version >= 4 && !(input >> h.x >> h.y >> h.z)) {
                throw std::runtime_error("Missing or invalid model shear.");
            }
            result.models.push_back(std::move(model));
        }
    }
    if (version >= 5) {
        size_t count;
        if (!(input >> std::setw(32) >> tag >> count) || tag != "geometry") {
            throw std::runtime_error("Missing geometry count.");
        }
        for (size_t i = 0; i < count; ++i) {
            Primitive p;
            auto& t = p.transform;
            int shape;
            if (!(input >> std::setw(32) >> tag >> shape >> t.position.x >> t.position.y >> t.position.z
                        >> p.size >> p.height >> p.segments >> p.rings) ||
                tag != "primitive" || shape < 0 || shape >= int(Shape::Count)) {
                throw std::runtime_error("Invalid geometry record.");
            }
            p.shape = static_cast<Shape>(shape);
            if (version == 5) {
                // Legacy files stored the base of an upright, unscaled shape.
                t.position = t.position + p.centreOffset();
            } else if (!(input >> t.rotationDegrees.x >> t.rotationDegrees.y >> t.rotationDegrees.z
                               >> t.scale.x >> t.scale.y >> t.scale.z >> t.shear.x >> t.shear.y >> t.shear.z)) {
                throw std::runtime_error("Missing or invalid geometry transform.");
            }
            result.geometry.push_back(p);
        }
    }
    if (version >= 7) {
        size_t count;
        if (!(input >> std::setw(32) >> tag >> count) || tag != "lights" || count > 3)
            throw std::runtime_error("Invalid light count.");
        for (size_t i = 0; i < count; ++i) {
            Light light;
            auto& p = light.transform.position;
            auto& r = light.transform.rotationDegrees;
            auto& c = light.color;
            if (!(input >> std::setw(32) >> tag >> p.x >> p.y >> p.z >> r.x >> r.y >> r.z
                        >> c.x >> c.y >> c.z >> light.intensity) ||
                (tag != "directional" && tag != "ambient"))
                throw std::runtime_error("Invalid light record.");
            light.type = tag == "ambient" ? LightType::Ambient : LightType::Directional;
            result.lights.push_back(light);
        }
    }
    if (version >= 8) {
        size_t count;
        if (!(input >> std::setw(32) >> tag >> count) || tag != "vertices")
            throw std::runtime_error("Missing vertex edits.");
        for (size_t i = 0; i < count; ++i) {
            size_t object, index;
            math::Vec3 point;
            if (!(input >> std::setw(32) >> tag >> object >> index >> point.x >> point.y >> point.z) ||
                tag != "vertex" || object >= result.models.size() + result.geometry.size())
                throw std::runtime_error("Invalid vertex record.");
            auto& edits = object < result.models.size() ? result.models[object].edits :
                result.geometry[object - result.models.size()].edits;
            if (!edits.emplace(index, point).second) throw std::runtime_error("Duplicate vertex edit.");
        }
    }
    if (version >= 9) {
        size_t count;
        const auto objects = result.models.size() + result.geometry.size();
        if (!(input >> std::setw(32) >> tag >> count) || tag != "surfaces" || count > objects)
            throw std::runtime_error("Invalid surface count.");
        for (size_t i = 0; i < count; ++i) {
            size_t object, points, faces;
            if (!(input >> std::setw(32) >> tag >> object >> points >> faces) || tag != "surface" ||
                object >= objects || points > INT32_MAX || faces > INT32_MAX)
                throw std::runtime_error("Invalid custom surface.");
            auto& slot = object < result.models.size() ? result.models[object].custom :
                         result.geometry[object - result.models.size()].custom;
            if (slot) throw std::runtime_error("Duplicate custom surface.");
            auto mesh = std::make_shared<Surface>();
            for (size_t v = 0; v < points; ++v) {
                math::Vec3 p;
                if (!(input >> p.x >> p.y >> p.z)) throw std::runtime_error("Missing surface vertex.");
                mesh->positions.push_back(p);
            }
            for (size_t j = 0; j < faces; ++j) {
                int size;
                if (!(input >> std::setw(32) >> tag >> size) || tag != "face" || size < 1)
                    throw std::runtime_error("Invalid surface face.");
                mesh->faceSizes.push_back(size);
                for (int k = 0; k < size; ++k) {
                    std::array<int, 3> tri{};
                    if (!(input >> tri[0] >> tri[1] >> tri[2])) throw std::runtime_error("Missing triangle.");
                    mesh->triangles.push_back(tri);
                }
            }
            if (version >= 10) {
                size_t edges;
                if (!(input >> std::setw(32) >> tag >> edges) || tag != "edges" || edges > INT32_MAX)
                    throw std::runtime_error("Invalid loose edge count.");
                for (size_t j = 0; j < edges; ++j) {
                    std::array<int, 2> edge{};
                    if (!(input >> edge[0] >> edge[1])) throw std::runtime_error("Missing loose edge.");
                    mesh->looseEdges.push_back(edge);
                }
            } else if (mesh->positions.empty() || mesh->triangles.empty()) {
                throw std::runtime_error("Empty version 9 surface.");
            }
            slot = std::move(mesh);
        }
    }
    input >> std::ws;
    if (input.bad() || !input.eof()) throw std::runtime_error("Unexpected level data.");
    validate(result);
    return result;
}

}

Level readLevel(const fs::path& file)
{
    std::ifstream input(file);
    return parseLevel(input, nullptr);
}

bool rewriteModelReferences(std::string& bytes, const fs::path& from, const fs::path& to)
{
    if (!validAssetPath(to) || uppercase(to.extension().wstring()) != L".GLB")
        throw std::runtime_error("Invalid destination model path.");
    std::istringstream input(bytes);
    std::vector<ModelToken> tokens;
    const auto level = parseLevel(input, &tokens);
    std::ostringstream quoted;
    quoted << std::quoted(to.generic_u8string());
    const auto replacement = quoted.str();
    // Leave camera precision, whitespace, unrelated records and older versions alone.
    std::string result;
    size_t cursor = 0;
    for (size_t i = 0; i < tokens.size(); ++i) {
        if (!sameAsset(level.models[i].filename, from)) continue;
        const auto& token = tokens[i];
        if (token.begin < 0 || token.end <= token.begin || size_t(token.end) > bytes.size())
            throw std::runtime_error("Invalid model record offsets.");
        result.append(bytes, cursor, size_t(token.begin) - cursor);
        result += replacement;
        cursor = size_t(token.end);
    }
    if (!cursor) return false;
    result.append(bytes, cursor);
    bytes.swap(result);
    return true;
}

void writeLevel(const fs::path& file, const Level& level, SaveMode mode)
{
    validate(level);
    const auto directory = file.parent_path();
    if (!directory.empty()) fs::create_directories(directory);
    // Stage beside the destination. Never truncate an existing level during a save.
    const auto stage = directory / (".saving-" + std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directory(stage)) throw std::runtime_error("Could not stage the level. Please retry.");
    const auto temp = stage / "level.tmp";
    std::error_code ignored;
    try {
        std::ofstream out(temp, std::ios::binary);
        out.imbue(std::locale::classic());
        size_t editCount = 0;
        for (const auto& m : level.models) editCount += m.edits.size();
        for (const auto& p : level.geometry) editCount += p.edits.size();
        size_t surfaceCount = 0;
        bool storeEdges = false;
        const auto inspect = [&](const MeshState& state) {
            if (!state.custom) return;
            ++surfaceCount;
            if (!state.custom->looseEdges.empty() || state.custom->triangles.empty()) storeEdges = true;
        };
        for (const auto& m : level.models) inspect(m);
        for (const auto& p : level.geometry) inspect(p);
        const bool lightSection = surfaceCount || editCount || !level.lights.empty();
        const bool shear = lightSection || !level.geometry.empty() || std::any_of(level.models.begin(), level.models.end(), [](const auto& m) {
            return m.shear.x != 0 || m.shear.y != 0 || m.shear.z != 0;
        });
        out << std::setprecision(std::numeric_limits<double>::max_digits10)
            << "TYKAL_LEVEL " << (storeEdges ? 10 : surfaceCount ? 9 : editCount ? 8 : lightSection ? 7 : !level.geometry.empty() ? 6 : shear ? 4 : 3) << "\neditor_camera " << level.editorEye.x << ' ' << level.editorEye.y
            << ' ' << level.editorEye.z << ' ' << level.editorYaw << ' ' << level.editorPitch << '\n';
        out << "models " << level.models.size() << '\n';
        for (const auto& model : level.models) {
            const auto& p = model.position;
            const auto& r = model.rotationDegrees;
            const auto& s = model.scale;
            out << "model " << std::quoted(model.filename.generic_u8string()) << ' '
                << p.x << ' ' << p.y << ' ' << p.z << ' '
                << r.x << ' ' << r.y << ' ' << r.z << ' '
                << s.x << ' ' << s.y << ' ' << s.z;
            if (shear) out << ' ' << model.shear.x << ' ' << model.shear.y << ' ' << model.shear.z;
            out << '\n';
        }
        if (lightSection || !level.geometry.empty()) {
            out << "geometry " << level.geometry.size() << '\n';
            for (const auto& p : level.geometry) {
                const auto& t = p.transform;
                out << "primitive " << int(p.shape) << ' ' << t.position.x << ' ' << t.position.y << ' '
                    << t.position.z << ' ' << p.size << ' ' << p.height << ' ' << p.segments << ' '
                    << p.rings << ' ' << t.rotationDegrees.x << ' ' << t.rotationDegrees.y << ' '
                    << t.rotationDegrees.z << ' ' << t.scale.x << ' ' << t.scale.y << ' ' << t.scale.z
                    << ' ' << t.shear.x << ' ' << t.shear.y << ' ' << t.shear.z << '\n';
            }
        }
        if (lightSection) {
            out << "lights " << level.lights.size() << '\n';
            for (const auto& light : level.lights) {
                const auto& p = light.transform.position;
                const auto& r = light.transform.rotationDegrees;
                const auto& c = light.color;
                out << (light.type == LightType::Ambient ? "ambient " : "directional ")
                    << p.x << ' ' << p.y << ' ' << p.z << ' ' << r.x << ' ' << r.y << ' ' << r.z << ' '
                    << c.x << ' ' << c.y << ' ' << c.z << ' ' << light.intensity << '\n';
            }
        }
        if (editCount || surfaceCount) {
            out << "vertices " << editCount << '\n';
            size_t object = 0;
            const auto writeEdits = [&](const VertexEdits& edits) {
                for (const auto& [index, p] : edits)
                    out << "vertex " << object << ' ' << index << ' ' << p.x << ' ' << p.y << ' ' << p.z << '\n';
                ++object;
            };
            for (const auto& m : level.models) writeEdits(m.edits);
            for (const auto& p : level.geometry) writeEdits(p.edits);
        }
        if (surfaceCount) {
            out << "surfaces " << surfaceCount << '\n';
            size_t object = 0;
            const auto writeSurface = [&](const MeshState& state) {
                const auto id = object++;
                if (!state.custom) return;
                const auto& mesh = *state.custom;
                out << "surface " << id << ' ' << mesh.positions.size() << ' ' << mesh.faceSizes.size() << '\n';
                for (auto p : mesh.positions) out << p.x << ' ' << p.y << ' ' << p.z << '\n';
                size_t index = 0;
                for (int size : mesh.faceSizes) {
                    out << "face " << size;
                    for (int i = 0; i < size; ++i) {
                        const auto& t = mesh.triangles[index++];
                        out << ' ' << t[0] << ' ' << t[1] << ' ' << t[2];
                    }
                    out << '\n';
                }
                if (storeEdges) {
                    out << "edges " << mesh.looseEdges.size() << '\n';
                    for (const auto& edge : mesh.looseEdges) out << edge[0] << ' ' << edge[1] << '\n';
                }
            };
            for (const auto& m : level.models) writeSurface(m);
            for (const auto& p : level.geometry) writeSurface(p);
        }
        out.close();
        if (!out) throw std::runtime_error("Failed to write the level data.");
#ifdef _WIN32
        const DWORD flags = MOVEFILE_WRITE_THROUGH |
                            (mode == SaveMode::Replace ? MOVEFILE_REPLACE_EXISTING : 0);
        if (!MoveFileExW(temp.c_str(), file.c_str(), flags)) {
            const DWORD error = GetLastError();
            if (error == ERROR_ALREADY_EXISTS || error == ERROR_FILE_EXISTS) {
                throw std::runtime_error("A level with that name already exists.");
            }
            throw std::system_error(int(error), std::system_category(), "Could not save level");
        }
#else
        if (mode == SaveMode::Create) {
            fs::create_hard_link(temp, file);
            fs::remove(temp, ignored);
        } else {
            fs::rename(temp, file);
        }
#endif
    } catch (...) {
        fs::remove(temp, ignored);
        fs::remove(stage, ignored);
        throw;
    }
    fs::remove(stage, ignored);
}
}
