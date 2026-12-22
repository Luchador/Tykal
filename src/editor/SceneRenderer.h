#pragma once

#include "Camera.h"
#include "Scene.h"
#include <SDL3/SDL.h>

namespace editor
{
class SceneRenderer
{
public:
    bool draw(SDL_Renderer* renderer, const Camera& camera, const Scene& scene, float axisWidth, int selected,
              int highlight = -1);
    int pick(int x, int y, int clientWidth, int clientHeight) const;
    void reset();

private:
    SDL_Texture* texture = nullptr;
    int imageWidth = 0, imageHeight = 0;
    std::vector<int> owners;
    std::vector<double> depths;
    std::vector<Vec3> world;
    std::vector<Vec3> vertices;
};
}
