#include "Axes.h"
#include "Theme.h"

#include "math/Vector.h"

namespace editor
{
namespace math = tykal::math;

bool drawGizmo(SDL_Renderer* renderer, const TranslationGizmo& gizmo, int highlight)
{
    if (!gizmo.depth) return true;
    constexpr SDL_FColor colors[] = {{1, .23f, .22f, 1}, {.31f, .91f, .32f, 1}, {.2f, .55f, 1, 1}};
    constexpr SDL_FColor amber{1, theme::outline.g / 255.f, theme::outline.b / 255.f, 1};
    constexpr SDL_FColor border{.07f, .07f, .07f, 1};
    const auto center = gizmo.center;
    const double unit = gizmo.scale;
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
    const float r = float(4 * unit);
    const SDL_FRect pivot{float(center.x) - r, float(center.y) - r, 2 * r, 2 * r};
    return SDL_SetRenderDrawColor(renderer, 245, 245, 245, 255) && SDL_RenderFillRect(renderer, &pivot);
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
