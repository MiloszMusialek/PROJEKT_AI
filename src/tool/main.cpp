#include <algorithm>
#include <exception>
#include <iostream>
#include <string>

#include "core/pixelizer.hpp"
#include "core/projection.hpp"
#include "core/scaling.hpp"
#include "core/straighten.hpp"
#include "core/tiles.hpp"
#include "pipeline/building.hpp"
#include "pipeline/character.hpp"
#include "pipeline/object.hpp"

namespace {

int usage() {
    std::cerr << "isotool tile <texture> <out.png> <32|64>\n"
                 "isotool facade <front view> <out.png> <left|right> <door height px> "
                 "<reference size> <door size>\n"
                 "isotool sprite <transparent image> <out.png> <height px> <colours> [crisp]\n"
                 "isotool building <front view> <out.png> <door x> <door y> <door width> <door height> "
                 "<reference size> <door size> <depth> <left|right> [tile width]\n"
                 "isotool object <front view> <out.png> <reference size> <height> <round|left|right>\n"
                 "isotool character <front view> <out.png> <32|64> [folder for the large views]\n"
                 "isotool sheet <folder with the large views> <out.png> <32|64>\n"
                 "isotool level <cutout> <out.png>\n"
                 "isotool straighten <image> <out.png> [side] [vertical]\n"
                 "isotool ground <transparent image>\n"
                 "isotool restore <art> <original> <out.png> <radius px> <texture 0-1>\n";
    return 2;
}

}  // namespace

