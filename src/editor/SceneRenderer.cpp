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

// Use the same clipping, depth test and picking for edit components and
// for standalone edges left behind by deleting faces in Object Mode.
void meshOverlay(const EditMode* editing, const Scene& scene, const Projection& view, float axisWidth,
                 int width, int height, Uint32* pixels, int stride, const std::vector<double>& depths,
                 std::vector<int>& hits)
{
    constexpr Uint32 amber = 0xffffb535u, dark = 0xff25242bu, white = 0xffe9edf6u;
    const double scale = axisWidth / 3.0;
    const auto mark = [&](Vec2 p, double depth, double radius, Uint32 color, int id) {
        if (!(p.x >= -radius && p.x < width + radius && p.y >= -radius && p.y < height + radius)) return;
        const int left = std::max(0, int(p.x - radius)), right = std::min(width - 1, int(p.x + radius));
        const int top = std::max(0, int(p.y - radius)), bottom = std::min(height - 1, int(p.y + radius));
        for (int y = top; y <= bottom; ++y) {
            for (int x = left; x <= right; ++x) {
                const auto offset = size_t(y) * width + x;
                if (depth * 1.003 < depths[offset] ||
                    distanceSquared(p, Vec2{x + 0.5, y + 0.5}) > radius * radius) continue;
                pixels[size_t(y) * stride + x] = color;
                if (id >= 0) hits[offset] = id;
            }
        }
    };

    const auto stroke = [&](Vec3 a, Vec3 b, double radius, Uint32 ink, int id) {
        if (a.z < Projection::nearPlane && b.z < Projection::nearPlane) return;
        if (a.z < Projection::nearPlane) std::swap(a, b);
        if (b.z < Projection::nearPlane) b = lerp(a, b, (Projection::nearPlane - a.z) / (b.z - a.z));
        const auto start = view.screen(a), span = view.screen(b) - start;
        // Clip the projected segment before stepping across pixels near the camera.
        double low = 0, high = 1;
        const auto clip = [&](double origin, double step, double end) {
            if (step == 0) return origin >= 0 && origin <= end;
            const double first = -origin / step, last = (end - origin) / step;
            low = std::max(low, std::min(first, last));
            high = std::min(high, std::max(first, last));
            return low <= high;
        };
        if (!clip(start.x, span.x, width) || !clip(start.y, span.y, height)) return;
        const double lengthPixels = length(span) * (high - low);
        if (!std::isfinite(lengthPixels)) return;
        const int steps = std::max(1, int(std::ceil(std::min(lengthPixels, double(width + height)))));
        for (int k = 0; k <= steps; ++k) {
            const double t = low + (high - low) * k / steps;
            mark(start + span * t, (1 - t) / a.z + t / b.z, radius, ink, id);
        }
    };
    if (!editing) {
        for (int object = 0; object < scene.firstLight(); ++object) {
            const auto& state = scene.meshState(object);
            if (!state.custom || !scene.positions(object)) continue;
            const auto& mesh = *state.custom;
            if (mesh.looseEdges.empty() && !mesh.triangles.empty()) continue;
            const auto& pose = *scene.pose(object);
            const Transform basis(pose.position, pose.rotationDegrees, pose.scale, pose.shear);
            const auto point = [&](size_t i) {
                const auto found = state.edits.find(i);
                return view.toView(basis.point(found == state.edits.end() ? mesh.positions[i] : found->second));
            };
            for (const auto& edge : mesh.looseEdges)
                stroke(point(edge[0]), point(edge[1]), 1.5 * scale, white, object);
            if (mesh.triangles.empty()) {
                for (size_t i = 0; i < mesh.positions.size(); ++i) {
                    const auto v = point(i);
                    if (v.z >= Projection::nearPlane) mark(view.screen(v), 1 / v.z, 3 * scale, white, object);
                }
            }
        }
        return;
    }
    const auto& edit = *editing;
    std::vector<Vec3> points;
    points.reserve(edit.vertices.size());
    for (size_t i = 0; i < edit.vertices.size(); ++i)
        points.push_back(view.toView(edit.world(scene, int(i))));
    for (size_t i = 0; i < edit.edges.size(); ++i) {
        const auto edge = edit.edges[i];
        const bool selectable = edit.kind == Component::Edge;
        const bool selected = selectable && edit.selection.contains(int(i));
        stroke(points[edge.a], points[edge.b], (selected ? 2.5 : selectable ? 1.6 : 0.9) * scale,
               selected ? amber : dark, selectable ? int(i) : -1);
    }
    if (edit.kind != Component::Vertex) return;
    for (size_t i = 0; i < points.size(); ++i) {
        const auto p = points[i];
        if (p.z < Projection::nearPlane) continue;
        const auto screen = view.screen(p);
        const bool selected = edit.selection.contains(int(i));
        mark(screen, 1 / p.z, (selected ? 7 : 5) * scale, dark, int(i));
        mark(screen, 1 / p.z, (selected ? 5.5 : 3.5) * scale, selected ? amber : white, int(i));
    }
}
}

