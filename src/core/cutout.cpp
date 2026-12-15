#include "core/cutout.hpp"

#include <algorithm>
#include <cstdlib>
#include <stdexcept>
#include <utility>

namespace iso {
namespace {
constexpr std::uint8_t kSolid = 128;
}

Box contentBox(const Image& image) {
    int x0 = image.width(), y0 = image.height(), x1 = -1, y1 = -1;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            if (image.at(x, y).a >= kSolid) {
                x0 = std::min(x0, x);
                y0 = std::min(y0, y);
                x1 = std::max(x1, x);
                y1 = std::max(y1, y);
            }
    return x1 < 0 ? Box{} : Box{x0, y0, x1 - x0 + 1, y1 - y0 + 1};
}

Image crop(const Image& image, Box box) {
    const int x0 = std::clamp(box.x, 0, image.width()), y0 = std::clamp(box.y, 0, image.height());
    const int x1 = std::clamp(box.x + box.width, x0, image.width());
    const int y1 = std::clamp(box.y + box.height, y0, image.height());
    Image out(x1 - x0, y1 - y0);
    for (int y = 0; y < out.height(); ++y)
        for (int x = 0; x < out.width(); ++x) out.at(x, y) = image.at(x0 + x, y0 + y);
    return out;
}

Image mirrored(const Image& image) {
    Image out = image;
    for (int y = 0; y < out.height(); ++y)
        for (int x = 0; x < out.width(); ++x) out.at(x, y) = image.at(image.width() - 1 - x, y);
    return out;
}

Rgba borderColor(const Image& image) {
    const int w = image.width(), h = image.height();
    std::vector<Rgba> border;
    for (int x = 0; x < w; ++x) border.push_back(image.at(x, 0)), border.push_back(image.at(x, h - 1));
    for (int y = 0; y < h; ++y) border.push_back(image.at(0, y)), border.push_back(image.at(w - 1, y));
    const auto middle = [&](std::uint8_t Rgba::*channel) {
        std::nth_element(border.begin(), border.begin() + static_cast<std::ptrdiff_t>(border.size() / 2),
                         border.end(), [&](Rgba a, Rgba b) { return a.*channel < b.*channel; });
        return border[border.size() / 2].*channel;
    };
    return {middle(&Rgba::r), middle(&Rgba::g), middle(&Rgba::b), 255};
}

int colorDistance(Rgba a, Rgba b) {
    return std::abs(a.r - b.r) + std::abs(a.g - b.g) + std::abs(a.b - b.b);
}

void clearGaps(Image& cutout, const std::function<bool(Rgba)>& isBackground, int minPixels) {
    const int w = cutout.width(), h = cutout.height();
    const auto matches = [&](int x, int y) {
        const Rgba p = cutout.at(x, y);
        return p.a >= kSolid && isBackground(p);
    };
    Image seen(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            if (seen.at(x, y).a || !matches(x, y)) continue;
            std::vector<std::pair<int, int>> area{{x, y}};
            seen.at(x, y).a = 255;
            for (std::size_t i = 0; i < area.size(); ++i) {
                const auto [cx, cy] = area[i];
                for (const auto& [nx, ny] : {std::pair{cx + 1, cy}, {cx - 1, cy}, {cx, cy + 1}, {cx, cy - 1}})
                    if (nx >= 0 && ny >= 0 && nx < w && ny < h && !seen.at(nx, ny).a && matches(nx, ny)) {
                        seen.at(nx, ny).a = 255;
                        area.emplace_back(nx, ny);
                    }
            }
            if (static_cast<int>(area.size()) >= minPixels)
                for (const auto& [ax, ay] : area) cutout.at(ax, ay) = {};
        }
}

Image removePlainBackground(const Image& image, int tolerance) {
    Image out = image;
    const int w = image.width(), h = image.height();
    const Rgba background = borderColor(image);
    const int r = background.r, g = background.g, b = background.b;

    std::vector<std::pair<int, int>> open;
    const auto visit = [&](int x, int y) {
        if (x < 0 || y < 0 || x >= w || y >= h) return;
        Rgba& p = out.at(x, y);
        if (p.a == 0) return;
        if (std::abs(p.r - r) + std::abs(p.g - g) + std::abs(p.b - b) > tolerance) return;
        p = {};
        open.emplace_back(x, y);
    };
    for (int x = 0; x < w; ++x) visit(x, 0), visit(x, h - 1);
    for (int y = 0; y < h; ++y) visit(0, y), visit(w - 1, y);
    while (!open.empty()) {
        const auto [x, y] = open.back();
        open.pop_back();
        visit(x + 1, y);
        visit(x - 1, y);
        visit(x, y + 1);
        visit(x, y - 1);
    }
    return out;
}

void keepLargestPart(Image& image) {
    const int w = image.width(), h = image.height();
    std::vector<int> part(image.pixels().size(), 0);
    const auto id = [w](int x, int y) {
        return static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
    };
    std::vector<std::pair<int, int>> open;
    int parts = 0, best = 0;
    std::size_t bestSize = 0;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            if (part[id(x, y)] || image.at(x, y).a < kSolid) continue;
            ++parts;
            std::size_t size = 0;
            part[id(x, y)] = parts;
            open.assign(1, {x, y});
            while (!open.empty()) {
                const auto [cx, cy] = open.back();
                open.pop_back();
                ++size;
                for (const auto& [nx, ny] : {std::pair{cx + 1, cy}, {cx - 1, cy}, {cx, cy + 1}, {cx, cy - 1}})
                    if (nx >= 0 && ny >= 0 && nx < w && ny < h && !part[id(nx, ny)] &&
                        image.at(nx, ny).a >= kSolid) {
                        part[id(nx, ny)] = parts;
                        open.emplace_back(nx, ny);
                    }
            }
            if (size > bestSize) {
                bestSize = size;
                best = parts;
            }
        }
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            if (part[id(x, y)] != best || best == 0) image.at(x, y) = {};
}

