#include "SceneRenderer.h"
#include "math/Transform.h"
#include "Lighting.h"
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

Uint32 pack(Vec3 color)
{
    const auto channel = [](double v) { return Uint32(std::min(255.0, v)); };
    return 0xff000000u | (channel(color.x) << 16) | (channel(color.y) << 8) | channel(color.z);
}

// Draw camera-facing badges over surfaces. The visible pixels are also the hit area.
void billboard(const tykal::Light& light, const Projection& view, int index, int radius,
               int width, int height, Uint32* pixels, int stride, int* owners)
{
    const Vec3 center = view.toView(light.transform.position);
    if (!(center.z >= Projection::nearPlane)) return;
    const auto screen = view.screen(center);
    const int extent = radius * 3;
    if (!(screen.x >= -extent && screen.x < width + extent &&
          screen.y >= -extent && screen.y < height + extent)) return;
    const int cx = int(std::round(screen.x)), cy = int(std::round(screen.y));
    const bool sun = light.type == tykal::LightType::Directional;
    const Uint32 ink = pack(light.color * 0.6 + Vec3{102, 102, 102});
    const Vec3 ray = -towardLight(light);
    const Vec2 projected{dot(ray, view.right), -dot(ray, view.up)};
    const bool showArrow = sun && lengthSquared(projected) > 1e-8;
    const Vec2 arrow = normalized(projected);
    for (int y = std::max(0, cy - extent); y <= std::min(height - 1, cy + extent); ++y) {
        for (int x = std::max(0, cx - extent); x <= std::min(width - 1, cx + extent); ++x) {
            const Vec2 p{double(x - cx) / radius, double(y - cy) / radius};
            const double r = lengthSquared(p);
            Uint32 color = ink;
            if (r > 1) {
                const double along = dot(p, arrow), across = std::abs(cross(p, arrow));
                if (!showArrow || along < 0 || along > 2.6 ||
                    across > (along < 1.9 ? 0.08 : (2.6 - along) * 0.55)) continue;
            } else if (r < 0.85) {
                bool mark;
                if (sun) {
                    const double spoke = std::min({std::abs(p.x), std::abs(p.y),
                        0.707 * std::abs(std::abs(p.x) - std::abs(p.y))});
                    mark = r <= 0.14 || (r >= 0.26 && r <= 0.57 && spoke < 0.075);
                } else {
                    const double meridian = 4 * p.x * p.x + p.y * p.y;
                    mark = r <= 0.52 && (r >= 0.37 || std::abs(p.y) < 0.06 ||
                                         std::abs(meridian - 0.44) < 0.14);
                }
                if (!mark) color = 0xff17191du;
            }
            pixels[size_t(y) * stride + x] = color;
            owners[size_t(y) * width + x] = index;
        }
    }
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
    if (!scene.instances().empty() || !scene.geometry().empty() || !scene.lights().empty()) {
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
        const Lighting lighting(scene.lights());
        // Models and generated surfaces share transforms, depth and picking.
        const auto drawSurface = [&](int index, const auto& positions, const auto& triangles) {
            vertices.resize(positions.size());
            for (size_t i = 0; i < positions.size(); ++i) vertices[i] = view.toView(positions[i]);
            for (const auto& [a, b, c] : triangles) {
                Vec3 poly[4];
                const int count = clipNear(vertices[a], vertices[b], vertices[c], poly);
                if (count < 3) continue;
                Vec3 normal = normalized(cross(positions[b] - positions[a], positions[c] - positions[a]));
                if (dot(normal, view.eye - positions[a]) < 0) normal = -normal;
                const auto color = pack(lighting.shade(normal));
                RasterPoint points[4];
                for (int i = 0; i < count; ++i) points[i] = {view.screen(poly[i]), 1.0 / poly[i].z};
                for (int i = 2; i < count; ++i) {
                    rasterize(points[0], points[i-1], points[i], color, width, height, depths, pixels, stride,
                              owners.data(), index);
                }
            }
        };
        const auto drawObject = [&](int index, const tykal::ObjectTransform& pose, const auto& mesh) {
            const tykal::math::Transform transform(pose.position, pose.rotationDegrees, pose.scale, pose.shear);
            world.resize(mesh.positions.size());
            for (size_t i = 0; i < world.size(); ++i) world[i] = transform.point(mesh.positions[i]);
            drawSurface(index, world, mesh.triangles);
        };
        int index = 0;
        for (const auto& instance : scene.instances()) {
            if (const auto* mesh = scene.mesh(instance.filename)) drawObject(index, instance, *mesh);
            ++index;
        }
        for (const auto& object : scene.geometry()) {
            drawObject(index++, object.primitive.transform, object.surface);
        }
        for (const auto& light : scene.lights()) {
            billboard(light, view, index++, std::max(12, int(axisWidth * 5)), width, height,
                      pixels, stride, owners.data());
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
    if (const auto pivot = scene.pivot(selection.indices());
        pivot && supportsGizmo(scene.light(selection.single()), mode)) {
        const Gizmo gizmo(camera.projection(width, height), pivot->position, axisWidth / 3.0,
                          mode, pivot->rotationDegrees, settings);
        if (!drawGizmo(renderer, gizmo, highlight)) return false;
    }
    return SDL_RenderPresent(renderer);
}
}
