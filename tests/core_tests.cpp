#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "core/character_sheet.hpp"
#include "core/cutout.hpp"
#include "core/pixelizer.hpp"
#include "core/projection.hpp"
#include "core/scaling.hpp"
#include "core/straighten.hpp"
#include "core/tiles.hpp"
#include "project/project.hpp"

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

TEST_CASE("projects reload unchanged and export") {
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "projekt_ai_test_\xc5\x82";
    fs::remove_all(root);
    const Image picture(12, 20, {10, 20, 30, 255});
    {
        Project project = Project::create(root / "p", "My project", 64, 32);
        Sprite sprite;
        sprite.name = "Dom: \xc5\x82";
        sprite.anchorX = 5;
        sprite.anchorY = 19;
        sprite.settings = "{\"depth\":0.7}";
        project.add(sprite, picture, picture);
        project.add(sprite, picture, picture);
        CHECK(project.sprites()[0].id != project.sprites()[1].id);
        CHECK_THROWS(Project::create(root / "p", "Other", 64, 0));
    }
    Project project = Project::open(root / "p");
    REQUIRE(project.sprites().size() == 2);
    const Sprite& first = project.sprites()[0];
    CHECK((project.referenceSize() == 64 && project.tileWidth() == 32));
    CHECK((first.width == 12 && first.height == 20 && first.anchorX == 5 && first.anchorY == 19));
    CHECK(first.settings == "{\"depth\":0.7}");
    CHECK(loadImage(project.spritePath(first).string()).pixels() == picture.pixels());
    project.exportAll(root / "out");
    CHECK(fs::exists(root / "out" / "sprites.json"));
    CHECK(fs::exists(root / "out" / "buildings" / (first.id + ".png")));
    const fs::path gone = project.spritePath(first);
    project.remove(first.id);
    CHECK((!fs::exists(gone) && Project::open(root / "p").sprites().size() == 1));
    Sprite hero;
    hero.name = "Hero";
    hero.type = SpriteType::Character;
    hero.frames = kDirections;
    CHECK_THROWS(project.add(hero, Image(33 * 8 + 1, 32), picture));
    project.add(hero, Image(32 * 8, 32, {1, 2, 3, 255}), picture);
    const Project again = Project::open(root / "p");
    CHECK((again.sprites().back().frames == 8 && again.sprites().back().width == 32));
    again.exportAll(root / "out2");
    CHECK(loadImage((root / "out2" / "characters" / "Hero.png").string()).width() == 32 * 8);
    std::ifstream list(root / "out2" / "sprites.json");
    const std::string text{std::istreambuf_iterator<char>(list), {}};
    list.close();
    CHECK(text.find("\"southwest\"") != std::string::npos);
    fs::remove_all(root);
}

TEST_CASE("enclosed holes are filled, open ones are kept") {
    const Image original(30, 30, {40, 50, 60, 255});
    Image cut = original;
    cut.at(10, 10) = {};
    for (int y = 20; y < 30; ++y) cut.at(15, y) = {};
    fillHoles(cut, original);
    CHECK(cut.at(10, 10).a == 255);
    CHECK(cut.at(15, 25).a == 0);
}

TEST_CASE("levelling makes the ground lines exact") {
    const Image cut = removePlainBackground(drawBox(0.46, 0.46));
    const GroundFit fit = measureGround(levelGround(cut, measureGround(cut)));
    CHECK(fit.left == Catch::Approx(26.565).margin(0.3));
    CHECK(fit.right == Catch::Approx(26.565).margin(0.3));
}

TEST_CASE("gaps inside an object are cleared, similar small spots are kept") {
    const Rgba background{200, 200, 200, 255};
    Image image(60, 60, {90, 60, 30, 255});
    for (int y = 20; y < 40; ++y)
        for (int x = 20; x < 40; ++x) image.at(x, y) = background;
    image.at(5, 5) = background;
    clearGaps(image, [&](Rgba p) { return colorDistance(p, background) < 24; }, 60);
    CHECK(image.at(30, 30).a == 0);
    CHECK(image.at(5, 5).a == 255);
    CHECK(image.at(10, 10).a == 255);
}

