#pragma once
#include <string>

#include "core/cutout.hpp"
#include "core/projection.hpp"
#include "core/scaling.hpp"
#include "pipeline/progress.hpp"
#include "pipeline/settings.hpp"

namespace iso {

struct BuildingRequest {
    Image front;             // reference, with or without background
    Box door;                // in pixels of `front`
    int referenceSize = 64;
    double doorSize = 1.3;
    double depth = 0.7;      // side wall relative to the front
    Facing facing = Facing::Left;
    int tileWidth = 0;       // 0 when the project has no grid
    int seed = 42;
    int colors = 40;
};

struct BuildingResult {
    Image sprite;
    BuildingPlan plan;
    double groundCorner = 0;       // degrees, 126.9 is exact
    double depth = 0;              // what was reached
    int anchorX = 0, anchorY = 0;  // lowest ground corner, for placing the sprite
    std::string warning;           // empty when everything checks out
};

// Size the finished building will have, without generating it.
// `content` is the box around the building in the reference image.
BuildingPlan planFor(const BuildingRequest& request, Box content);

BuildingResult generateBuilding(const Settings& settings, const BuildingRequest& request, const Job& job);

}  // namespace iso
