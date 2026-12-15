#include "core/projection.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace iso {

int projectedWallWidth(int sourceWidth, double scale) {
    return std::max(1, static_cast<int>(std::lround(sourceWidth * scale * kWallWidthRatio)));
}

Image projectFacade(const Image& front, double scale, Facing facing) {
    if (!(scale > 0)) throw std::invalid_argument("scale must be positive");
    const int width = projectedWallWidth(front.width(), scale);
    const int height = std::max(1, static_cast<int>(std::lround(front.height() * scale)));
    const Image flat = resizeArea(front, width, height);

    Image out(width, height + (width - 1) / 2);
    for (int x = 0; x < width; ++x) {
        // A wall facing left has its near corner on the right, so it drops rightwards.
        const int shift = (facing == Facing::Left ? x : width - 1 - x) / 2;
        for (int y = 0; y < height; ++y) out.at(x, y + shift) = flat.at(x, y);
    }
    return out;
}

}  // namespace iso
