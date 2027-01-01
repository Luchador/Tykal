#include "Model.h"

#include <algorithm>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>

#define CGLTF_IMPLEMENTATION
#include <cgltf.h>

namespace tykal
{
namespace fs = std::filesystem;

bool isGlb(const fs::path& file)
{
    const auto ext = file.extension().u8string();
    return ext.size() == 4 && ext[0] == '.' && (ext[1] == 'g' || ext[1] == 'G') &&
           (ext[2] == 'l' || ext[2] == 'L') && (ext[3] == 'b' || ext[3] == 'B');
}

namespace
{
void require(bool valid, const char* reason)
{
    if (!valid) throw std::runtime_error(reason);
}

void appendMesh(Model& model, const cgltf_node& node)
{
    cgltf_float m[16];
    cgltf_node_transform_world(&node, m);
    // Node transforms are baked into positions. Preserve outward winding
    // when the node or one of its parents reflects the mesh.
    const math::Vec3 x{m[0], m[1], m[2]}, y{m[4], m[5], m[6]}, z{m[8], m[9], m[10]};
    const bool mirrored = dot(x, cross(y, z)) < 0;
    for (size_t i = 0; i < node.mesh->primitives_count; ++i) {
        const auto& part = node.mesh->primitives[i];
        if (part.type != cgltf_primitive_type_triangles &&
            part.type != cgltf_primitive_type_triangle_strip &&
            part.type != cgltf_primitive_type_triangle_fan) continue;
        const auto* positions = cgltf_find_accessor(&part, cgltf_attribute_type_position, 0);
        require(!part.has_draco_mesh_compression && positions && positions->buffer_view &&
                positions->type == cgltf_type_vec3 && !positions->is_sparse,
                "Expected uncompressed, non-sparse triangle positions.");
        const auto* indices = part.indices;
        require(!indices || (!indices->is_sparse && indices->buffer_view), "Unsupported index data.");
        const size_t count = indices ? indices->count : positions->count;
        const bool triangles = part.type == cgltf_primitive_type_triangles;
        require(count >= 3 && (!triangles || count % 3 == 0), "Incomplete triangle data.");
        const auto base = model.positions.size();
        require(positions->count <= UINT32_MAX - base, "Too many vertices.");

        for (size_t v = 0; v < positions->count; ++v) {
            cgltf_float p[3];
            require(cgltf_accessor_read_float(positions, v, p, 3), "Invalid vertex data.");
            const auto component = [&](int row) {
                return double(m[row]) * p[0] + double(m[4 + row]) * p[1] +
                       double(m[8 + row]) * p[2] + m[12 + row];
            };
            const math::Vec3 point{component(0), component(1), component(2)};
            require(std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z),
                    "Invalid transformed position.");
            model.positions.push_back(point);
        }
        const auto index = [&](size_t n) {
            const size_t offset = indices ? cgltf_accessor_read_index(indices, n) : n;
            require(offset < positions->count, "Index outside the vertex buffer.");
            return static_cast<std::uint32_t>(base + offset);
        };
        for (size_t j = 2; j < count; j += triangles ? 3 : 1) {
            auto a = index(part.type == cgltf_primitive_type_triangle_fan ? 0 : j - 2);
            auto b = index(j - 1);
            if (part.type == cgltf_primitive_type_triangle_strip && j % 2) std::swap(a, b);
            if (mirrored) std::swap(a, b);
            model.triangles.push_back({a, b, index(j)});
        }
    }
}
}

Model readModel(const fs::path& file)
{
    require(isGlb(file), "Choose a .glb file.");
    std::ifstream input(file, std::ios::binary | std::ios::ate);
    require(input && input.tellg() >= 20, "Unable to read GLB header.");
    const auto size = static_cast<size_t>(input.tellg());
    require(size <= UINT32_MAX, "File exceeds the GLB size limit.");
    std::vector<char> bytes(size);
    input.seekg(0);
    require(bool(input.read(bytes.data(), size)), "Could not read model.");
    cgltf_options options{};
    options.type = cgltf_file_type_glb;
    cgltf_data* raw = nullptr;
    require(cgltf_parse(&options, bytes.data(), size, &raw) == cgltf_result_success,
            "Invalid GLB. Export as glTF 2.0 Binary.");
    std::unique_ptr<cgltf_data, decltype(&cgltf_free)> data(raw, cgltf_free);
    // Never resolve external resources. A single copied file must remain usable.
    require(data->buffers_count == 1 && !data->buffers[0].uri && data->bin &&
            data->buffers[0].size <= data->bin_size, "Embed all geometry in the GLB.");
    for (size_t i = 0; i < data->images_count; ++i) {
        const char* uri = data->images[i].uri;
        require(!uri || std::string_view(uri).substr(0, 5) == "data:", "Embed images in the GLB.");
    }
    for (size_t i = 0; i < data->buffer_views_count; ++i) {
        const auto& view = data->buffer_views[i];
        require(!view.has_meshopt_compression && view.offset <= data->bin_size &&
                view.size <= data->bin_size - view.offset, "Invalid or compressed buffer view.");
    }
    for (size_t i = 0; i < data->accessors_count; ++i) {
        const auto& a = data->accessors[i];
        if (!a.buffer_view) continue;
        const auto length = a.buffer_view->size;
        const auto element = cgltf_calc_size(a.type, a.component_type);
        require(a.offset <= length && element <= length - a.offset && a.stride >= element &&
                a.stride && a.count && a.count - 1 <= (length - a.offset - element) / a.stride,
                "Invalid accessor range.");
    }
    require(cgltf_validate(data.get()) == cgltf_result_success &&
            cgltf_load_buffers(&options, data.get(), nullptr) == cgltf_result_success,
            "Invalid GLB structure.");

    Model model;
    const auto* scene = data->scene ? data->scene : (data->scenes_count ? data->scenes : nullptr);
    std::vector<const cgltf_node*> pending;
    if (scene) {
        for (size_t i = 0; i < scene->nodes_count; ++i) pending.push_back(scene->nodes[i]);
    } else {
        for (size_t i = 0; i < data->nodes_count; ++i) {
            if (!data->nodes[i].parent) pending.push_back(&data->nodes[i]);
        }
    }
    size_t visited = 0;
    while (!pending.empty()) {
        const auto* node = pending.back();
        pending.pop_back();
        require(++visited <= data->nodes_count, "Invalid scene hierarchy.");
        if (node->mesh) appendMesh(model, *node);
        for (size_t i = 0; i < node->children_count; ++i) pending.push_back(node->children[i]);
    }
    require(!model.triangles.empty(), "No triangle meshes in this GLB scene.");
    return model;
}

std::vector<fs::path> listModels(const fs::path& directory)
{
    std::vector<fs::path> files;
    if (fs::exists(directory)) {
        for (const auto& item : fs::directory_iterator(directory)) {
            if (isGlb(item.path()) && !item.is_symlink() && item.is_regular_file()) {
                files.push_back(item.path());
            }
        }
    }
    std::sort(files.begin(), files.end());
    return files;
}

fs::path importModel(const fs::path& file, const fs::path& directory)
{
    readModel(file);
    fs::create_directories(directory);
    const auto destination = directory / file.filename();
    if (fs::exists(destination)) {
        if (!fs::is_symlink(destination) && fs::equivalent(file, destination)) return destination;
        throw std::runtime_error("A model with that name already exists. Rename the incoming file first.");
    }
    fs::copy_file(file, destination);
    return destination;
}
}
