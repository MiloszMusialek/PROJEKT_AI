#include "core/tiles.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "core/color.hpp"

namespace iso {
namespace {

// 0 at the edges of the texture, 1 once 20% of the way in.
double edgeWeight(int position, int length) {
    const double t = (position + 0.5) / length;
    const double s = std::clamp(std::min(t, 1.0 - t) / 0.2, 0.0, 1.0);
    return s * s * (3 - 2 * s);
}

Rgba blend(Rgba a, Rgba b, double weightOfA) {
    ColorSum sum;
    sum.add(a, weightOfA);
    sum.add(b, 1.0 - weightOfA);
    return sum.average();
}

int wrap(double value, int size) {
    const double fraction = value - std::floor(value);
    return std::min(size - 1, static_cast<int>(fraction * size));
}

}  // namespace

bool insideTile(int x, int y, int width) {
    const int height = width / 2;
    if (x < 0 || y < 0 || x >= width || y >= height) return false;
    const int row = std::min(y, height - 1 - y);
    const int half = 2 * row + 1;  // rows are 2, 6, 10, ... pixels wide
    return x >= width / 2 - half && x < width / 2 + half;
}

Image makeSeamless(const Image& texture) {
    const int w = texture.width(), h = texture.height();
    // Each pass mixes in a copy shifted by half. The copy is continuous across the
    // edge, and its own seam falls in the middle, where its weight is zero.
    Image horizontal(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            horizontal.at(x, y) =
                blend(texture.at(x, y), texture.at((x + w / 2) % w, y), edgeWeight(x, w));
    Image out(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            out.at(x, y) =
                blend(horizontal.at(x, y), horizontal.at(x, (y + h / 2) % h), edgeWeight(y, h));
    return out;
}

Image makeGroundTile(const Image& texture, int width) {
    if (width < 4 || width % 4 != 0)
        throw std::invalid_argument("tile width must be a multiple of 4");
    const int height = width / 2;
    const Image source = resizeArea(makeSeamless(texture), width, width);

    constexpr int kSamples = 4;
    Image tile(width, height);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            if (!insideTile(x, y, width)) continue;
            ColorSum sum;
            for (int j = 0; j < kSamples; ++j) {
                for (int i = 0; i < kSamples; ++i) {
                    const double sx = (x + (i + 0.5) / kSamples) / width - 0.5;
                    const double sy = (y + (j + 0.5) / kSamples) / height - 0.5;
                    // Undo the projection: rotate back by 45 degrees, unsquash.
                    sum.add(source.at(wrap(sy + sx + 0.5, width), wrap(sy - sx + 0.5, width)));
                }
            }
            tile.at(x, y) = sum.average();
            tile.at(x, y).a = 255;
        }
    }
    return tile;
}

}  // namespace iso
