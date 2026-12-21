#pragma once

#include "common/Model.h"

namespace editor
{
// A square, top-down image of opaque 0xAARRGGBB pixels for a Windows image list.
std::vector<std::uint32_t> renderThumbnail(const tykal::Model& model, int size);
}
