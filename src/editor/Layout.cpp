#include "Layout.h"

#include <algorithm>
#include <cmath>

namespace editor
{
namespace
{
constexpr int minPanelWidth = 156;
constexpr int minViewportWidth = 224;
constexpr int minPanelHeight = 96;
constexpr int dividerSize = 6;

int sideMinimum(int available, int dpi)
{
    return std::min(pixels(minPanelWidth, dpi), available / 3);
}

int clampHeight(int top, int available, int dpi)
{
    const int minimum = std::min(pixels(minPanelHeight, dpi), available / 2);
    return std::clamp(top, minimum, available - minimum);
}
}

int pixels(double units, int dpi)
{
    return static_cast<int>(std::lround(units * dpi / 96.0));
}

Layout computeLayout(int width, int height, int dpi, const PanelSizes& sizes)
{
    const int gap = std::min({pixels(dividerSize, dpi), width / 2, height});
    const int available = width - 2 * gap;
    const int minimum = sideMinimum(available, dpi);
    const int center = std::min(pixels(minViewportWidth, dpi), available - 2 * minimum);
    const int budget = available - center;
    int left = std::max(minimum, pixels(sizes.left, dpi));
    int right = std::max(minimum, pixels(sizes.right, dpi));

    if (left + right > budget) {
        // Share the available space while keeping both headings readable.
        left = std::clamp(static_cast<int>(std::lround(double(budget) * left / (left + right))),
                          minimum, budget - minimum);
        right = budget - left;
    }

    const int vertical = height - gap;
    const int top = static_cast<int>(std::lround(vertical * sizes.outlinerFraction));
    return {width, height, dpi, gap, left, right, clampHeight(top, vertical, dpi)};
}

Divider Layout::hitTest(int x, int y) const
{
    if (x < 0 || y < 0 || x >= width || y >= height) {
        return Divider::None;
    }
    if (x >= leftWidth && x < viewportX()) {
        return Divider::Left;
    }
    if (x >= rightX() - gap && x < rightX()) {
        return Divider::Right;
    }
    if (x >= rightX() && y >= outlinerHeight && y < propertiesY()) {
        return Divider::Horizontal;
    }
    return Divider::None;
}

PanelSizes Layout::drag(Divider divider, int dx, int dy) const
{
    // Use the geometry at mouse-down so hitting a limit never accumulates drift.
    const int available = width - 2 * gap;
    const int minimum = sideMinimum(available, dpi);
    const int budget = std::max(2 * minimum, available - pixels(minViewportWidth, dpi));
    const int vertical = height - gap;
    int left = leftWidth;
    int right = rightWidth;
    int top = outlinerHeight;

    switch (divider) {
    case Divider::Left:
        left = std::clamp(left + dx, minimum, budget - right);
        break;
    case Divider::Right:
        right = std::clamp(right - dx, minimum, budget - left);
        break;
    case Divider::Horizontal:
        top = clampHeight(top + dy, vertical, dpi);
        break;
    case Divider::None:
        break;
    }
    return {left * 96.0 / dpi, right * 96.0 / dpi, vertical ? double(top) / vertical : 0.5};
}
}
