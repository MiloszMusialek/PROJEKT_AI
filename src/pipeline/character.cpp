#include "pipeline/character.hpp"

#include <stdexcept>
#include <string>
#include <utility>

#include "core/cutout.hpp"
#include "pipeline/backdrop.hpp"
#include "pipeline/background.hpp"
#include "pipeline/image_model.hpp"

namespace iso {
namespace {

constexpr int kWidth = 576, kHeight = 848;

struct Turn {
    const char* view;
    const char* pose;
};
// Qwen often mixes up left and right. These turns work, so the three directions that look
// right are made from a mirrored character and mirrored back.
constexpr Turn kTurns[] = {
    {"front view", "Face, chest and shoes point to the viewer."},
    {"front-right quarter view",
     "The whole body, face, chest and shoes are turned diagonally towards the lower left corner of the picture."},
    {"right side view", "Exact side profile, with face, chest and shoes all pointing to the left edge of the picture."},
    {"back-right quarter view",
     "Seen from behind, the whole body, chest and shoes are turned diagonally away towards the upper left corner of "
     "the picture."},
    {"back view", "Seen exactly from behind, the face is not visible."}};

const char* const kSame =
    " The same character with the same face, hair, body proportions, clothes and colours, still holding everything "
    "they hold in the same hand, standing upright in the same relaxed pose, full body from head to feet. Even soft "
    "light, no ground, no shadow. Plain ";

// The reference, ready to be turned.
struct Prepared {
    Image picture;
    std::string ending;
};

Prepared prepare(const Settings& settings, const CharacterRequest& request, const Job& job) {
    job.step("Removing the background", 0.01);
    const Image cut = cutOutSubject(settings, request.front, false);
    const Box content = contentBox(cut);
    if (content.empty()) throw std::runtime_error("No character was found in this image.");
    const bool plain = hasPlainBackground(request.front);
    const Backdrop& backdrop = pickBackdrop(cut);
    return {framed(crop(plain ? request.front : cut, content), kWidth, kHeight, 0.84,
                   plain ? borderColor(request.front) : backdrop.color),
            std::string(backdrop.name) + " background."};
}

Image turned(const Settings& settings, const Prepared& prepared, int direction, int seed, const Job& job) {
    const bool flip = direction > 4;
    const Turn& turn = kTurns[flip ? kDirections - direction : direction];
    EditRequest edit;
    edit.reference = flip ? mirrored(prepared.picture) : prepared.picture;
    edit.instruction =
        std::string("<sks> ") + turn.view + " elevated shot medium shot. " + turn.pose + kSame + prepared.ending;
    edit.width = kWidth;
    edit.height = kHeight;
    edit.turnCamera = true;
    for (int attempt = 0; attempt < 2; ++attempt) {
        edit.seed = seed + attempt * 1000;
        Image view = withoutBackdrop(settings, editImage(settings, edit, job));
        const Box box = contentBox(view);
        // Anything much smaller is a piece of the character, not all of it.
        if (box.height < kHeight / 2) continue;
        view = crop(view, box);
        return flip ? mirrored(view) : view;
    }
    throw std::runtime_error("No usable character came out of this image. Try a clearer picture of the full body.");
}

CharacterResult finish(DirectionViews views, int canvas, const Job& job) {
    job.step("Finishing the sprite", 0.98);
    CharacterResult result;
    result.sheet = makeCharacterSheet(views, canvas, canvas >= 64 ? 32 : 20);
    result.views = std::move(views);
    return result;
}

}  // namespace

CharacterResult generateCharacter(const Settings& settings, const CharacterRequest& request, const Job& job) {
    const Prepared prepared = prepare(settings, request, job);
    DirectionViews views;
    for (int i = 0; i < kDirections; ++i) {
        const auto index = static_cast<std::size_t>(i);
        job.step("Drawing direction " + std::to_string(i + 1) + " of " + std::to_string(kDirections),
                 0.03 + 0.94 * i / kDirections);
        views[index] = turned(settings, prepared, i, request.seeds[index], job);
    }
    return finish(std::move(views), request.canvas, job);
}

CharacterResult redoDirection(const Settings& settings, const CharacterRequest& request, DirectionViews views,
                              int direction, const Job& job) {
    const auto index = static_cast<std::size_t>(direction);
    const int seed = request.seeds.at(index);
    const Prepared prepared = prepare(settings, request, job);
    job.step(std::string("Drawing ") + kDirectionNames[index] + " again", 0.1);
    views[index] = turned(settings, prepared, direction, seed, job);
    return finish(std::move(views), request.canvas, job);
}

}  // namespace iso
