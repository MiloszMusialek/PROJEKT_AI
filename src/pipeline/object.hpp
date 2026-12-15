#pragma once
#include <string>

#include "core/cutout.hpp"
#include "core/projection.hpp"
#include "core/scaling.hpp"
#include "pipeline/progress.hpp"
#include "pipeline/settings.hpp"

namespace iso {

// Round objects, such as barrels and trees, are only tilted. Objects with straight
// edges, such as crates and stalls, are turned so that their edges follow the 2:1 grid.
enum class ObjectShape { Round, Edged };

struct ObjectRequest {
    Image front;         // reference, with or without background
    ObjectShape shape = ObjectShape::Round;
    Facing facing = Facing::Left;  // only for edged objects
    int referenceSize = 64;
    double height = 1;   // compared to the character
    int seed = 42;
    int colors = 32;
};

struct ObjectResult {
    Image sprite;
    int anchorX = 0, anchorY = 0;  // point that stands on the ground
    std::string warning;
};

// Rough size of the finished sprite. `content` is the box around the object.
Size objectSize(const ObjectRequest& request, Box content);

ObjectResult generateObject(const Settings& settings, const ObjectRequest& request, const Job& job);

}  // namespace iso
