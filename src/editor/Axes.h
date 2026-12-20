#pragma once

#include "Camera.h"
#include <SDL3/SDL.h>

namespace editor
{
bool drawAxes(SDL_Renderer* renderer, const Camera& camera, float thickness);
}