int SceneRenderer::pick(int x, int y, int clientWidth, int clientHeight) const
{
    if (owners.empty() || x < 0 || y < 0 || x >= clientWidth || y >= clientHeight) return -1;
    const auto column = size_t(x) * imageWidth / clientWidth;
    const auto row = size_t(y) * imageHeight / clientHeight;
    int result = owners[row * imageWidth + column];
    if (result >= 0 || !pickRadius) return result;
    int best = pickRadius * pickRadius + 1;
    for (int dy = -pickRadius; dy <= pickRadius; ++dy) {
        for (int dx = -pickRadius; dx <= pickRadius; ++dx) {
            const int px = int(column) + dx, py = int(row) + dy;
            if (px < 0 || px >= imageWidth || py < 0 || py >= imageHeight) continue;
            const auto id = owners[size_t(py) * imageWidth + px];
            if (id >= 0 && dx * dx + dy * dy < best) {
                best = dx * dx + dy * dy;
                result = id;
            }
        }
    }
    return result;
}

void SceneRenderer::reset()
{
    if (texture) SDL_DestroyTexture(texture);
    texture = nullptr;
    owners.clear();
}

bool SceneRenderer::draw(SDL_Renderer* renderer, const Camera& camera, const Scene& scene, float axisWidth, const ObjectSelection& selection,
                         int highlight, GizmoMode mode, TransformSettings settings, const EditMode* edit)
{
    owners.clear();
    pickRadius = edit && edit->kind != Component::Face ? int(axisWidth * 1.5) : 0;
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
        const auto drawSurface = [&](int index, const auto& positions, const auto& triangles, bool mirrored) {
            vertices.resize(positions.size());
            for (size_t i = 0; i < positions.size(); ++i) vertices[i] = view.toView(positions[i]);
            const std::vector<int>* faces = nullptr;
            if (edit && edit->kind == Component::Face) {
                const auto found = edit->triangleFaces.find(index);
                if (found != edit->triangleFaces.end()) faces = &found->second;
            }
            size_t triangle = 0;
            for (const auto& [a, b, c] : triangles) {
                const int id = faces ? (*faces)[triangle] : edit ? -1 : index;
                ++triangle;
                const auto normal = frontNormal(positions[a], positions[b], positions[c],
                                                view.eye - positions[a], mirrored);
                if (!normal) continue;
                Vec3 poly[4];
                const int count = clipNear(vertices[a], vertices[b], vertices[c], poly);
                if (count < 3) continue;
                auto color = lighting.shade(*normal);
                if (faces && edit->selection.contains(id)) color = color * 0.4 + Vec3{153, 98, 19};
                RasterPoint points[4];
                for (int i = 0; i < count; ++i) points[i] = {view.screen(poly[i]), 1.0 / poly[i].z};
                for (int i = 2; i < count; ++i) {
                    rasterize(points[0], points[i-1], points[i], pack(color), width, height, depths, pixels, stride,
                              owners.data(), id);
                }
            }
        };
        const auto drawObject = [&](int index, const tykal::ObjectTransform& pose, const auto& mesh) {
            const tykal::math::Transform transform(pose.position, pose.rotationDegrees, pose.scale, pose.shear);
            world.resize(mesh.positions.size());
            for (size_t i = 0; i < world.size(); ++i) world[i] = transform.point(mesh.positions[i]);
            for (const auto& [vertex, value] : scene.edits(index))
                if (vertex < world.size()) world[vertex] = transform.point(value);
            // A reflection reverses winding but preserves the outside of the mesh.
            const bool mirrored = dot(transform.x, cross(transform.y, transform.z)) < 0;
            drawSurface(index, world, mesh.triangles, mirrored);
        };
        int index = 0;
        for (const auto& instance : scene.instances()) {
            if (const auto* mesh = scene.mesh(instance.filename)) {
                if (instance.custom) drawObject(index, instance, *instance.custom);
                else drawObject(index, instance, *mesh);
            }
            ++index;
        }
        for (const auto& object : scene.geometry()) {
            drawObject(index++, object.primitive.transform, object.primitive.custom ? *object.primitive.custom : object.surface);
        }
        meshOverlay(edit, scene, view, axisWidth, width, height, pixels, stride, depths, owners);
        if (!edit) {
            for (const auto& light : scene.lights()) {
                billboard(light, view, index++, std::max(12, int(axisWidth * 5)), width, height,
                          pixels, stride, owners.data());
            }
        }
        if (!edit && selection.active() >= 0) {
            constexpr auto amber = theme::outline;
            constexpr Uint32 color = 0xff000000u | (Uint32(amber.r) << 16) | (Uint32(amber.g) << 8) | amber.b;
            outlineSelection(owners, width, height, selection, std::max(1, int(axisWidth)), pixels, stride, color);
        }
        SDL_UnlockTexture(texture);
        if (!SDL_RenderTexture(renderer, texture, nullptr, nullptr)) return false;
    }
    if (!drawAxes(renderer, camera, axisWidth)) return false;
    if (const auto pivot = edit ? edit->pivot(scene) : scene.pivot(selection.indices());
        pivot && supportsGizmo(scene.light(selection.single()), mode)) {
        const Gizmo gizmo(camera.projection(width, height), pivot->position, axisWidth / 3.0,
                          mode, pivot->rotationDegrees, settings);
        if (!drawGizmo(renderer, gizmo, highlight)) return false;
    }
    return SDL_RenderPresent(renderer);
}
}
