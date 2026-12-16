#include "pipeline/backdrop.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "core/cutout.hpp"
#include "pipeline/background.hpp"

namespace iso {
namespace {

constexpr Backdrop kBackdrops[] = {{{200, 200, 200, 255}, "light grey"},
                                   {{60, 110, 240, 255}, "bright blue"},
                                   {{240, 60, 220, 255}, "bright pink"}};

// Vivid backdrops are recognised by hue, so shaded places count as well.
bool isBackdrop(Rgba p, Rgba backdrop) {
    const auto split = [](Rgba c, double (&out)[3]) {
        const double mean = (c.r + c.g + c.b) / 3.0;
        out[0] = c.r - mean;
        out[1] = c.g - mean;
        out[2] = c.b - mean;
        return std::sqrt(out[0] * out[0] + out[1] * out[1] + out[2] * out[2]);
    };
    double a[3], b[3];
    const double strength = split(p, a), vivid = split(backdrop, b);
    if (vivid < 60) return colorDistance(p, backdrop) <= 36;
    return strength > 0.45 * vivid && a[0] * b[0] + a[1] * b[1] + a[2] * b[2] > 0.95 * strength * vivid;
}

}  // namespace

const Backdrop& pickBackdrop(const Image& cutout) {
    const Backdrop* best = nullptr;
    double least = 0;
    for (const Backdrop& b : kBackdrops) {
        double matching = 0, solid = 1;
        for (Rgba p : cutout.pixels()) {
            if (p.a < 128) continue;
            ++solid;
            // Light changes when an object is turned, so no grey or white object can stand on grey.
            const bool neutral = std::max({p.r, p.g, p.b}) - std::min({p.r, p.g, p.b}) < 30 && p.g > 100;
            matching += isBackdrop(p, b.color) || (&b == &kBackdrops[0] && neutral);
        }
        if (matching < 0.05 * solid) return b;
        if (!best || matching < least) {
            best = &b;
            least = matching;
        }
    }
    return *best;
}

Image framed(const Image& cutout, int width, int height, double fill, Rgba background) {
    const double s = fill * std::min(static_cast<double>(width) / cutout.width(), static_cast<double>(height) / cutout.height());
    const int w = std::max(1, static_cast<int>(std::lround(cutout.width() * s)));
    const int h = std::max(1, static_cast<int>(std::lround(cutout.height() * s)));
    const Image small = resizeArea(cutout, w, h);
    Image out(width, height, background);
    const int ox = (width - w) / 2, oy = (height - h) / 2;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            if (small.at(x, y).a >= 128) {
                out.at(x + ox, y + oy) = small.at(x, y);
                out.at(x + ox, y + oy).a = 255;
            }
    return out;
}

Image withoutBackdrop(const Settings& settings, const Image& image) {
    Image out = removePlainBackground(image);
    const Rgba color = borderColor(image);
    clearGaps(out, [&](Rgba p) { return isBackdrop(p, color); }, 24);
    // The subject finder tells a cast shadow from the subject.
    const Image subject = cutOutSubject(settings, image, false);
    for (int y = 0; y < out.height(); ++y)
        for (int x = 0; x < out.width(); ++x)
            if (subject.at(x, y).a < 128) out.at(x, y) = {};
    keepLargestPart(out);
    trimEdge(out, 1);
    keepLargestPart(out);
    return out;
}

bool hasPlainBackground(const Image& image) {
    const Rgba typical = borderColor(image);
    int near = 0, all = 0;
    const auto look = [&](int x, int y) {
        const Rgba p = image.at(x, y);
        ++all;
        near += p.a == 255 &&
                std::abs(p.r - typical.r) + std::abs(p.g - typical.g) + std::abs(p.b - typical.b) < 30;
    };
    for (int x = 0; x < image.width(); ++x) look(x, 0), look(x, image.height() - 1);
    for (int y = 0; y < image.height(); ++y) look(0, y), look(image.width() - 1, y);
    return near > 0.95 * all;
}

}  // namespace iso
