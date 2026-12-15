#include "pipeline/building.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <stdexcept>

#include "core/pixelizer.hpp"
#include "core/straighten.hpp"
#include "pipeline/background.hpp"
#include "pipeline/image_model.hpp"

namespace iso {
namespace {

constexpr Rgba kBackground{200, 200, 200, 255};
// Qwen looks down more steeply than 30 degrees; without this, buildings come out squat.
constexpr double kTaller = 1.3;
constexpr double kMostAngleError = 2.5;
constexpr int kAttempts = 3;

const char* const kTurn =
    "<sks> front-right quarter view elevated shot wide shot. Solid building closed on top by flat dark grey "
    "roofs. Isometric orthographic projection seen from above at 30 degrees, all parallel edges stay parallel, "
    "vertical lines stay vertical. Plain light grey background, no ground, no street, no trees, no shadow.";

const char* const kRedraw =
    "Convert this picture to clean 16-bit pixel art. Show only the building: remove pavement, street, soil, "
    "poles, people and trees. Keep the exact same shape, position, angle, materials and colours. Keep every "
    "window, balcony, railing, column, ledge, arch and window frame, clearly three-dimensional, each with a lit "
    "top, a shaded side and a dark shadow underneath. Small square pixels, fine detail, flat clusters of colour, "
    "thin dark outlines. Roofs are plain and even, flat dark grey. Plain light grey background.";

Image cutGenerated(const Image& image) {
    Image out = removePlainBackground(image);
    keepLargestPart(out);
    trimEdge(out, 2);
    keepLargestPart(out);
    return out;
}

// Share of the building that still looks like background: an open roof shows up here.
double holes(const Image& cutout) {
    std::size_t solid = 0, open = 0;
    for (Rgba p : cutout.pixels()) {
        if (p.a < 128) continue;
        ++solid;
        if (std::abs(p.r - kBackground.r) + std::abs(p.g - kBackground.g) + std::abs(p.b - kBackground.b) < 24)
            ++open;
    }
    return solid ? static_cast<double>(open) / static_cast<double>(solid) : 1.0;
}

Image resizeToArea(const Image& image, double area) {
    const double s = std::sqrt(area / (static_cast<double>(image.width()) * image.height()));
    const auto side = [s](int v) { return std::max(256, static_cast<int>(std::lround(v * s / 16)) * 16); };
    return resizeArea(image, side(image.width()), side(image.height()));
}

struct Straightened {
    Image cutout;
    bool usable = false;
};

// The mesh only goes part of the way to a requested length, so measure and correct.
Straightened fitProportions(const Image& turned, double wantedDepth, double wantedWall, const Job& job) {
    Straightened best;
    EdgeStretch stretch;
    double closest = 1e9;
    for (int round = 0; round < 4; ++round) {
        job.check();
        Image cutout = cutGenerated(straightenMesh(turned, stretch));
        const GroundFit fit = measureGround(cutout);
        if (fit.frontWidth < 20 || fit.sideWidth < 20) break;
        const double depth = wantedDepth * fit.frontWidth / fit.sideWidth;
        const double wall = measureWallHeight(cutout, fit);
        // A tower or gable at the end of the front makes the wall reading unreliable.
        const double height = wall > 0 ? wantedWall * fit.frontWidth / wall : 0;
        const bool useHeight = height > 0.7 && height < 1.45;
        const double miss = std::abs(std::log(depth)) + (useHeight ? std::abs(std::log(height)) : 0) +
                            std::abs(fit.corner() - kGroundCorner) / 10;
        if (miss < closest) {
            closest = miss;
            best = {std::move(cutout), true};
        }
        if (miss < 0.06) break;
        stretch.side = std::clamp(stretch.side * std::pow(depth, 1.3), 0.45, 2.0);
        if (useHeight) stretch.vertical = std::clamp(stretch.vertical * std::pow(height, 1.2), 0.75, 1.4);
    }
    return best;
}

}  // namespace

BuildingPlan planFor(const BuildingRequest& request, Box content) {
    const Size size{content.width, content.height};
    if (request.tileWidth > 0) {
        const TileSize tile{request.tileWidth};
        const auto plan = [&](int side) {
            return planBuildingOnGrid(size, request.door.height, request.referenceSize, request.doorSize, side, tile);
        };
        return plan(std::max(1, static_cast<int>(std::lround(plan(1).frontTiles * request.depth))));
    }
    return planBuilding(size, request.door.height, request.referenceSize, request.doorSize, request.depth);
}

BuildingResult generateBuilding(const Settings& settings, const BuildingRequest& request, const Job& job) {
    if (request.door.height < 4) throw std::runtime_error("Select the door on the image first.");
    job.step("Removing the background", 0.01);
    Image cut = cutOutSubject(settings, request.front, true);
    cut = crop(cut, contentBox(cut));
    const BuildingPlan plan = planFor(request, {0, 0, cut.width(), cut.height()});
    // Everything below has the front on the left. For the other side, mirror before and after.
    if (request.facing == Facing::Right) cut = mirrored(cut);

    const double wantedDepth = static_cast<double>(plan.sideWidth) / plan.frontWidth;
    // Wall height relative to the width of the front, once projected.
    const double wantedWall = frontViewHeight(cut) / (cut.width() * kWallWidthRatio);
    Image tall = resizeArea(cut, cut.width(), static_cast<int>(std::lround(cut.height() * kTaller)));
    tall = onBackground(tall, kBackground, 30);

    struct Attempt {
        Image art;
        GroundFit ground;
        double error = 0;
        bool open = false;
    };
    std::optional<Attempt> best;
    for (int attempt = 0; attempt < kAttempts; ++attempt) {
        const std::string suffix = attempt ? " (attempt " + std::to_string(attempt + 1) + ")" : "";
        const auto part = [&](double f) { return 0.03 + 0.94 * (attempt + f) / (attempt + 1.0); };
        const int seed = request.seed + attempt * 1000;

        job.step("Turning the building" + suffix, part(0));
        EditRequest turn;
        // Leave room for the side wall, the roof and the slant.
        const double ratio =
            std::clamp((tall.height() + 0.6 * tall.width()) / (1.25 * tall.width()), 0.7, 1.6);
        turn.width = static_cast<int>(std::sqrt(1.04e6 / ratio));
        turn.height = static_cast<int>(turn.width * ratio);
        turn.reference = tall;
        turn.instruction = kTurn;
        turn.turnCamera = true;
        turn.seed = seed;
        const Image turned = straightenGlobal(editImage(settings, turn, job));

        job.step("Straightening to 2:1" + suffix, part(0.5));
        const Straightened straight = fitProportions(turned, wantedDepth, wantedWall, job);
        if (!straight.usable) continue;

        job.step("Drawing the pixel art" + suffix, part(0.55));
        EditRequest redraw;
        redraw.reference = resizeToArea(
            onBackground(crop(straight.cutout, contentBox(straight.cutout)), kBackground, 30), 1.21e6);
        redraw.instruction = kRedraw;
        redraw.width = redraw.reference.width();
        redraw.height = redraw.reference.height();
        redraw.seed = seed;
        Attempt now;
        now.art = cutGenerated(editImage(settings, redraw, job));
        if (contentBox(now.art).empty()) continue;
        now.art = crop(now.art, contentBox(now.art));
        now.ground = measureGround(now.art);
        if (now.ground.frontWidth < 20 || now.ground.sideWidth < 20) continue;
        now.open = holes(straight.cutout) > 0.04;
        now.error = std::max(std::abs(now.ground.left - 26.565), std::abs(now.ground.right - 26.565)) +
                    (now.open ? 20 : 0);
        if (!best || now.error < best->error) best = std::move(now);
        if (best->error < kMostAngleError) break;
    }
    if (!best) throw std::runtime_error("No usable building came out of this image. Try a straighter front view.");

    job.step("Finishing the sprite", 0.98);
    // Twice, because the line fit gets better once the lines are nearly right.
    for (int round = 0; round < 2 && best->error < 6; ++round) {
        Image level = levelGround(best->art, best->ground);
        level = crop(level, contentBox(level));
        const GroundFit ground = measureGround(level);
        if (std::abs(ground.corner() - kGroundCorner) >= std::abs(best->ground.corner() - kGroundCorner)) break;
        best->art = std::move(level);
        best->ground = ground;
    }
    const double scale = static_cast<double>(plan.frontWidth) / best->ground.frontWidth;
    const auto scaled = [scale](int v) { return std::max(1, static_cast<int>(std::lround(v * scale))); };
    Image sprite = pixelize(best->art, scaled(best->art.width()), scaled(best->art.height()),
                            PixelizeOptions{request.colors, 8});
    BuildingResult result;
    result.plan = plan;
    result.groundCorner = best->ground.corner();
    result.depth = static_cast<double>(best->ground.sideWidth) / best->ground.frontWidth;
    result.anchorX = scaled(best->ground.cornerX);
    if (request.tileWidth > 0) {
        // Whole tiles, with the ground corner on a tile corner.
        const int half = request.tileWidth / 2;
        const auto up = [](int v, int step) { return (v + step - 1) / step * step; };
        const int left = up(result.anchorX, half), right = up(sprite.width() - result.anchorX, half);
        Image canvas(up(left + right, request.tileWidth), up(sprite.height(), half));
        const int ox = left - result.anchorX, oy = canvas.height() - sprite.height();
        for (int y = 0; y < sprite.height(); ++y)
            for (int x = 0; x < sprite.width(); ++x) canvas.at(x + ox, y + oy) = sprite.at(x, y);
        sprite = std::move(canvas);
        result.anchorX = left;
    }
    result.anchorY = sprite.height() - 1;
    if (request.facing == Facing::Right) {
        sprite = mirrored(sprite);
        result.anchorX = sprite.width() - 1 - result.anchorX;
    }
    result.sprite = std::move(sprite);
    if (best->open)
        result.warning = "The roof may be open. Try again for another version.";
    else if (best->error >= kMostAngleError)
        result.warning = "The angles are slightly off 2:1. Try again for another version.";
    return result;
}

}  // namespace iso
