#pragma once

#include "Camera.h"
#include "TranslationGizmo.h"
#include <SDL3/SDL.h>

namespace editor
{
bool drawGizmo(SDL_Renderer* renderer, const TranslationGizmo& gizmo, int highlight);
bool drawAxes(SDL_Renderer* renderer, const Camera& camera, float thickness);
}
