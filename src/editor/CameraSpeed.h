#pragma once

#include <algorithm>

namespace editor
{
class CameraSpeed
{
    // Finer control near the slow end. Wheel and slider share the same stops.
    static constexpr double rates[] = {
        0.1, 0.15, 0.2, 0.25, 0.3, 0.4, 0.5, 0.6, 0.75, 1, 1.25, 1.5, 2, 2.5, 3,
        4, 5, 6, 8, 10, 12, 15, 20, 25, 30, 40, 50, 60, 75, 90, 100
    };
    static constexpr int initial = 11;
    int index = initial;
    int remainder = 0;

public:
    static constexpr int maximum = int(sizeof(rates) / sizeof(rates[0])) - 1;
    static constexpr double defaultRate = rates[initial];
    int position() const { return index; }
    double metresPerSecond() const { return rates[index]; }

    void set(int value)
    {
        index = std::clamp(value, 0, maximum);
        remainder = 0;
    }

    void wheel(int delta)
    {
        // Win32 delivers 120 units per notch, sometimes in smaller pieces.
        remainder += delta;
        index = std::clamp(index + remainder / 120, 0, maximum);
        remainder %= 120;
    }
};
}
