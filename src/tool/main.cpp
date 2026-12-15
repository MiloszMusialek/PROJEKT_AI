#include <algorithm>
#include <exception>
#include <iostream>
#include <string>

#include "core/pixelizer.hpp"
#include "core/projection.hpp"
#include "core/scaling.hpp"
#include "core/tiles.hpp"

namespace {

int usage() {
    std::cerr << "isotool tile <texture> <out.png> <32|64>\n"
                 "isotool facade <front view> <out.png> <left|right> <door height px> "
                 "<reference size> <door size>\n"
                 "isotool sprite <transparent image> <out.png> <height px> <colours>\n"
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
        if (command == "sprite" && argc == 6) {
            const iso::Image source = iso::loadImage(argv[2]);
            const int height = std::stoi(argv[4]);
            const int width = std::max(1, source.width() * height / source.height());
            iso::savePng(iso::pixelize(source, width, height, {std::stoi(argv[5]), 3}), argv[3]);
            std::cout << width << "x" << height << "\n";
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
