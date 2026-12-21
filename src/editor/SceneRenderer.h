#pragma once

#include "Camera.h"
#include "Scene.h"
#include <SDL3/SDL.h>

namespace editor
{
class SceneRenderer
{
public:
    bool draw(SDL_Renderer* renderer, const Camera& camera, const Scene& scene, float axisWidth);
    void reset();

private:
    SDL_Texture* texture = nullptr;
    std::vector<double> depths;
    std::vector<Vec3> vertices;
};
}
