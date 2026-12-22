#pragma once

#include "math/Vector.h"
#include <algorithm>

namespace editor
{
struct TransformSettings
{
    bool snap = false;
    bool local = false;
    int step = 2;

    void adjust(int direction) { step = std::clamp(step + direction, 0, 4); }

    double spacing() const
    {
        constexpr double metres[] = {0.01, 0.1, 1, 10, 100};
        return metres[step];
    }

    double quantize(double value) const
    {
        if (!snap) return value;
        // Use integer centimetres for the two sub-metre grids.
        const double unit = spacing();
        const double rounded = unit < 1 ? std::round(value * (1 / unit)) / (1 / unit)
                                        : std::round(value / unit) * unit;
        return rounded == 0 ? 0 : rounded;
    }

    tykal::math::Vec3 placement(tykal::math::Vec3 p) const
    {
        return {quantize(p.x), quantize(p.y), quantize(p.z)};
    }
};
}
