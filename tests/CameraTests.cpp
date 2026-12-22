#include "editor/Camera.h"
#include "editor/Gizmo.h"

#include <cmath>
#include <cstdlib>
#include <iostream>

using namespace editor;

namespace
{
void check(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

bool close(double a, double b)
{
    return std::abs(a - b) < 1e-8;
}
}

int main()
{
    Camera camera;
    const auto view = camera.projection(800, 600);
    check(close(tykal::math::length(view.dropPosition(400, 300)), 0), "Center drop missed origin");
    const auto ground = view.dropPosition(610, 410);
    const auto mouse = view.screen(view.toView(ground));
    check(ground.y == 0 && close(mouse.x, 610) && close(mouse.y, 410), "Drop missed cursor");
    const auto sky = view.dropPosition(300, 0);
    check(close(tykal::math::distance(sky, view.eye), 5), "Sky drop fallback");
    const Vec3 pivot{0.12, 0.2, -0.15};
    const Gizmo gizmo(view, pivot, 1.5);
    check(gizmo.hit(gizmo.center) == -1, "Pivot must not steal model clicks");
    for (int i = 0; i < 3; ++i) {
        const auto& h = gizmo.handles[i];
        check(gizmo.hit(gizmo.center + h.direction * h.length) == i, "Missed arrowhead");
        check(gizmo.hit(gizmo.center + h.direction * 40) == i, "Missed shaft");
        for (double distance : {-0.25, 0.0, 0.3}) {
            const auto movement = h.axis * distance;
            const auto point = view.screen(view.toView(pivot + movement));
            const auto delta = point - gizmo.center + tykal::math::perpendicular(h.direction) * 13;
            check(close(tykal::math::length(gizmo.displacement(i, delta) - movement), 0),
                  "Perspective drag or off-axis constraint");
        }
    }
    check(!Gizmo(view, view.eye - view.forward, 1).depth, "Gizmo behind camera");
    const Gizmo rings(view, pivot, 1, GizmoMode::Rotate);
    const tykal::ModelInstance instance{"test.glb", pivot, {}, {1, 2, 3}};
    constexpr double Vec3::*components[] = {&Vec3::x, &Vec3::y, &Vec3::z};
    const Gizmo scales(view, pivot, 1.5, GizmoMode::Scale, {0, 90, 0});
    check(close(scales.handles[0].axis.z, -1), "Scale axes must follow model orientation");
    check(scales.hit(scales.center) == 3, "Uniform scale target");
    GizmoDrag uniform{scales, scales.center, instance, 0, 3};
    check(close(tykal::math::distance(uniform.update(scales.center + Gizmo::Vec2{0, -150}).scale,
                                      {2, 4, 6}), 0), "Uniform scale must preserve ratios");
    for (int i = 0; i < 3; ++i) {
        const auto& ring = rings.rings[i];
        const auto start = rings.center + ring.point(0);
        check(rings.hit(start) == i, "Missed rotation ring");
        GizmoDrag turn{rings, start, instance, 0, i};
        for (int step = 1; step <= 120; ++step) {
            const auto result = turn.update(rings.center + ring.point(step));
            check(close(result.rotationDegrees.*components[i], 360.0 * step / Gizmo::segments),
                  "Rotation discontinuity");
            check(close(result.rotationDegrees.*components[(i + 1) % 3], 0), "Wrong rotation channel");
        }
        const auto& h = scales.handles[i];
        const auto tip = scales.center + h.direction * h.length;
        check(scales.hit(tip) == i, "Missed scale handle");
        GizmoDrag resize{scales, tip, instance, 0, i};
        const auto result = resize.update(tip - h.direction * 150);
        check(close(result.scale.*components[i], 0.5 * (i + 1)), "Wrong scale factor");
        check(close(result.scale.*components[(i + 1) % 3], instance.scale.*components[(i + 1) % 3]),
              "Unexpected change on other scale axis");
    }
    const Vec3 initial = camera.position();
    ScreenLine x, y, z;
    check(camera.project({}, {0.5, 0, 0}, 800, 600, x) &&
          camera.project({}, {0, 0.5, 0}, 800, 600, y) &&
          camera.project({}, {0, 0, 0.5}, 800, 600, z), "Axes missing");
    check(close(x.x0, 400) && close(x.y0, 300), "Origin should be centered");
    check(x.x1 > 400 && z.x1 < 400 && close(y.x1, 400) && y.y1 < 300, "Incorrect orientation");

    camera.move(0, 0, 1, 1);
    check(close(camera.position().x, initial.x) && close(camera.position().z, initial.z) &&
          close(camera.position().y, initial.y + 1.5), "E must move along world Y");
    camera.move(0, 0, -1, 1);
    check(close(tykal::math::distance(initial, camera.position()), 0), "Q did not reverse E");

    camera.move(1, 1, 0, 1);
    check(close(tykal::math::distance(initial, camera.position()), 1.5), "Diagonal speed");
    for (int i = 0; i < 60; ++i) {
        camera.move(-1, -1, 0, 1.0 / 60);
    }
    check(close(tykal::math::distance(initial, camera.position()), 0), "Frame rate affected travel");

    camera.look(20, -15);
    check(camera.project({}, {0, 0.5, 0}, 800, 600, y) && y.x0 < 400 && y.y0 > 300,
          "Looking up and right should move the origin down and left");
    camera.look(0, -100000);
    camera.move(1, 0, 0, 1);
    check(camera.position().y > initial.y + 1.49, "Pitch limit");

    camera = Camera{};
    check(camera.project({-100, 0, 75}, {100, 0, -75}, 800, 600, x) &&
          close(x.x0, 0) && close(x.x1, 800), "Screen clipping");
    check(camera.project(initial, {}, 800, 600, x) && std::isfinite(x.x0), "Near clipping");
    check(!camera.project({}, {0, 0.5, 0}, 0, 600, y), "Zero width");
    camera.move(1, 0, 0, 2);
    check(!camera.project({}, {0, 0.5, 0}, 800, 600, y), "Origin behind camera");
    std::cout << "Camera tests passed.\n";
}
