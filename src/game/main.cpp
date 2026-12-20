#include "common/Viewport.h"
#include <SDL3/SDL_main.h>

namespace
{
bool runGame(SDL_Window* window)
{
    if (!tykal::drawViewport(window) || !SDL_ShowWindow(window)) {
        return false;
    }

    // An empty scene only needs to redraw when the window changes.
    SDL_Event event;
    while (SDL_WaitEvent(&event)) {
        if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
            return true;
        }
        if (tykal::needsRedraw(event) && !tykal::drawViewport(window)) {
            return false;
        }
    }
    return false;
}
}

int main(int, char**)
{
    SDL_SetAppMetadata("Tykal", "0.1.0", "com.tykal.game");
    SDL_Window* window = nullptr;
    if (SDL_Init(SDL_INIT_VIDEO)) {
        window = SDL_CreateWindow("Tykal", 1280, 720,
                                  SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN);
    }

    const bool success = window && runGame(window);
    if (!success) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Tykal", SDL_GetError(), nullptr);
    }
    if (window) {
        SDL_DestroyWindow(window);
    }
    SDL_Quit();
    return success ? 0 : 1;
}
