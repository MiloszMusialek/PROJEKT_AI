#pragma once
#include "core/image.hpp"

namespace iso {

// True when a pixel belongs to the 2:1 diamond of a tile `width` pixels wide.
// Diamonds placed on the isometric grid cover every pixel exactly once.
bool insideTile(int x, int y, int width);

// Blends opposite edges so the texture repeats without visible seams.
Image makeSeamless(const Image& texture);

// Turns a flat texture into an isometric ground tile of width x width/2 pixels.
Image makeGroundTile(const Image& texture, int width);

}  // namespace iso
