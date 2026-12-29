#pragma once

#include <algorithm>
#include <cstdint>
#include <cstddef>
#include <vector>

namespace editor
{
// Preserve click order for the outliner caret, with constant-time membership
// tests for the viewport's per-pixel outline pass.
class ObjectSelection
{
public:
    const std::vector<int>& indices() const { return order; }
    bool contains(int index) const
    {
        return index >= 0 && size_t(index) < flags.size() && flags[index];
    }
    bool multiple() const { return order.size() > 1; }
    int active() const { return order.empty() ? -1 : order.back(); }
    int single() const { return multiple() ? -1 : active(); }

    void select(int index, bool toggle = false)
    {
        if (!toggle) {
            for (int i : order) flags[i] = false;
            order.clear();
        }
        if (index < 0) return;
        if (contains(index)) {
            flags[index] = false;
            order.erase(std::find(order.begin(), order.end(), index));
        } else {
            if (size_t(index) >= flags.size()) flags.resize(size_t(index) + 1);
            flags[index] = true;
            order.push_back(index);
        }
    }

private:
    std::vector<int> order;
    std::vector<bool> flags;
};

// Trace the visible silhouette on the inside so foreground objects stay intact.
// Compare placement IDs, never triangle IDs or mesh filenames.
inline void outlineSelection(const std::vector<int>& owners, int width, int height, const ObjectSelection& selection,
                             int radius, std::uint32_t* pixels, int stride, std::uint32_t color)
{
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const auto i = std::size_t(y) * width + x;
            const int selected = owners[i];
            if (!selection.contains(selected)) continue;
            for (int d = 1; d <= radius; ++d) {
                const auto step = std::size_t(d) * width;
                if ((x >= d && owners[i - d] != selected) ||
                    (x + d < width && owners[i + d] != selected) ||
                    (y >= d && owners[i - step] != selected) ||
                    (y + d < height && owners[i + step] != selected)) {
                    pixels[std::size_t(y) * stride + x] = color;
                    break;
                }
            }
        }
    }
}
}
