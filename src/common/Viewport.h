#pragma once

#include <SDL3/SDL.h>

namespace tykal
{
// The game and editor share the same empty view until scene rendering is added.
inline bool drawViewport(SDL_Window* window)
{
    // SDL can replace the window surface on a resize. Acquire it on each redraw.
    SDL_Surface* surface = SDL_GetWindowSurface(window);
    if (!surface) {
        return false;
    }

    const Uint32 background = SDL_MapSurfaceRGB(surface, 35, 40, 48);
    return SDL_FillSurfaceRect(surface, nullptr, background) && SDL_UpdateWindowSurface(window);
}

inline bool needsRedraw(const SDL_Event& event)
{
    return event.type == SDL_EVENT_WINDOW_EXPOSED ||
           event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED ||
           event.type == SDL_EVENT_WINDOW_RESTORED;
}
}
