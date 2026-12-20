#pragma once

namespace editor
{
// Save preferences in display-independent pixels. Narrow windows can temporarily
// reduce the visible widths without changing what the user dragged them to.
struct PanelSizes
{
    double left = 244;
    double right = 280;
    double outlinerFraction = 0.45;
};

enum class Divider { None, Left, Right, Horizontal };

struct Layout
{
    int width;
    int height;
    int dpi;
    int gap;
    int leftWidth;
    int rightWidth;
    int outlinerHeight;

    int viewportX() const { return leftWidth + gap; }
    int rightX() const { return width - rightWidth; }
    int viewportWidth() const { return rightX() - gap - viewportX(); }
    int propertiesY() const { return outlinerHeight + gap; }

    Divider hitTest(int x, int y) const;
    PanelSizes drag(Divider divider, int dx, int dy) const;
};

int pixels(double units, int dpi);
Layout computeLayout(int width, int height, int dpi, const PanelSizes& sizes);
}
