#pragma once

#include <cstdint>
#include <cstddef>
#include <vector>

namespace editor
{
// Trace the visible silhouette on the inside so foreground objects stay intact.
// Compare placement IDs, never triangle IDs or mesh filenames.
inline void outlineSelection(const std::vector<int>& owners, int width, int height, int selected,
                             int radius, std::uint32_t* pixels, int stride, std::uint32_t color)
{
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const auto i = std::size_t(y) * width + x;
            if (owners[i] != selected) continue;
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
