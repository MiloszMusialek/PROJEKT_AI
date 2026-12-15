#pragma once
#include <vector>

#include "core/image.hpp"

namespace iso {

struct PixelizeOptions {
    int colors = 32;   // most colours the sprite may use
    int minSpeck = 3;  // loose groups of fewer pixels than this are removed
};

// Picks up to `colors` opaque colours that represent the visible pixels.
// The same image always gives the same palette.
std::vector<Rgba> buildPalette(const Image& image, int colors);

// Replaces visible pixels with their nearest palette colour and makes every pixel
// either fully solid or fully transparent.
void applyPalette(Image& image, const std::vector<Rgba>& palette);

// Removes loose groups of fewer than `minSize` solid pixels.
void removeSpecks(Image& image, int minSize);

// Resize, limit colours and clean up.
Image pixelize(const Image& source, int width, int height, const PixelizeOptions& options = {});

// Same, with a palette shared between sprites, such as a character's 8 directions.
Image pixelize(const Image& source, int width, int height, const std::vector<Rgba>& palette,
               int minSpeck = 3);

}  // namespace iso
