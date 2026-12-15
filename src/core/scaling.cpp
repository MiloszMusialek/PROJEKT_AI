#include "core/scaling.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "core/projection.hpp"

namespace iso {
namespace {

int roundUp(int value, int step) { return (value + step - 1) / step * step; }

Size canvasFor(int sourceHeight, double scale, int frontWidth, int sideWidth) {
    const int total = frontWidth + sideWidth;
    return {total, static_cast<int>(std::ceil(sourceHeight * scale)) + (total + 1) / 2};
}

}  // namespace

double scaleFromDoor(double doorBoxHeight, int referenceSize, double doorSize) {
    if (!(doorBoxHeight > 0) || referenceSize <= 0 || !(doorSize > 0))
        throw std::invalid_argument("door box, reference size and door size must be positive");
    return doorSize * referenceSize / doorBoxHeight;
}

BuildingPlan planBuilding(Size source, double doorBoxHeight, int referenceSize, double doorSize,
                          double depth) {
    if (!(depth > 0)) throw std::invalid_argument("depth must be positive");
    BuildingPlan plan;
    plan.scale = scaleFromDoor(doorBoxHeight, referenceSize, doorSize);
    plan.doorSize = doorSize;
    plan.frontWidth = projectedWallWidth(source.width, plan.scale);
    plan.sideWidth = std::max(1, static_cast<int>(std::lround(plan.frontWidth * depth)));
    plan.canvas = canvasFor(source.height, plan.scale, plan.frontWidth, plan.sideWidth);
    return plan;
}

BuildingPlan planBuildingOnGrid(Size source, double doorBoxHeight, int referenceSize,
                                double doorSize, int sideTiles, TileSize tile) {
    if (sideTiles < 1) throw std::invalid_argument("depth must be at least one tile");
    const double wanted = scaleFromDoor(doorBoxHeight, referenceSize, doorSize);
    const double edge = tile.width / 2.0;  // one tile along a wall covers half its width

    BuildingPlan plan;
    plan.frontTiles = std::max(
        1, static_cast<int>(std::lround(source.width * wanted * kWallWidthRatio / edge)));
    plan.sideTiles = sideTiles;
    plan.frontWidth = plan.frontTiles * tile.width / 2;
    plan.sideWidth = plan.sideTiles * tile.width / 2;
    plan.scale = plan.frontWidth / (source.width * kWallWidthRatio);
    plan.doorSize = plan.scale * doorBoxHeight / referenceSize;

    const Size tight = canvasFor(source.height, plan.scale, plan.frontWidth, plan.sideWidth);
    plan.canvas = {roundUp(tight.width, tile.width), roundUp(tight.height, tile.height())};
    return plan;
}

}  // namespace iso
