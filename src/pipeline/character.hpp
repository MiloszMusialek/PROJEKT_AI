#pragma once
#include <array>

#include "core/character_sheet.hpp"
#include "pipeline/progress.hpp"
#include "pipeline/settings.hpp"

namespace iso {

struct CharacterRequest {
    Image front;      // reference, with or without background
    int canvas = 64;  // 32 or 64
    std::array<int, kDirections> seeds{42, 42, 42, 42, 42, 42, 42, 42};
};

struct CharacterResult {
    DirectionViews views;  // large cut-outs, kept so one direction can be made again
    CharacterSheet sheet;
};

CharacterResult generateCharacter(const Settings& settings, const CharacterRequest& request, const Job& job);

// Makes only one direction again, with its seed from the request.
CharacterResult redoDirection(const Settings& settings, const CharacterRequest& request, DirectionViews views,
                              int direction, const Job& job);

}  // namespace iso