void fillHoles(Image& cutout, const Image& original) {
    const int w = cutout.width(), h = cutout.height();
    Image outside(w, h);
    std::vector<std::pair<int, int>> open;
    const auto visit = [&](int x, int y) {
        if (x < 0 || y < 0 || x >= w || y >= h || outside.at(x, y).a || cutout.at(x, y).a >= kSolid) return;
        outside.at(x, y).a = 255;
        open.emplace_back(x, y);
    };
    for (int x = 0; x < w; ++x) visit(x, 0), visit(x, h - 1);
    for (int y = 0; y < h; ++y) visit(0, y), visit(w - 1, y);
    while (!open.empty()) {
        const auto [x, y] = open.back();
        open.pop_back();
        visit(x + 1, y);
        visit(x - 1, y);
        visit(x, y + 1);
        visit(x, y - 1);
    }
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            if (!outside.at(x, y).a && cutout.at(x, y).a < kSolid) {
                cutout.at(x, y) = original.at(x, y);
                cutout.at(x, y).a = 255;
            }
}

void trimEdge(Image& image, int pixels) {
    for (int round = 0; round < pixels; ++round) {
        const Image before = image;
        const auto clear = [&](int x, int y) {
            return x < 0 || y < 0 || x >= before.width() || y >= before.height() || before.at(x, y).a < kSolid;
        };
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x)
                if (clear(x - 1, y) || clear(x + 1, y) || clear(x, y - 1) || clear(x, y + 1))
                    image.at(x, y) = {};
    }
}

Image onBackground(const Image& image, Rgba background, int margin) {
    background.a = 255;
    Image out(image.width() + 2 * margin, image.height() + 2 * margin, background);
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            if (image.at(x, y).a >= kSolid) {
                out.at(x + margin, y + margin) = image.at(x, y);
                out.at(x + margin, y + margin).a = 255;
            }
    return out;
}

}  // namespace iso
