#pragma once

#include <cmath>

namespace tykal::math
{
struct Vec2
{
    double x = 0;
    double y = 0;
};

struct Vec3
{
    double x = 0;
    double y = 0;
    double z = 0;
};

inline constexpr Vec3 axisX{1, 0, 0};
inline constexpr Vec3 axisY{0, 1, 0};
inline constexpr Vec3 axisZ{0, 0, 1};

constexpr Vec2 operator+(Vec2 a, Vec2 b) { return {a.x + b.x, a.y + b.y}; }
constexpr Vec2 operator-(Vec2 a, Vec2 b) { return {a.x - b.x, a.y - b.y}; }
constexpr Vec2 operator-(Vec2 v) { return {-v.x, -v.y}; }
constexpr Vec2 operator*(Vec2 v, double s) { return {v.x * s, v.y * s}; }
constexpr Vec2 operator*(double s, Vec2 v) { return v * s; }
constexpr Vec2 operator/(Vec2 v, double s) { return {v.x / s, v.y / s}; }

constexpr Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
constexpr Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
constexpr Vec3 operator-(Vec3 v) { return {-v.x, -v.y, -v.z}; }
constexpr Vec3 operator*(Vec3 v, double s) { return {v.x * s, v.y * s, v.z * s}; }
constexpr Vec3 operator*(double s, Vec3 v) { return v * s; }
constexpr Vec3 operator/(Vec3 v, double s) { return {v.x / s, v.y / s, v.z / s}; }

constexpr double dot(Vec2 a, Vec2 b) { return a.x * b.x + a.y * b.y; }
constexpr double dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

// The signed 2D cross product is the Z component of the 3D result.
constexpr double cross(Vec2 a, Vec2 b) { return a.x * b.y - a.y * b.x; }
constexpr Vec2 perpendicular(Vec2 v) { return {-v.y, v.x}; }

constexpr Vec3 cross(Vec3 a, Vec3 b)
{
    return {a.y * b.z - a.z * b.y,
            a.z * b.x - a.x * b.z,
            a.x * b.y - a.y * b.x};
}

constexpr double lengthSquared(Vec2 v) { return dot(v, v); }
constexpr double lengthSquared(Vec3 v) { return dot(v, v); }
constexpr double distanceSquared(Vec2 a, Vec2 b) { return lengthSquared(b - a); }
constexpr double distanceSquared(Vec3 a, Vec3 b) { return lengthSquared(b - a); }

inline double length(Vec2 v) { return std::hypot(v.x, v.y); }
inline double length(Vec3 v) { return std::hypot(v.x, v.y, v.z); }
inline double distance(Vec2 a, Vec2 b) { return length(b - a); }
inline double distance(Vec3 a, Vec3 b) { return length(b - a); }

// A zero vector has no direction. Keep it zero for stationary input.
inline Vec2 normalized(Vec2 v)
{
    const double magnitude = length(v);

    return magnitude == 0 ? Vec2{} : v / magnitude;
}

inline Vec3 normalized(Vec3 v)
{
    const double magnitude = length(v);

    // Vec3{} initializes a zero vector, where all components are initialized to 0.
    return magnitude == 0 ? Vec3{} : v / magnitude;
}

// Leave t unclamped so callers can also extrapolate.
constexpr Vec2 lerp(Vec2 a, Vec2 b, double t) { return a + (b - a) * t; }
constexpr Vec3 lerp(Vec3 a, Vec3 b, double t) { return a + (b - a) * t; }
}
