#pragma once
#include <array>

#include "core/image.hpp"

namespace iso {

// Where the character looks on the screen, going round from the viewer to the left.
inline constexpr int kDirections = 8;
inline constexpr std::array<const char*, kDirections> kDirectionNames = {"south", "southwest", "west", "northwest",
                                                                         "north", "northeast", "east", "southeast"};
using DirectionViews = std::array<Image, kDirections>;

struct CharacterSheet {
    Image image;                   // 8 square canvases side by side
    int anchorX = 0, anchorY = 0;  // the point on every canvas that stands on the ground
};

// Puts 8 cut-outs on canvases. They share one scale, one palette and one foot line, so the
// character does not jump or change colour when it turns.
CharacterSheet makeCharacterSheet(const DirectionViews& views, int canvas, int colors);

}  // namespace iso
