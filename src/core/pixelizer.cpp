#include "core/pixelizer.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

#include "core/color.hpp"

namespace iso {
namespace {

constexpr std::uint8_t kSolid = 128;

std::size_t nearest(const std::vector<Oklab>& centers, const Oklab& color) {
    std::size_t best = 0;
    float bestDistance = std::numeric_limits<float>::max();
    for (std::size_t i = 0; i < centers.size(); ++i) {
        const float d = distanceSquared(centers[i], color);
        if (d < bestDistance) {
            bestDistance = d;
            best = i;
        }
    }
    return best;
}

}  // namespace

std::vector<Rgba> buildPalette(const Image& image, int colors) {
    if (colors < 1) throw std::invalid_argument("palette needs at least one colour");
    std::vector<Rgba> samples;
    for (Rgba p : image.pixels())
        if (p.a >= kSolid) samples.push_back({p.r, p.g, p.b, 255});
    if (samples.empty()) return {};

    // 64k samples are plenty; more only slows down large references.
    const std::size_t step = samples.size() / 65536 + 1;
    std::vector<Rgba> used;
    std::vector<Oklab> points;
    for (std::size_t i = 0; i < samples.size(); i += step) {
        used.push_back(samples[i]);
        points.push_back(toOklab(samples[i]));
    }

    // Start from colours as different as possible, so small accents survive.
    std::vector<Oklab> centers{points.front()};
    std::vector<float> gap(points.size(), std::numeric_limits<float>::max());
    while (centers.size() < static_cast<std::size_t>(colors)) {
        std::size_t farthest = 0;
        for (std::size_t i = 0; i < points.size(); ++i) {
            gap[i] = std::min(gap[i], distanceSquared(points[i], centers.back()));
            if (gap[i] > gap[farthest]) farthest = i;
        }
        if (gap[farthest] <= 0) break;
        centers.push_back(points[farthest]);
    }

    std::vector<Rgba> palette(centers.size());
    for (int round = 0; round < 12; ++round) {
        std::vector<ColorSum> sums(centers.size());
        std::vector<bool> hit(centers.size(), false);
        for (std::size_t i = 0; i < points.size(); ++i) {
            const std::size_t c = nearest(centers, points[i]);
            sums[c].add(used[i]);
            hit[c] = true;
        }
        for (std::size_t c = 0; c < centers.size(); ++c) {
            if (!hit[c]) continue;
            palette[c] = sums[c].average();
            centers[c] = toOklab(palette[c]);
        }
    }
    std::erase_if(palette, [](Rgba p) { return p.a == 0; });
    return palette;
}

void applyPalette(Image& image, const std::vector<Rgba>& palette) {
    std::vector<Oklab> centers;
    for (Rgba p : palette) centers.push_back(toOklab(p));
    for (Rgba& p : image.pixels()) {
        if (p.a < kSolid || palette.empty()) {
            p = {};
        } else {
            p = palette[nearest(centers, toOklab(p))];
            p.a = 255;
        }
    }
}

void removeSpecks(Image& image, int minSize) {
    const int w = image.width(), h = image.height();
    std::vector<bool> seen(image.pixels().size(), false);
    const auto id = [w](int x, int y) {
        return static_cast<std::size_t>(y) * static_cast<std::size_t>(w) +
               static_cast<std::size_t>(x);
    };
    std::vector<std::pair<int, int>> group;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            if (seen[id(x, y)] || image.at(x, y).a == 0) continue;
            group.assign(1, {x, y});
            seen[id(x, y)] = true;
            for (std::size_t i = 0; i < group.size(); ++i) {
                const auto [cx, cy] = group[i];
                for (int ny = std::max(0, cy - 1); ny <= std::min(h - 1, cy + 1); ++ny)
                    for (int nx = std::max(0, cx - 1); nx <= std::min(w - 1, cx + 1); ++nx)
                        if (!seen[id(nx, ny)] && image.at(nx, ny).a != 0) {
                            seen[id(nx, ny)] = true;
                            group.emplace_back(nx, ny);
                        }
            }
            if (group.size() < static_cast<std::size_t>(std::max(0, minSize)))
                for (const auto& [gx, gy] : group) image.at(gx, gy) = {};
        }
    }
}

