#include "core/character_sheet.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "core/cutout.hpp"
#include "core/pixelizer.hpp"

namespace iso {
namespace {

constexpr int kMargin = 1;  // empty pixels around the character

// The middle of the body. Unlike the middle of the box around it, one outstretched hand
// or foot hardly moves it.
double bodyCenter(const Image& image) {
    double sum = 0, count = 0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            if (image.at(x, y).a >= 128) {
                sum += x + 0.5;
                ++count;
            }
    return count > 0 ? sum / count : image.width() / 2.0;
}

// The rows from head to feet. Thin parts that reach further, such as the tip of a sword,
// do not make a character taller.
struct Rows {
    int top = 0, bottom = 0;
    int height() const { return bottom - top; }
};

Rows bodyRows(const Image& cut) {
    const int thick = std::max(2, cut.height() / 40);
    Rows rows{cut.height(), 0};
    for (int y = 0; y < cut.height(); ++y) {
        int run = 0, longest = 0;
        for (int x = 0; x < cut.width(); ++x) {
            run = cut.at(x, y).a >= 128 ? run + 1 : 0;
            longest = std::max(longest, run);
        }
        if (longest < thick) continue;
        rows.top = std::min(rows.top, y);
        rows.bottom = y + 1;
    }
    return rows.height() > cut.height() / 2 ? rows : Rows{0, cut.height()};
}

}  // namespace

CharacterSheet makeCharacterSheet(const DirectionViews& views, int canvas, int colors) {
    const int room = canvas - 2 * kMargin;
    if (room < 1) throw std::invalid_argument("the canvas is too small");
    DirectionViews cut;
    std::array<Rows, kDirections> body;
    // Views can differ a little in size, so everything is measured in body heights.
    double widest = 0, above = 0, below = 0;
    for (std::size_t i = 0; i < views.size(); ++i) {
        cut[i] = crop(views[i], contentBox(views[i]));
        if (cut[i].empty()) throw std::invalid_argument("a direction is empty");
        body[i] = bodyRows(cut[i]);
        const double height = body[i].height();
        widest = std::max(widest, cut[i].width() / height);
        above = std::max(above, body[i].top / height);
        below = std::max(below, (cut[i].height() - body[i].bottom) / height);
    }
    const double tall = room / std::max(1 + above + below, widest);
    const int foot = canvas - kMargin - static_cast<int>(std::lround(below * tall));

    CharacterSheet sheet{Image(canvas * kDirections, canvas), canvas / 2, foot - 1};
    for (int i = 0; i < kDirections; ++i) {
        const auto index = static_cast<std::size_t>(i);
        const Image& view = cut[index];
        const double scale = tall / body[index].height();
        const int wide = std::clamp(static_cast<int>(std::lround(view.width() * scale)), 1, room);
        const int high = std::clamp(static_cast<int>(std::lround(view.height() * scale)), 1, room);
        Image small = resizeArea(view, wide, high);
        // A strong dark outline would swallow thin arms and legs.
        makeCrisp(small, canvas >= 64 ? 0.8 : 0.5, canvas >= 64 ? 0.8 : 0.85);
        const int left = std::clamp(static_cast<int>(std::lround(canvas / 2.0 - bodyCenter(view) * scale)), kMargin,
                                    canvas - kMargin - wide);
        const int top = std::clamp(foot - static_cast<int>(std::lround(body[index].bottom * scale)), kMargin,
                                   canvas - kMargin - high);
        for (int y = 0; y < high; ++y)
            for (int x = 0; x < wide; ++x) sheet.image.at(i * canvas + left + x, top + y) = small.at(x, y);
    }
    applyPalette(sheet.image, buildPalette(sheet.image, colors));
    removeSpecks(sheet.image, 3);
    return sheet;
}

}  // namespace iso