TEST_CASE("matching colours does not tint white next to red") {
    Image art(40, 40, {255, 255, 255, 255}), original = art;
    for (int y = 0; y < 40; ++y)
        for (int x = 0; x < 20; ++x) {
            art.at(x, y) = {220, 40, 40, 255};
            original.at(x, y) = {180, 90, 80, 255};
        }
    const Rgba white = restoreColors(art, original, 12, 0).at(24, 20);
    CHECK(std::max({white.r, white.g, white.b}) - std::min({white.r, white.g, white.b}) < 6);
}

TEST_CASE("small sprites get a dark outline and keep their shape") {
    Image source(200, 200);
    for (int y = 20; y < 180; ++y)
        for (int x = 20; x < 180; ++x) source.at(x, y) = {170, 120, 80, 255};
    const Image plain = pixelize(source, 20, 20, PixelizeOptions{8, 0});
    const Image crisp = pixelize(source, 20, 20, PixelizeOptions{8, 0, true});
    for (std::size_t i = 0; i < plain.pixels().size(); ++i) CHECK(plain.pixels()[i].a == crisp.pixels()[i].a);
    CHECK(crisp.at(2, 10).r < 110);
    CHECK(crisp.at(10, 10).r > 150);
}

TEST_CASE("wall light is measured on both sides of the corner") {
    const Image cut = removePlainBackground(drawBox(0.5, 0.5));
    const WallLight light = measureWallLight(cut, measureGround(cut));
    CHECK(light.left > light.right + 0.1);
    const Image other = mirrored(cut);
    const WallLight flipped = measureWallLight(other, measureGround(other));
    CHECK(flipped.right == Catch::Approx(light.left).margin(0.03));
}

TEST_CASE("character directions share their size, foot line and palette") {
    DirectionViews views;
    for (std::size_t i = 0; i < views.size(); ++i) {
        // The same figure, drawn larger or smaller and with one arm stretched out.
        const int size = 200 + 20 * static_cast<int>(i);
        Image view(size, size * 2);
        for (int y = 0; y < view.height(); ++y)
            for (int x = size / 4; x < size * 3 / 4; ++x)
                view.at(x, y) = {static_cast<std::uint8_t>(y * 255 / view.height()), 90, 60, 255};
        for (int y = size / 2; y < size * 3 / 5; ++y)
            for (int x = 0; x < size / 2; ++x) view.at(x, y) = {200, 160, 130, 255};
        // One direction has a thin blade below the feet, which must not make the body smaller.
        if (i == 7) {
            Image blade(size, view.height() + size / 5);
            for (int y = 0; y < view.height(); ++y)
                for (int x = 0; x < size; ++x) blade.at(x, y) = view.at(x, y);
            for (int y = view.height(); y < blade.height(); ++y)
                for (int x = size / 2; x < size / 2 + 6; ++x) blade.at(x, y) = {200, 200, 200, 255};
            view = blade;
        }
        views[i] = view;
    }
    for (int canvas : {32, 64}) {
        const CharacterSheet sheet = makeCharacterSheet(views, canvas, 16);
        REQUIRE((sheet.image.width() == canvas * 8 && sheet.image.height() == canvas));
        std::set<std::tuple<int, int, int>> colors;
        for (int i = 0; i < 8; ++i) {
            const Image frame = crop(sheet.image, {i * canvas, 0, canvas, canvas});
            const Box box = contentBox(frame);
            CHECK(std::abs(box.y - 1) <= 1);
            if (i < 7) CHECK(box.y + box.height == sheet.anchorY + 1);
            CHECK(box.y + box.height < canvas);
            CHECK((box.x >= 1 && box.x + box.width < canvas));
            CHECK(frame.at(sheet.anchorX, sheet.anchorY).a == 255);
            for (Rgba p : frame.pixels()) {
                CHECK((p.a == 0 || p.a == 255));
                if (p.a) colors.insert({p.r, p.g, p.b});
            }
        }
        CHECK(colors.size() <= 16);
    }
    views[3] = Image(10, 10);
    CHECK_THROWS(makeCharacterSheet(views, 64, 16));
}

TEST_CASE("building height is read at a tower, not at the low part beside it") {
    // A front view with a low buttress at the edge, then a tower with a pinnacle.
    Image front(400, 600);
    const auto fill = [&](int x0, int x1, int top) {
        for (int y = top; y < 600; ++y)
            for (int x = x0; x < x1; ++x) front.at(x, y) = {150, 120, 90, 255};
    };
    fill(0, 20, 400);
    fill(20, 400, 100);
    fill(40, 50, 20);
    CHECK(frontViewHeight(front) == Catch::Approx(500).margin(1));
}