Image restoreColors(const Image& art, const Image& original, int radius, double texture) {
    const int w = art.width(), h = art.height();
    if (original.width() != w || original.height() != h)
        throw std::invalid_argument("art and original must have the same size");
    if (radius < 1 || texture < 0 || texture > 1)
        throw std::invalid_argument("radius or texture is out of range");

    struct Sum {
        double art[3]{}, original[3]{}, count = 0;
    };
    // Summed-area table, so the cost does not depend on the radius.
    const std::size_t stride = static_cast<std::size_t>(w) + 1;
    std::vector<Sum> table(stride * (static_cast<std::size_t>(h) + 1));
    const auto cell = [&](int x, int y) -> Sum& {
        return table[static_cast<std::size_t>(y) * stride + static_cast<std::size_t>(x)];
    };
    for (int y = 0; y < h; ++y) {
        Sum row;
        for (int x = 0; x < w; ++x) {
            if (art.at(x, y).a >= kSolid && original.at(x, y).a >= kSolid) {
                const Oklab a = toOklab(art.at(x, y)), o = toOklab(original.at(x, y));
                const float av[3] = {a.l, a.a, a.b}, ov[3] = {o.l, o.a, o.b};
                for (int i = 0; i < 3; ++i) {
                    row.art[i] += av[i];
                    row.original[i] += ov[i];
                }
                ++row.count;
            }
            Sum& out = cell(x + 1, y + 1);
            const Sum& above = cell(x + 1, y);
            for (int i = 0; i < 3; ++i) {
                out.art[i] = above.art[i] + row.art[i];
                out.original[i] = above.original[i] + row.original[i];
            }
            out.count = above.count + row.count;
        }
    }

    Image out = art;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            if (art.at(x, y).a < kSolid) continue;
            const int x0 = std::max(0, x - radius), x1 = std::min(w, x + radius + 1);
            const int y0 = std::max(0, y - radius), y1 = std::min(h, y + radius + 1);
            const Sum &a = cell(x0, y0), &b = cell(x1, y0), &c = cell(x0, y1), &d = cell(x1, y1);
            const double count = d.count - b.count - c.count + a.count;
            if (count < 1) continue;
            const auto mean = [&](const double (Sum::*field)[3], int i) {
                return ((d.*field)[i] - (b.*field)[i] - (c.*field)[i] + (a.*field)[i]) / count;
            };
            const Oklab here = toOklab(art.at(x, y));
            const bool both = original.at(x, y).a >= kSolid;
            const Oklab there = both ? toOklab(original.at(x, y)) : here;
            const float hv[3] = {here.l, here.a, here.b}, tv[3] = {there.l, there.a, there.b};
            // White and grey stay neutral when they are neutral in both pictures. Otherwise a
            // strongly coloured neighbour, such as a red stripe, would tint them.
            const double colorful = std::max(std::hypot(here.a, here.b), std::hypot(there.a, there.b));
            const double tint = std::min(1.0, colorful / 0.06);
            float result[3];
            for (int i = 0; i < 3; ++i) {
                const double from = mean(&Sum::art, i), to = mean(&Sum::original, i);
                const double shift = (to - from) * (i == 0 ? 1.0 : tint);
                const double detail = both ? texture * (tv[i] - to) : 0.0;
                result[i] = static_cast<float>(hv[i] + shift + detail);
            }
            const std::uint8_t alpha = art.at(x, y).a;
            out.at(x, y) = fromOklab({result[0], result[1], result[2]});
            out.at(x, y).a = alpha;
        }
    }
    return out;
}

void makeCrisp(Image& image, double sharpen, double outline) {
    const Image before = image;
    const auto solid = [&](int x, int y) {
        return x >= 0 && y >= 0 && x < before.width() && y < before.height() && before.at(x, y).a >= kSolid;
    };
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x) {
            if (!solid(x, y)) continue;
            Oklab here = toOklab(before.at(x, y));
            double sum = 0;
            int count = 0;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx)
                    if ((dx || dy) && solid(x + dx, y + dy)) {
                        sum += toOklab(before.at(x + dx, y + dy)).l;
                        ++count;
                    }
            double light = here.l;
            if (count) light += sharpen * (here.l - sum / count);
            const bool outside = !solid(x - 1, y) || !solid(x + 1, y) || !solid(x, y - 1) || !solid(x, y + 1);
            if (outside) light = std::min(light, outline * here.l + 0.02);
            here.l = static_cast<float>(std::clamp(light, 0.05, 0.98));
            here.a *= 1.15f;
            here.b *= 1.15f;
            image.at(x, y) = fromOklab(here);
            image.at(x, y).a = before.at(x, y).a;
        }
}

Image pixelize(const Image& source, int width, int height, const std::vector<Rgba>& palette,
               int minSpeck) {
    Image out = resizeArea(source, width, height);
    applyPalette(out, palette);
    removeSpecks(out, minSpeck);
    return out;
}

Image pixelize(const Image& source, int width, int height, const PixelizeOptions& options) {
    Image small = resizeArea(source, width, height);
    if (options.crisp) makeCrisp(small);
    applyPalette(small, buildPalette(small, options.colors));
    removeSpecks(small, options.minSpeck);
    return small;
}

}  // namespace iso
