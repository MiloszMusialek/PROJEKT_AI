#pragma once
#include <vector>

#include "core/image.hpp"

namespace iso {

struct PixelizeOptions {
    int colors = 32;   // most colours the sprite may use
    int minSpeck = 3;  // loose groups of fewer pixels than this are removed
    bool crisp = false;  // for small sprites: stronger shades and a dark outline
};

// Picks up to `colors` opaque colours that represent the visible pixels.
// The same image always gives the same palette.
std::vector<Rgba> buildPalette(const Image& image, int colors);

// Replaces visible pixels with their nearest palette colour and makes every pixel
// either fully solid or fully transparent.
void applyPalette(Image& image, const std::vector<Rgba>& palette);

// Removes loose groups of fewer than `minSize` solid pixels.
void removeSpecks(Image& image, int minSize);

// Gives redrawn art the colours of the picture it was drawn from, keeping its outlines.
// Both images must have the same size and show the subject in the same place.
// `radius` is the size of the areas whose colour is matched, `texture` (0 to 1) is how
// much of the original surface detail is mixed back in.
Image restoreColors(const Image& art, const Image& original, int radius, double texture);

// Shrinking blurs small sprites. This brings back contrast between neighbouring pixels and
// darkens the pixels along the outside. `outline` is how much of their light those keep.
void makeCrisp(Image& image, double sharpen = 1.3, double outline = 0.45);

// Resize, limit colours and clean up.
Image pixelize(const Image& source, int width, int height, const PixelizeOptions& options = {});

// Same, with a palette shared between sprites, such as a character's 8 directions.
Image pixelize(const Image& source, int width, int height, const std::vector<Rgba>& palette,
               int minSpeck = 3);

}  // namespace iso
