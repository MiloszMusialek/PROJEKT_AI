#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <filesystem>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "core/cutout.hpp"
#include "core/pixelizer.hpp"
#include "core/projection.hpp"
#include "core/scaling.hpp"
#include "core/straighten.hpp"
#include "core/tiles.hpp"

using namespace iso;

namespace {

Image gradient(int w, int h) {
    Image image(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            image.at(x, y) = {static_cast<std::uint8_t>(x * 255 / w),
                              static_cast<std::uint8_t>(y * 255 / h), 90, 255};
    return image;
}

int topSolid(const Image& image, int x) {
    for (int y = 0; y < image.height(); ++y)
        if (image.at(x, y).a) return y;
    return -1;
}

}  // namespace

TEST_CASE("tiles cover the ground with no gaps or overlaps") {
    for (int width : {32, 64}) {
        const int height = width / 2, area = width * 4;
        std::vector<int> hits(static_cast<std::size_t>(area * area), 0);
        for (int row = -20; row < 40; ++row)
            for (int col = -20; col < 40; ++col) {
                const int ox = (col - row) * width / 2, oy = (col + row) * height / 2;
                for (int y = 0; y < height; ++y)
                    for (int x = 0; x < width; ++x) {
                        const int px = ox + x, py = oy + y;
                        if (insideTile(x, y, width) && px >= 0 && py >= 0 && px < area && py < area)
                            ++hits[static_cast<std::size_t>(py * area + px)];
                    }
            }
        CHECK(std::set<int>(hits.begin(), hits.end()) == std::set<int>{1});
    }
}

TEST_CASE("ground tile has the right size and no half-transparent pixels") {
    for (int width : {32, 64}) {
        const Image tile = makeGroundTile(gradient(100, 80), width);
        REQUIRE(tile.width() == width);
        REQUIRE(tile.height() == width / 2);
        for (int y = 0; y < tile.height(); ++y)
            for (int x = 0; x < tile.width(); ++x)
                REQUIRE(tile.at(x, y).a == (insideTile(x, y, width) ? 255 : 0));
    }
}

TEST_CASE("seamless texture matches across opposite edges") {
    const Image out = makeSeamless(gradient(128, 128));
    for (int i = 0; i < 128; ++i) {
        CHECK(std::abs(out.at(0, i).r - out.at(127, i).r) <= 6);
        CHECK(std::abs(out.at(i, 0).g - out.at(i, 127).g) <= 6);
    }
}

TEST_CASE("slanted walls step exactly 2:1 in both directions") {
    const Image wall(200, 100, {200, 100, 50, 255});
    const Image left = projectFacade(wall, 1.0, Facing::Left);
    const Image right = projectFacade(wall, 1.0, Facing::Right);
    REQUIRE(left.width() == 163);
    for (int x = 0; x < left.width(); ++x) {
        CHECK(topSolid(left, x) == x / 2);
        CHECK(topSolid(right, x) == (right.width() - 1 - x) / 2);
    }
}

TEST_CASE("a boxed door comes out at the requested height") {
    for (int reference : {32, 64})
        for (double doorSize : {1.3, 1.8, 2.5, 3.5})
            for (int doorHeight : {57, 100, 240}) {
                // A transparent image with only the door visible.
                Image front(400, 600);
                for (int y = 600 - doorHeight; y < 600; ++y)
                    for (int x = 180; x < 220; ++x) front.at(x, y) = {90, 50, 20, 255};
                const Image out = projectFacade(
                    front, scaleFromDoor(doorHeight, reference, doorSize), Facing::Left);
                int solid = 0;
                for (int y = 0; y < out.height(); ++y) solid += out.at(out.width() / 2, y).a >= 128;
                CHECK(std::abs(solid - doorSize * reference) <= 1.0);
            }
}

TEST_CASE("grid buildings use whole tiles") {
    for (int tileWidth : {32, 64}) {
        const TileSize tile{tileWidth};
        const BuildingPlan plan = planBuildingOnGrid({500, 700}, 120, 64, 1.3, 3, tile);
        CHECK(plan.frontTiles >= 1);
        CHECK(plan.sideTiles == 3);
        CHECK(plan.frontWidth == plan.frontTiles * tileWidth / 2);
        CHECK(projectedWallWidth(500, plan.scale) == plan.frontWidth);
        CHECK(plan.canvas.width % tile.width == 0);
        CHECK(plan.canvas.height % tile.height() == 0);
        CHECK(plan.scale == Catch::Approx(scaleFromDoor(120, 64, plan.doorSize)));
    }
}

TEST_CASE("free buildings keep the exact door size") {
    const BuildingPlan plan = planBuilding({500, 700}, 120, 64, 1.3, 0.5);
    CHECK(plan.doorSize == 1.3);
    CHECK(plan.scale * 120 == Catch::Approx(83.2));
    CHECK(plan.sideWidth == Catch::Approx(plan.frontWidth * 0.5).margin(1));
}

TEST_CASE("pixelized sprites are crisp, limited in colour and repeatable") {
    Image source = gradient(300, 300);
    for (int i = 0; i < 300; ++i) source.at(i, 0).a = static_cast<std::uint8_t>(i % 256);
    const Image sprite = pixelize(source, 64, 64, PixelizeOptions{16, 3});
    std::set<std::tuple<int, int, int>> colors;
    for (Rgba p : sprite.pixels()) {
        REQUIRE((p.a == 0 || p.a == 255));
        if (p.a) colors.insert({p.r, p.g, p.b});
    }
    CHECK(colors.size() <= 16);
    CHECK(colors.size() > 8);
    CHECK(sprite.pixels() == pixelize(source, 64, 64, PixelizeOptions{16, 3}).pixels());
}

TEST_CASE("restored art takes the original colours and keeps its outlines") {
    const Rgba cream{235, 220, 190, 255}, brick{150, 60, 40, 255}, black{0, 0, 0, 255};
    Image original(60, 60, cream), art(60, 60, brick);
    for (int y = 0; y < 60; ++y) art.at(30, y) = black;
    original.at(0, 0) = art.at(0, 0) = {};
    const Image out = restoreColors(art, original, 8, 0.0);
    CHECK(std::abs(out.at(5, 30).r - cream.r) <= 2);
    CHECK(std::abs(out.at(5, 30).b - cream.b) <= 2);
    CHECK(out.at(30, 30).r + 60 < out.at(5, 30).r);
    CHECK(out.at(0, 0).a == 0);
    CHECK_THROWS(restoreColors(art, Image(10, 10), 8, 0.0));
}

TEST_CASE("loose specks go, the sprite stays") {
    Image image(20, 20);
    image.at(1, 1) = {255, 0, 0, 255};
    for (int y = 8; y < 14; ++y)
        for (int x = 8; x < 14; ++x) image.at(x, y) = {0, 0, 255, 255};
    removeSpecks(image, 3);
    CHECK(image.at(1, 1).a == 0);
    CHECK(image.at(10, 10).a == 255);
}

TEST_CASE("images load and save under non-English folder names") {
    const auto folder = std::filesystem::temp_directory_path() / u8"projekt_ai_Miłosz_test";
    std::filesystem::create_directories(folder);
    const std::u8string utf8 = (folder / u8"wieża.png").u8string();
    const std::string path(utf8.begin(), utf8.end());
    const Image image = gradient(9, 7);
    savePng(image, path);
    CHECK(loadImage(path).pixels() == image.pixels());
    std::filesystem::remove_all(folder);
}

namespace {

// A box with striped walls. The slopes are those of its ground and roof lines.
Image drawBox(double groundSlope, double roofSlope) {
    Image image(700, 800, {200, 200, 200, 255});
    const int corner = 400, front = 250, side = 170, ground = 720, height = 380;
    for (int x = corner - front; x < corner + side; ++x) {
        const double away = std::abs(x - corner);
        const bool left = x < corner;
        const double low = ground - groundSlope * away, high = ground - height - roofSlope * away;
        for (int y = 0; y < image.height(); ++y) {
            if (y > low || y < high) continue;
            const int band = static_cast<int>((low - y) / (low - high) * 12);
            const int column = static_cast<int>(away) / 30;
            const int shade = (band % 2 ? 30 : 0) + (column % 2 ? 25 : 0);
            image.at(x, y) = left ? Rgba{static_cast<std::uint8_t>(200 - shade), 90, 60, 255}
                                  : Rgba{static_cast<std::uint8_t>(110 - shade), 50, 40, 255};
        }
    }
    return image;
}

}  // namespace

TEST_CASE("ground angles are measured from the sprite") {
    const GroundFit fit = measureGround(removePlainBackground(drawBox(0.5, 0.5)));
    CHECK(fit.corner() == Catch::Approx(kGroundCorner).margin(0.6));
    CHECK(fit.frontWidth == Catch::Approx(250).margin(3));
    CHECK(fit.sideWidth == Catch::Approx(170).margin(3));
}

TEST_CASE("straightening removes perspective at the ground") {
    const Image image = drawBox(0.64, 0.42);
    CHECK(measureGround(removePlainBackground(image)).corner() < 116);
    const GroundFit fit = measureGround(removePlainBackground(straighten(image)));
    CHECK(fit.corner() == Catch::Approx(kGroundCorner).margin(2.5));
}

TEST_CASE("cut-outs keep the subject and drop loose parts") {
    Image image(60, 60, {200, 200, 200, 255});
    for (int y = 20; y < 40; ++y)
        for (int x = 20; x < 45; ++x) image.at(x, y) = {20, 30, 40, 255};
    image.at(5, 5) = {0, 0, 0, 255};
    Image cut = removePlainBackground(image);
    keepLargestPart(cut);
    const Box box = contentBox(cut);
    CHECK((box.x == 20 && box.y == 20 && box.width == 25 && box.height == 20));
    CHECK(mirrored(mirrored(cut)).pixels() == cut.pixels());
}
