#include "editor/Layout.h"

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

void checkBounds(const Layout& l)
{
    check(l.leftWidth >= 0 && l.rightWidth >= 0 && l.viewportWidth() >= 0, "Negative width");
    check(l.outlinerHeight >= 0 && l.propertiesY() <= l.height, "Invalid right panel heights");
    check(l.leftWidth + l.viewportWidth() + l.rightWidth + 2 * l.gap == l.width, "Horizontal gap");
    if (l.width >= pixels(640, l.dpi)) {
        check(l.viewportWidth() >= pixels(224, l.dpi), "Viewport too narrow");
        check(l.leftWidth >= pixels(192, l.dpi) && l.rightWidth >= pixels(192, l.dpi), "Sidebar too narrow");
    }
}
}

int main()
{
    for (int dpi : {96, 120, 144, 168, 192, 240, 288, 384}) {
        const int w = pixels(1280, dpi);
        const int h = pixels(720, dpi);
        Layout l = computeLayout(w, h, dpi, {});
        check(l.hitTest(l.leftWidth, 0) == Divider::Left, "Left hit test");
        check(l.hitTest(l.rightX() - 1, 0) == Divider::Right, "Right hit test");
        check(l.hitTest(w - 1, l.outlinerHeight) == Divider::Horizontal, "Horizontal hit test");
        check(l.hitTest(l.viewportX(), l.outlinerHeight) == Divider::None, "Viewport captured");
        check(l.hitTest(w, l.outlinerHeight) == Divider::None, "Outside window");

        const auto left = computeLayout(w, h, dpi, l.drag(Divider::Left, 31, 0));
        const auto right = computeLayout(w, h, dpi, l.drag(Divider::Right, -27, 0));
        const auto top = computeLayout(w, h, dpi, l.drag(Divider::Horizontal, 0, 53));
        check(left.leftWidth == l.leftWidth + 31 && left.rightWidth == l.rightWidth, "Left drag");
        check(right.rightWidth == l.rightWidth + 27 && right.leftWidth == l.leftWidth, "Right drag");
        check(top.outlinerHeight == l.outlinerHeight + 53 && top.viewportWidth() == l.viewportWidth(), "Height drag");

        for (int width = 0; width < w; width += 7) {
            const int height = width * 9 / 16;
            const auto small = computeLayout(width, height, dpi, {});
            checkBounds(small);
            for (int delta : {-10000, 0, 10000}) {
                for (Divider divider : {Divider::Left, Divider::Right, Divider::Horizontal}) {
                    const PanelSizes dragged = small.drag(divider, delta, delta);
                    checkBounds(computeLayout(width, height, dpi, dragged));
                }
            }
        }
    }
    std::cout << "Layout tests passed at eight display scales.\n";
}
