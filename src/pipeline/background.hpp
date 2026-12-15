#pragma once
#include "core/image.hpp"
#include "pipeline/settings.hpp"

namespace iso {

// Cuts the subject out of a reference image. Images that already have a transparent
// background keep it; otherwise BiRefNet finds the subject. `solid` subjects, such as
// buildings, have no gaps that the background can be seen through.
Image cutOutSubject(const Settings& settings, const Image& image, bool solid);

}  // namespace iso
