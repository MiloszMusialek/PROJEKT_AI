#pragma once
#include "core/image.hpp"
#include "pipeline/settings.hpp"

namespace iso {

// The plain colour Qwen draws behind a subject. Gaps in the subject are found by this
// colour, so it must not occur in the subject itself.
struct Backdrop {
    Rgba color;
    const char* name;
};
const Backdrop& pickBackdrop(const Image& cutout);

// Fits the cut-out into the middle of a picture. `fill` is how much of it may be used.
Image framed(const Image& cutout, int width, int height, double fill, Rgba background);

// Removes the backdrop from a generated picture, also where it shows through gaps, such
// as between branches or an arm and the body.
Image withoutBackdrop(const Settings& settings, const Image& image);

// True when the picture is opaque and has one colour all around its border.
bool hasPlainBackground(const Image& image);

}  // namespace iso
