#include "Axes.h"

#include <cmath>

namespace editor
{
bool drawAxes(SDL_Renderer* renderer, const Camera& camera, float thickness)
{
    int width, height;
    if (!SDL_GetRenderOutputSize(renderer, &width, &height) ||
        !SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND) ||
        !SDL_SetRenderDrawColor(renderer, 35, 40, 48, 255) || !SDL_RenderClear(renderer)) {
        return false;
    }

    constexpr double length = 0.5; // metres
    struct Axis
    {
        Vec3 end;
        SDL_FColor color;
    };
    constexpr Axis axes[] = {
        {{length, 0, 0}, {1, 0, 0, 1}},
        {{0, length, 0}, {0, 1, 0, 1}},
        {{0, 0, length}, {0, 0, 1, 1}}
    };

    for (const Axis& axis : axes) {
        ScreenLine line;
        if (!camera.project({0, 0, 0}, axis.end, width, height, line)) {
            continue;
        }
        // Extrude perpendicular to the projected line for a constant stroke width.
        const double dx = line.x1 - line.x0;
        const double dy = line.y1 - line.y0;
        const double span = std::hypot(dx, dy);
        if (span < 0.5) {
            continue;
        }
        // Fade over one pixel at each edge to smooth diagonal strokes.
        const double inner = (thickness - 1) * 0.5 / span;
        const double outer = (thickness + 1) * 0.5 / span;
        const auto vertex = [&](double x, double y, double offset, float alpha) {
            SDL_FColor color = axis.color;
            color.a = alpha;
            return SDL_Vertex{{float(x - offset * dy), float(y + offset * dx)}, color, {}};
        };
        const SDL_Vertex vertices[] = {
            vertex(line.x0, line.y0, -outer, 0), vertex(line.x1, line.y1, -outer, 0),
            vertex(line.x0, line.y0, -inner, 1), vertex(line.x1, line.y1, -inner, 1),
            vertex(line.x0, line.y0,  inner, 1), vertex(line.x1, line.y1,  inner, 1),
            vertex(line.x0, line.y0,  outer, 0), vertex(line.x1, line.y1,  outer, 0)
        };
        constexpr int indices[] = {0, 1, 2, 2, 1, 3, 2, 3, 4, 4, 3, 5, 4, 5, 6, 6, 5, 7};
        if (!SDL_RenderGeometry(renderer, nullptr, vertices, 8, indices, 18)) {
            return false;
        }
    }
    return SDL_RenderPresent(renderer);
}
}
