#pragma once
#include "core/image.hpp"

namespace iso {

// How long edges become in each direction while a building is straightened.
struct EdgeStretch {
    double front = 1;     // edges running down to the right, along the front wall
    double side = 1;      // edges running up to the right, along the side wall
    double vertical = 1;
};

// Removes perspective from a building drawn on a plain background, with its front on the
// left. Afterwards walls follow exact 2:1 lines and upright edges are vertical. One global
// correction cannot do that, so a mesh then moves each part of the image separately.
Image straighten(const Image& image, const EdgeStretch& stretch = {});

// The global part alone. Mesh fits with different stretches can share its result.
Image straightenGlobal(const Image& image);
Image straightenMesh(const Image& image, const EdgeStretch& stretch);

// Where a cut-out building meets the ground. Angles are in degrees.
struct GroundFit {
    double left = 0, right = 0;  // 26.6 when correct
    int cornerX = 0, cornerY = 0;
    int frontWidth = 0, sideWidth = 0;
    double corner() const { return 180.0 - left - right; }
};
inline constexpr double kGroundCorner = 126.8699;

GroundFit measureGround(const Image& cutout);

// Height of the front wall near its left end, for a flat-roofed straightened building.
double measureWallHeight(const Image& cutout, const GroundFit& ground);
// Height of a front view at the matching place.
double frontViewHeight(const Image& cutout);

// Average lightness (0 to 1) of the walls on both sides of the ground corner.
struct WallLight {
    double left = 0, right = 0;
};
WallLight measureWallLight(const Image& cutout, const GroundFit& ground);

// Slides the columns of a cut-out up or down so both ground lines become exactly 2:1.
// Vertical lines stay vertical. Meant for the last few degrees only.
Image levelGround(const Image& cutout, const GroundFit& fit);

}  // namespace iso
