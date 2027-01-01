#pragma once

#include "EditMode.h"
#include "Gizmo.h"
#include "Scene.h"
#include "Selection.h"
#include <SDL3/SDL.h>

namespace editor
{
class SceneRenderer
{
public:
    bool draw(SDL_Renderer* renderer, const Camera& camera, const Scene& scene, float axisWidth, const ObjectSelection& selection,
              int highlight = -1, GizmoMode mode = GizmoMode::Translate,
              TransformSettings settings = {}, const EditMode* edit = nullptr);
    int pick(int x, int y, int clientWidth, int clientHeight) const;
    void reset();

private:
    SDL_Texture* texture = nullptr;
    int pickRadius = 0;
    int imageWidth = 0, imageHeight = 0;
    std::vector<int> owners;
    std::vector<double> depths;
    std::vector<Vec3> world;
    std::vector<Vec3> vertices;
};
}
