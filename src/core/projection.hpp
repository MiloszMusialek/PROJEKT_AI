#pragma once
#include "core/image.hpp"

namespace iso {

// The 2:1 projection is a camera 30 degrees above the ground, turned 45 degrees.
// A horizontal wall edge shrinks by cos(45) and a vertical one by cos(30), so with
// heights kept as they are, widths are multiplied by cos(45) / cos(30).
inline constexpr double kWallWidthRatio = 0.81649658092772603;

// Screen direction the front of the building points to.
enum class Facing { Left, Right };

// Width in pixels of a wall once it is drawn on the isometric plane.
int projectedWallWidth(int sourceWidth, double scale);

// Scales a front view and slants it onto the isometric wall plane. Columns move by
// whole pixels, one down for every two across, so edges step exactly 2:1.
Image projectFacade(const Image& front, double scale, Facing facing);

}  // namespace iso
