#pragma once
#include <functional>

#include "core/image.hpp"

namespace iso {

struct Box {
    int x = 0, y = 0, width = 0, height = 0;
    bool empty() const { return width <= 0 || height <= 0; }
};

// Smallest box around the solid pixels.
Box contentBox(const Image& image);
Image crop(const Image& image, Box box);
Image mirrored(const Image& image);

// Most typical colour along the image border.
Rgba borderColor(const Image& image);

// Makes a plain background transparent, starting from the image border.
Image removePlainBackground(const Image& image, int tolerance = 45);

// Keeps only the largest connected solid part.
void keepLargestPart(Image& image);

// Removes connected areas of at least `minPixels` whose pixels all match the background.
void clearGaps(Image& cutout, const std::function<bool(Rgba)>& isBackground, int minPixels);

// Sum of the differences per channel.
int colorDistance(Rgba a, Rgba b);

// Brings back see-through areas that the subject fully surrounds, such as dark windows.
void fillHoles(Image& cutout, const Image& original);

// Shrinks the solid area, removing pixels that mixed with the background.
void trimEdge(Image& image, int pixels);

// Places the image on an opaque background with a margin on each side.
Image onBackground(const Image& image, Rgba background, int margin);

}  // namespace iso
