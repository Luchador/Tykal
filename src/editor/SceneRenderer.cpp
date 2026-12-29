#include "SceneRenderer.h"
#include "math/Transform.h"
#include "Axes.h"
#include "Rasterizer.h"
#include "Theme.h"
#include "Selection.h"

namespace editor
{
namespace
{
using namespace tykal::math;

// Clip before dividing by Z. A triangle crossing the near plane may become a quad.
int clipNear(Vec3 a, Vec3 b, Vec3 c, Vec3* output)
{
    int count = 0;
    Vec3 previous = c;
    constexpr double nearZ = Projection::nearPlane;
    for (Vec3 current : {a, b, c}) {
        if ((previous.z >= nearZ) != (current.z >= nearZ)) {
            Vec3 hit = lerp(previous, current, (nearZ - previous.z) / (current.z - previous.z));
            hit.z = nearZ;
            output[count++] = hit;
        }
        if (current.z >= nearZ) output[count++] = current;
        previous = current;
    }
    return count;
}

Uint32 shade(Vec3 a, Vec3 b, Vec3 c, Vec3 eye)
{
    static const Vec3 key = normalized(Vec3{-0.35, 1, 0.65});
    Vec3 normal = normalized(cross(b - a, c - a));
    if (dot(normal, eye - a) < 0) normal = -normal;
    const double light = 0.42 + 0.48 * dot(normal, key) + 0.10 * std::abs(normal.y);
    const double value = std::clamp(light, 0.31, 1.0);
    return 0xff000000u | (Uint32(223 * value) << 16) | (Uint32(233 * value) << 8) | Uint32(246 * value);
}
}

int SceneRenderer::pick(int x, int y, int clientWidth, int clientHeight) const
{
    if (owners.empty() || x < 0 || y < 0 || x >= clientWidth || y >= clientHeight) return -1;
    const auto column = size_t(x) * imageWidth / clientWidth;
    const auto row = size_t(y) * imageHeight / clientHeight;
    return owners[row * imageWidth + column];
}

void SceneRenderer::reset()
{
    if (texture) SDL_DestroyTexture(texture);
    texture = nullptr;
    owners.clear();
}

bool SceneRenderer::draw(SDL_Renderer* renderer, const Camera& camera, const Scene& scene, float axisWidth, const ObjectSelection& selection,
                         int highlight, GizmoMode mode, TransformSettings settings)
{
    owners.clear();
    int width, height;
    constexpr auto bg = theme::viewport;
    if (!SDL_GetRenderOutputSize(renderer, &width, &height) ||
        !SDL_SetRenderDrawColor(renderer, bg.r, bg.g, bg.b, 255) || !SDL_RenderClear(renderer)) return false;
    if (width <= 0 || height <= 0) return true;
    if (!scene.instances().empty() || !scene.geometry().empty()) {
        if (texture && (texture->w != width || texture->h != height)) reset();
        if (!texture) {
            texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
                                        width, height);
            if (!texture) return false;
        }
        const auto view = camera.projection(width, height);
        imageWidth = width;
        imageHeight = height;
        owners.assign(size_t(width) * height, -1);
        depths.assign(size_t(width) * height, 0.0);
        void* data;
        int pitch;
        if (!SDL_LockTexture(texture, nullptr, &data, &pitch)) return false;
        auto* pixels = static_cast<Uint32*>(data);
        const int stride = pitch / sizeof(Uint32);
        for (int y = 0; y < height; ++y) {
            std::fill_n(pixels + size_t(y) * stride, width,
                        0xff000000u | (Uint32(bg.r) << 16) | (Uint32(bg.g) << 8) | bg.b);
        }
        // Both paths share depth and picking, but only GLBs need instance transforms.
        const auto drawSurface = [&](int index, const auto& positions, const auto& triangles) {
            vertices.resize(positions.size());
            for (size_t i = 0; i < positions.size(); ++i) vertices[i] = view.toView(positions[i]);
            for (const auto& [a, b, c] : triangles) {
                Vec3 poly[4];
                const int count = clipNear(vertices[a], vertices[b], vertices[c], poly);
                if (count < 3) continue;
                const auto color = shade(positions[a], positions[b], positions[c], view.eye);
                RasterPoint points[4];
                for (int i = 0; i < count; ++i) points[i] = {view.screen(poly[i]), 1.0 / poly[i].z};
                for (int i = 2; i < count; ++i) {
                    rasterize(points[0], points[i-1], points[i], color, width, height, depths, pixels, stride,
                              owners.data(), index);
                }
            }
        };
        int index = -1;
        for (const auto& instance : scene.instances()) {
            ++index;
            const auto* mesh = scene.mesh(instance.filename);
            if (!mesh) continue;
            const tykal::math::Transform transform(instance.position, instance.rotationDegrees, instance.scale, instance.shear);
            world.resize(mesh->positions.size());
            for (size_t i = 0; i < world.size(); ++i) {
                world[i] = transform.point(mesh->positions[i]);
            }
            drawSurface(index, world, mesh->triangles);
        }
        for (const auto& object : scene.geometry()) {
            drawSurface(++index, object.surface.positions, object.surface.triangles);
        }
        if (selection.active() >= 0) {
            constexpr auto amber = theme::outline;
            constexpr Uint32 color = 0xff000000u | (Uint32(amber.r) << 16) | (Uint32(amber.g) << 8) | amber.b;
            outlineSelection(owners, width, height, selection, std::max(1, int(axisWidth)), pixels, stride, color);
        }
        SDL_UnlockTexture(texture);
        if (!SDL_RenderTexture(renderer, texture, nullptr, nullptr)) return false;
    }
    if (!drawAxes(renderer, camera, axisWidth)) return false;
    const int selected = selection.single();
    if (selected >= 0 && size_t(selected) < scene.instances().size()) {
        const auto& model = scene.instances()[selected];
        const Gizmo gizmo(camera.projection(width, height), model.position, axisWidth / 3.0,
                          mode, model.rotationDegrees, settings);
        if (!drawGizmo(renderer, gizmo, highlight)) return false;
    }
    return SDL_RenderPresent(renderer);
}
}
