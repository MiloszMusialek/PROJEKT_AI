#pragma once

namespace iso {

struct Size {
    int width = 0, height = 0;
    bool operator==(const Size&) const = default;
};

// Ground tiles are always twice as wide as high.
struct TileSize {
    int width = 32;
    int height() const { return width / 2; }
};

// Scale that makes the boxed door `doorSize` times as tall as the reference sprite.
double scaleFromDoor(double doorBoxHeight, int referenceSize, double doorSize);

struct BuildingPlan {
    double scale = 1;     // source pixels to sprite pixels
    double doorSize = 1;  // door size after any grid adjustment
    int frontWidth = 0;   // width of the front wall on screen
    int sideWidth = 0;    // width of the side wall on screen
    int frontTiles = 0;   // footprint in tiles, zero when the grid is off
    int sideTiles = 0;
    Size canvas;
};

// Free placement: the door alone decides the size. `depth` is relative to the front.
BuildingPlan planBuilding(Size source, double doorBoxHeight, int referenceSize, double doorSize,
                          double depth);

// Grid placement: the front is rounded to whole tiles, the scale follows, and the
// canvas is padded to whole tiles.
BuildingPlan planBuildingOnGrid(Size source, double doorBoxHeight, int referenceSize,
                                double doorSize, int sideTiles, TileSize tile);

}  // namespace iso
