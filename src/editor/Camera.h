#pragma once

#include "math/Vector.h"

namespace editor
{
using tykal::math::Vec3;

struct ScreenLine
{
    double x0, y0, x1, y1;
};

class Camera
{
public:
    Camera();

    Camera(Vec3 eyePosition, double yawRadians, double pitchRadians)
        : eye(eyePosition), yaw(yawRadians), pitch(pitchRadians) {}
    double yawRadians() const { return yaw; }
    double pitchRadians() const { return pitch; }

    bool sameView(const Camera& other) const
    {
        return eye.x == other.eye.x && eye.y == other.eye.y && eye.z == other.eye.z &&
               yaw == other.yaw && pitch == other.pitch;
    }

    void look(double dx, double dy);
    void move(double forward, double right, double up, double seconds);
    Vec3 position() const { return eye; }

    // Clip a world-space segment to the view before projecting it into pixels.
    bool project(Vec3 start, Vec3 end, int width, int height, ScreenLine& line) const;

private:
    Vec3 eye{1.2, 1.0, 1.6};
    double yaw;
    double pitch;
    Vec3 forward() const;
    Vec3 right() const;
};
}
