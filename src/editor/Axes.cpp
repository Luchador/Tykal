#include "Axes.h"
#include "Theme.h"

#include "math/Vector.h"

namespace editor
{
namespace math = tykal::math;

bool drawAxes(SDL_Renderer* renderer, const Camera& camera, float thickness)
{
    int width, height;
    if (!SDL_GetRenderOutputSize(renderer, &width, &height) ||
        !SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND) ||
        !SDL_SetRenderDrawColor(renderer, theme::viewport.r, theme::viewport.g, theme::viewport.b, 255) || !SDL_RenderClear(renderer)) {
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
    return SDL_RenderPresent(renderer);
}
}