int main(int argc, char** argv) {
    const std::string command = argc > 1 ? argv[1] : "";
    try {
        if (command == "tile" && argc == 5) {
            const int width = std::stoi(argv[4]);
            if (width != 32 && width != 64) return usage();
            iso::savePng(iso::makeGroundTile(iso::loadImage(argv[2]), width), argv[3]);
            return 0;
        }
        if (command == "facade" && argc == 8) {
            const std::string side = argv[4];
            if (side != "left" && side != "right") return usage();
            const iso::Image front = iso::loadImage(argv[2]);
            const double scale =
                iso::scaleFromDoor(std::stod(argv[5]), std::stoi(argv[6]), std::stod(argv[7]));
            iso::Image out = iso::projectFacade(
                front, scale, side == "left" ? iso::Facing::Left : iso::Facing::Right);
            iso::applyPalette(out, iso::buildPalette(out, 32));
            iso::savePng(out, argv[3]);
            std::cout << out.width() << "x" << out.height() << "\n";
            return 0;
        }
        if (command == "sprite" && (argc == 6 || argc == 7)) {
            const iso::Image source = iso::loadImage(argv[2]);
            const int height = std::stoi(argv[4]);
            const int width = std::max(1, source.width() * height / source.height());
            iso::savePng(iso::pixelize(source, width, height, {std::stoi(argv[5]), 3, argc == 7}), argv[3]);
            std::cout << width << "x" << height << "\n";
            return 0;
        }
        if (command == "building" && (argc == 12 || argc == 13)) {
            iso::BuildingRequest request;
            request.front = iso::loadImage(argv[2]);
            request.door = {std::stoi(argv[4]), std::stoi(argv[5]), std::stoi(argv[6]), std::stoi(argv[7])};
            request.referenceSize = std::stoi(argv[8]);
            request.doorSize = std::stod(argv[9]);
            request.depth = std::stod(argv[10]);
            request.facing = std::string(argv[11]) == "right" ? iso::Facing::Right : iso::Facing::Left;
            if (argc == 13) request.tileWidth = std::stoi(argv[12]);
            iso::Job job;
            job.report = [](const std::string& step, double f) {
                std::cout << static_cast<int>(f * 100) << "% " << step << std::endl;
            };
            const iso::BuildingResult result = iso::generateBuilding(iso::loadSettings(), request, job);
            iso::savePng(result.sprite, argv[3]);
            std::cout << result.sprite.width() << "x" << result.sprite.height() << ", ground corner "
                      << result.groundCorner << ", depth " << result.depth << " of "
                      << static_cast<double>(result.plan.sideWidth) / result.plan.frontWidth << ", front "
                      << result.plan.frontWidth << " px, anchor " << result.anchorX << "," << result.anchorY
                      << (result.warning.empty() ? "" : "\nWarning: " + result.warning) << "\n";
            return 0;
        }
        if (command == "object" && argc == 7) {
            iso::ObjectRequest request;
            request.front = iso::loadImage(argv[2]);
            request.referenceSize = std::stoi(argv[4]);
            request.height = std::stod(argv[5]);
            const std::string shape = argv[6];
            if (shape != "round") request.shape = iso::ObjectShape::Edged;
            if (shape == "right") request.facing = iso::Facing::Right;
            iso::Job job;
            job.report = [](const std::string& step, double f) {
                std::cout << static_cast<int>(f * 100) << "% " << step << std::endl;
            };
            const iso::ObjectResult result = iso::generateObject(iso::loadSettings(), request, job);
            iso::savePng(result.sprite, argv[3]);
            std::cout << result.sprite.width() << "x" << result.sprite.height() << ", anchor " << result.anchorX
                      << "," << result.anchorY << " " << result.warning << "\n";
            return 0;
        }
        if (command == "character" && (argc == 5 || argc == 6)) {
            iso::CharacterRequest request;
            request.front = iso::loadImage(argv[2]);
            request.canvas = std::stoi(argv[4]);
            if (request.canvas != 32 && request.canvas != 64) return usage();
            iso::Job job;
            job.report = [](const std::string& step, double f) {
                std::cout << static_cast<int>(f * 100) << "% " << step << std::endl;
            };
            const iso::CharacterResult result = iso::generateCharacter(iso::loadSettings(), request, job);
            iso::savePng(result.sheet.image, argv[3]);
            std::cout << "anchor " << result.sheet.anchorX << "," << result.sheet.anchorY << "\n";
            if (argc == 6)
                for (std::size_t i = 0; i < result.views.size(); ++i)
                    iso::savePng(result.views[i], std::string(argv[5]) + "/" + iso::kDirectionNames[i] + ".png");
            return 0;
        }
        if (command == "sheet" && argc == 5) {
            iso::DirectionViews views;
            for (std::size_t i = 0; i < views.size(); ++i)
                views[i] = iso::loadImage(std::string(argv[2]) + "/" + iso::kDirectionNames[i] + ".png");
            const int canvas = std::stoi(argv[4]);
            iso::savePng(iso::makeCharacterSheet(views, canvas, canvas >= 64 ? 32 : 20).image, argv[3]);
            return 0;
        }
        if (command == "level" && argc == 4) {
            const iso::Image image = iso::loadImage(argv[2]);
            iso::savePng(iso::levelGround(image, iso::measureGround(image)), argv[3]);
            return 0;
        }
        if (command == "straighten" && argc >= 4 && argc <= 6) {
            iso::EdgeStretch stretch;
            if (argc > 4) stretch.side = std::stod(argv[4]);
            if (argc > 5) stretch.vertical = std::stod(argv[5]);
            iso::savePng(iso::straighten(iso::loadImage(argv[2]), stretch), argv[3]);
            return 0;
        }
        if (command == "ground" && argc == 3) {
            const iso::Image cutout = iso::loadImage(argv[2]);
            const iso::GroundFit fit = iso::measureGround(cutout);
            std::cout << "left " << fit.left << " right " << fit.right << " corner " << fit.corner()
                      << " front " << fit.frontWidth << " side " << fit.sideWidth << " wall "
                      << iso::measureWallHeight(cutout, fit);
            const iso::WallLight light = iso::measureWallLight(cutout, fit);
            std::cout << ", light left " << light.left << " right " << light.right << "\n";
            return 0;
        }
        if (command == "restore" && argc == 7) {
            const iso::Image art = iso::loadImage(argv[2]);
            const iso::Image original =
                iso::resizeArea(iso::loadImage(argv[3]), art.width(), art.height());
            iso::savePng(
                iso::restoreColors(art, original, std::stoi(argv[5]), std::stod(argv[6])),
                argv[4]);
            return 0;
        }
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << "\n";
        return 1;
    }
    return usage();
}
