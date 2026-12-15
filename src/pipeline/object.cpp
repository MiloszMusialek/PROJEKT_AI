#include "pipeline/object.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <stdexcept>

#include "core/pixelizer.hpp"
#include "core/straighten.hpp"
#include "pipeline/background.hpp"
#include "pipeline/image_model.hpp"

namespace iso {
namespace {

// Gaps in an object are found by the backdrop's colour, so it must not occur in the object.
struct Backdrop {
    Rgba color;
    const char* name;
};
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

// As with buildings, Qwen looks down too steeply. A taller object evens that out.
constexpr double kTaller = 1.3;
constexpr double kMostAngleError = 4;
constexpr int kAttempts = 3;
constexpr int kCanvas = 1024;

const char* const kView =
    " elevated shot medium shot. Isometric orthographic projection seen from above at 30 degrees, all parallel "
    "edges stay parallel, vertical lines stay vertical. The same single object, complete, with the same shape, "
    "materials and colours. Even soft light, no ground, no grass, no shadow. Plain ";

const char* const kRedraw =
    "Convert this picture to clean 16-bit pixel art. Show only the object: remove ground, soil, grass and ground "
    "shadow. Keep the exact same shape, position, angle, materials and colours. Every part is clearly "
    "three-dimensional, softly lit from the upper left. Large visible square pixels, flat clusters of colour, "
    "small palette, thin dark outlines. Plain ";

// Fits the cut-out into a square picture with room around it.
Image framed(const Image& cutout, double fill, Rgba background) {
    const double s = fill * kCanvas / std::max(cutout.width(), cutout.height());
    const int w = std::max(1, static_cast<int>(std::lround(cutout.width() * s)));
    const int h = std::max(1, static_cast<int>(std::lround(cutout.height() * s)));
    const Image small = resizeArea(cutout, w, h);
    Image out(kCanvas, kCanvas, background);
    const int ox = (kCanvas - w) / 2, oy = (kCanvas - h) / 2;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            if (small.at(x, y).a >= 128) {
                out.at(x + ox, y + oy) = small.at(x, y);
                out.at(x + ox, y + oy).a = 255;
            }
    return out;
}

// Objects can have gaps, such as between branches, so enclosed background goes too.
// The subject finder tells a cast shadow from the object.
Image withoutBackdrop(const Settings& settings, const Image& image) {
    Image out = removePlainBackground(image);
    const Rgba color = borderColor(image);
    clearGaps(out, [&](Rgba p) { return isBackdrop(p, color); }, 24);
    const Image subject = cutOutSubject(settings, image, false);
    for (int y = 0; y < out.height(); ++y)
        for (int x = 0; x < out.width(); ++x)
            if (subject.at(x, y).a < 128) out.at(x, y) = {};
    keepLargestPart(out);
    trimEdge(out, 1);
    keepLargestPart(out);
    return out;
}

Image cutGenerated(const Settings& settings, const Image& image) {
    const Image out = withoutBackdrop(settings, image);
    return crop(out, contentBox(out));
}

// True when the picture is opaque and has one colour all around its border.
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

// How high the object reaches above the ground corner nearest to the viewer.
int cornerHeight(const Image& cutout, const GroundFit& fit) {
    for (int y = 0; y < fit.cornerY; ++y)
        if (cutout.at(std::clamp(fit.cornerX, 0, cutout.width() - 1), y).a >= 128) return fit.cornerY - y;
    return 0;
}

// Straight edges on the 2:1 grid, with the height the reference asks for.
// `wantedHeight` is relative to the width of the front on screen.
Image straightenObject(const Settings& settings, const Image& turned, double wantedHeight, double& error) {
    const Image global = straightenGlobal(turned);
    EdgeStretch stretch;
    Image out;
    for (int round = 0; round < 2; ++round) {
        out = cutGenerated(settings, straightenMesh(global, stretch));
        if (out.empty()) return out;
        const GroundFit fit = measureGround(out);
        error = std::max(std::abs(fit.left - 26.565), std::abs(fit.right - 26.565));
        if (error < 8) {
            out = levelGround(out, fit);
            out = crop(out, contentBox(out));
        }
        // Sloped roofs are lower at the corner, so only clearly squashed objects are stretched.
        const int height = cornerHeight(out, measureGround(out));
        const double missing = height > 0 && fit.frontWidth > 0 ? 0.8 * wantedHeight * fit.frontWidth / height : 1;
        if (missing < 1.08) break;
        stretch.vertical = std::min(missing, 1.5);
    }
    return out;
}

// Width at the bottom, where the object stands.
int baseWidth(const Image& cutout) {
    const int from = cutout.height() - std::max(1, cutout.height() / 12);
    const Box base = contentBox(crop(cutout, {0, from, cutout.width(), cutout.height() - from}));
    return std::max(1, base.width);
}

}  // namespace

Size objectSize(const ObjectRequest& request, Box content) {
    const double scale = request.height * request.referenceSize / std::max(1, content.height);
    const double width = content.width * scale;
    const bool edged = request.shape == ObjectShape::Edged;
    return {static_cast<int>(std::lround(width * (edged ? 1.3 : 1))),
            static_cast<int>(std::lround(content.height * scale + (edged ? 0.5 * width : 0)))};
}

ObjectResult generateObject(const Settings& settings, const ObjectRequest& request, const Job& job) {
    job.step("Removing the background", 0.01);
    Image cut = cutOutSubject(settings, request.front, false);
    const Box content = contentBox(cut);
    // A cut-out can lose parts that look like the background, such as white stripes on white
    // paper. Qwen understands those, so it gets the picture as it is when that is clean enough.
    const bool plain = hasPlainBackground(request.front);
    Image drawn = crop(plain ? request.front : cut, content);
    cut = crop(cut, content);
    const double scale = request.height * request.referenceSize / cut.height();
    const bool edged = request.shape == ObjectShape::Edged;
    // Edged objects are handled with the front on the left. For the other side, mirror before
    // and after, but not while drawing, so the light always comes from the same side.
    const bool right = edged && request.facing == Facing::Right;
    if (right) {
        cut = mirrored(cut);
        drawn = mirrored(drawn);
    }
    const Backdrop& backdrop = pickBackdrop(cut);
    const std::string ending = std::string(backdrop.name) + " background.";
    const Image reference =
        framed(resizeArea(drawn, drawn.width(), static_cast<int>(std::lround(drawn.height() * kTaller))), 0.8,
               plain ? borderColor(request.front) : backdrop.color);

    std::optional<Image> best;
    double bestError = 1e9;
    for (int attempt = 0; attempt < (edged ? kAttempts : 1); ++attempt) {
        const std::string suffix = attempt ? " (attempt " + std::to_string(attempt + 1) + ")" : "";
        const auto part = [&](double f) { return 0.03 + 0.94 * (attempt + f) / (attempt + 1.0); };
        job.step("Tilting the object" + suffix, part(0));
        EditRequest turn;
        turn.reference = reference;
        turn.instruction = std::string("<sks> ") +
                           (edged ? "front-right quarter view" : "front view") + kView + ending;
        turn.turnCamera = true;
        turn.seed = request.seed + attempt * 1000;
        Image turned = editImage(settings, turn, job);

        job.step("Finishing the shape" + suffix, part(0.5));
        double error = 0;
        if (edged) {
            turned = straightenObject(settings, turned, cut.height() / (baseWidth(cut) * kWallWidthRatio), error);
            if (right) turned = mirrored(turned);
        } else {
            turned = cutGenerated(settings, turned);
            turned = resizeArea(turned, turned.width(), static_cast<int>(std::lround(turned.height() / kTaller)));
        }
        if (turned.empty()) continue;
        if (error < bestError) {
            bestError = error;
            best = std::move(turned);
        }
        if (bestError < kMostAngleError) break;
    }
    if (!best) throw std::runtime_error("No usable object came out of this image. Try a clearer front view.");

    job.step("Drawing the pixel art", 0.6);
    EditRequest redraw;
    redraw.reference = framed(*best, 0.9, backdrop.color);
    redraw.instruction = kRedraw + ending;
    redraw.seed = request.seed;
    const Image art = withoutBackdrop(settings, editImage(settings, redraw, job));
    // The redraw shifts colours, so bring back those of the reference. The backdrop is
    // taken out first, or its colour would bleed into the object.
    Image colors = redraw.reference;
    clearGaps(colors, [&](Rgba p) { return colorDistance(p, backdrop.color) < 6; }, 1);
    Image sprite = restoreColors(art, colors, 48, 0);
    sprite = crop(sprite, contentBox(sprite));
    if (sprite.empty()) throw std::runtime_error("No usable object came out of this image. Try again.");

    job.step("Finishing the sprite", 0.98);
    ObjectResult result;
    double shrink = cut.width() * scale / sprite.width();
    double anchor = 0.5;
    if (edged) {
        if (right) sprite = mirrored(sprite);
        GroundFit fit = measureGround(sprite);
        if (std::max(std::abs(fit.left - 26.565), std::abs(fit.right - 26.565)) < 8) {
            sprite = levelGround(sprite, fit);
            sprite = crop(sprite, contentBox(sprite));
            fit = measureGround(sprite);
        }
        if (right) sprite = mirrored(sprite);
        if (fit.frontWidth > 10) shrink = baseWidth(cut) * scale * kWallWidthRatio / fit.frontWidth;
        anchor = static_cast<double>(right ? sprite.width() - 1 - fit.cornerX : fit.cornerX) / sprite.width();
    } else {
        const int from = sprite.height() - std::max(1, sprite.height() / 12);
        const Box base = contentBox(crop(sprite, {0, from, sprite.width(), sprite.height() - from}));
        anchor = (base.x + base.width / 2.0) / sprite.width();
    }
    const auto scaled = [shrink](int v) { return std::max(1, static_cast<int>(std::lround(v * shrink))); };
    const int width = scaled(sprite.width()), height = scaled(sprite.height());
    // Small sprites read better with fewer colours.
    const int paletteSize = std::min(request.colors, 16 + std::max(width, height) / 8);
    const bool crisp = std::max(width, height) < 160;
    result.sprite = pixelize(sprite, width, height, PixelizeOptions{paletteSize, 4, crisp});
    result.anchorX = std::clamp(static_cast<int>(anchor * result.sprite.width()), 0, result.sprite.width() - 1);
    result.anchorY = result.sprite.height() - 1;
    if (bestError >= kMostAngleError)
        result.warning = "The edges do not follow 2:1 exactly. Try again, or use the Round shape.";
    return result;
}

}  // namespace iso
