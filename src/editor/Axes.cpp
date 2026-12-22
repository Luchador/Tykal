#include "Axes.h"
#include "Theme.h"

#include "math/Vector.h"

namespace editor
{
namespace math = tykal::math;

bool drawGizmo(SDL_Renderer* renderer, const Gizmo& gizmo, int highlight)
{
    if (!gizmo.depth) return true;
    constexpr SDL_FColor colors[] = {{1, .23f, .22f, 1}, {.31f, .91f, .32f, 1}, {.2f, .55f, 1, 1}};
    constexpr SDL_FColor amber{1, theme::outline.g / 255.f, theme::outline.b / 255.f, 1};
    constexpr SDL_FColor border{.07f, .07f, .07f, 1};
    const auto center = gizmo.center;
    const double unit = gizmo.scale;
    if (gizmo.mode == GizmoMode::Rotate) {
        // Draw the highlighted ring last at crossings.
        for (int order = 0; order <= 3; ++order) {
            if (order == highlight || (order == 3 && highlight < 0)) continue;
            const int i = order == 3 ? highlight : order;
            const auto& ring = gizmo.rings[i];
            for (int pass = 0; pass < 2; ++pass) {
                const auto color = !pass ? border : (i == highlight ? amber : colors[i]);
                const double width = unit * (pass ? 1.6 : 2.7);
                SDL_Vertex strip[2 * (Gizmo::segments + 1)];
                int indices[6 * Gizmo::segments];
                for (int j = 0; j <= Gizmo::segments; ++j) {
                    const auto p = center + ring.point(j);
                    const auto tangent = ring.point(j + 1) - ring.point(j - 1);
                    const auto offset = math::normalized(math::perpendicular(tangent)) * width;
                    for (int side = 0; side < 2; ++side) {
                        const auto v = side ? p + offset : p - offset;
                        strip[2*j + side] = {{float(v.x), float(v.y)}, color, {}};
                    }
                    if (j == Gizmo::segments) break;
                    constexpr int quad[] = {0, 1, 2, 2, 1, 3};
                    for (int k = 0; k < 6; ++k) indices[6*j + k] = 2*j + quad[k];
                }
                if (!SDL_RenderGeometry(renderer, nullptr, strip, 2 * (Gizmo::segments + 1),
                                        indices, 6 * Gizmo::segments)) return false;
            }
        }
        return true;
    }
    const bool scaling = gizmo.mode == GizmoMode::Scale;
    for (int i = 0; i < 3; ++i) {
        const auto& h = gizmo.handles[i];
        if (!h.length) continue;
        const auto side = math::perpendicular(h.direction);
        for (int pass = 0; pass < 2; ++pass) {
            const auto color = !pass ? border : (i == highlight ? amber : colors[i]);
            const auto vertex = [&](double along, double across) {
                const auto p = center + h.direction * along + side * (across * unit);
                return SDL_Vertex{{float(p.x), float(p.y)}, color, {}};
            };
            const double radius = pass ? 1.8 : 3.0;
            if (scaling) {
                const double half = pass ? 5.5 : 7;
                const double end = h.length;
                const SDL_Vertex box[] = {
                    vertex(0, radius), vertex(0, -radius), vertex(end, radius), vertex(end, -radius),
                    vertex(end - half * unit, half), vertex(end - half * unit, -half),
                    vertex(end + half * unit, half), vertex(end + half * unit, -half)
                };
                constexpr int triangles[] = {0,1,2, 2,1,3, 4,5,6, 6,5,7};
                if (!SDL_RenderGeometry(renderer, nullptr, box, 8, triangles, 12)) return false;
                continue;
            }
            const double base = h.length - (pass ? 15 : 16) * unit;
            const double wing = pass ? 6 : 7.8;
            const SDL_Vertex vertices[] = {
                vertex(0, radius), vertex(0, -radius), vertex(base, radius), vertex(base, -radius),
                vertex(base, wing), vertex(base, -wing), vertex(h.length + (pass ? 0 : 3 * unit), 0)
            };
            constexpr int indices[] = {0, 1, 2, 2, 1, 3, 4, 5, 6};
            if (!SDL_RenderGeometry(renderer, nullptr, vertices, 7, indices, 9)) return false;
        }
    }
    const float r = float((scaling ? 7 : 4) * unit);
    const SDL_FRect pivot{float(center.x) - r, float(center.y) - r, 2 * r, 2 * r};
    const SDL_Color fill = highlight == 3 ? theme::outline : theme::text;
    return SDL_SetRenderDrawColor(renderer, fill.r, fill.g, fill.b, 255) && SDL_RenderFillRect(renderer, &pivot) &&
           SDL_SetRenderDrawColor(renderer, 20, 20, 20, 255) && SDL_RenderRect(renderer, &pivot);
}

bool drawAxes(SDL_Renderer* renderer, const Camera& camera, float thickness)
{
    int width, height;
    if (!SDL_GetRenderOutputSize(renderer, &width, &height) ||
        !SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND)) {
        return false;
    }

    constexpr double length = 0.5; // metres
    struct Axis
    {
        Vec3 end;
        SDL_FColor color;
    };
    constexpr Axis axes[] = {
        {math::axisX * length, {1, 0, 0, 1}},
        {math::axisY * length, {0, 1, 0, 1}},
        {math::axisZ * length, {0, 0, 1, 1}}
    };

    for (const Axis& axis : axes) {
        ScreenLine line;
        if (!camera.project({0, 0, 0}, axis.end, width, height, line)) {
            continue;
        }
        // Extrude perpendicular to the projected line for a constant stroke width.
        const math::Vec2 start{line.x0, line.y0};
        const math::Vec2 end{line.x1, line.y1};
        const math::Vec2 normal = math::perpendicular(end - start);
        const double span = math::length(normal);
        if (span < 0.5) {
            continue;
        }
        // Fade over one pixel at each edge to smooth diagonal strokes.
        const double inner = (thickness - 1) * 0.5 / span;
        const double outer = (thickness + 1) * 0.5 / span;
        const auto vertex = [&](math::Vec2 point, double offset, float alpha) {
            SDL_FColor color = axis.color;
            color.a = alpha;
            const math::Vec2 position = point + normal * offset;
            return SDL_Vertex{{float(position.x), float(position.y)}, color, {}};
        };
        const SDL_Vertex vertices[] = {
            vertex(start, -outer, 0), vertex(end, -outer, 0),
            vertex(start, -inner, 1), vertex(end, -inner, 1),
            vertex(start,  inner, 1), vertex(end,  inner, 1),
            vertex(start,  outer, 0), vertex(end,  outer, 0)
        };
        constexpr int indices[] = {0, 1, 2, 2, 1, 3, 2, 3, 4, 4, 3, 5, 4, 5, 6, 6, 5, 7};
        if (!SDL_RenderGeometry(renderer, nullptr, vertices, 8, indices, 18)) {
            return false;
        }
    }
    return true;
}
}
