#include "core/color.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace iso {

float srgbToLinear(std::uint8_t value) {
    static const std::array<float, 256> table = [] {
        std::array<float, 256> t{};
        for (int i = 0; i < 256; ++i) {
            const float c = static_cast<float>(i) / 255.0f;
            t[static_cast<std::size_t>(i)] =
                c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
        }
        return t;
    }();
    return table[value];
}

std::uint8_t linearToSrgb(float value) {
    const float v = std::clamp(value, 0.0f, 1.0f);
    const float c = v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f;
    return static_cast<std::uint8_t>(std::lround(std::clamp(c, 0.0f, 1.0f) * 255.0f));
}

Oklab toOklab(Rgba c) {
    const float r = srgbToLinear(c.r), g = srgbToLinear(c.g), b = srgbToLinear(c.b);
    const float l = std::cbrt(0.4122214708f * r + 0.5363325363f * g + 0.0514459929f * b);
    const float m = std::cbrt(0.2119034982f * r + 0.6806995451f * g + 0.1073969566f * b);
    const float s = std::cbrt(0.0883024619f * r + 0.2817188376f * g + 0.6299787005f * b);
    return {0.2104542553f * l + 0.7936177850f * m - 0.0040720468f * s,
            1.9779984951f * l - 2.4285922050f * m + 0.4505937099f * s,
            0.0259040371f * l + 0.7827717662f * m - 0.8086757660f * s};
}

float distanceSquared(const Oklab& x, const Oklab& y) {
    const float l = x.l - y.l, a = x.a - y.a, b = x.b - y.b;
    return l * l + a * a + b * b;
}

void ColorSum::add(Rgba c, double weight) {
    const double alpha = weight * c.a / 255.0;
    r_ += alpha * srgbToLinear(c.r);
    g_ += alpha * srgbToLinear(c.g);
    b_ += alpha * srgbToLinear(c.b);
    a_ += alpha;
    weight_ += weight;
}

Rgba ColorSum::average() const {
    if (weight_ <= 0 || a_ <= 0) return {};
    return {linearToSrgb(static_cast<float>(r_ / a_)), linearToSrgb(static_cast<float>(g_ / a_)),
            linearToSrgb(static_cast<float>(b_ / a_)),
            static_cast<std::uint8_t>(std::lround(std::min(1.0, a_ / weight_) * 255.0))};
}

}  // namespace iso
