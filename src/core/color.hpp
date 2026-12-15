#pragma once
#include "core/image.hpp"

namespace iso {

struct Oklab {
    float l = 0, a = 0, b = 0;
};

float srgbToLinear(std::uint8_t value);
std::uint8_t linearToSrgb(float value);
Oklab toOklab(Rgba color);
Rgba fromOklab(const Oklab& color);  // always opaque
float distanceSquared(const Oklab& x, const Oklab& y);

// Averages colours in linear light, weighted by alpha.
class ColorSum {
public:
    void add(Rgba color, double weight = 1.0);
    Rgba average() const;

private:
    double r_ = 0, g_ = 0, b_ = 0, a_ = 0, weight_ = 0;
};

}  // namespace iso
