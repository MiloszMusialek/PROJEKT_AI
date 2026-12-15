#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace iso {

struct Rgba {
    std::uint8_t r = 0, g = 0, b = 0, a = 0;
    bool operator==(const Rgba&) const = default;
};

// 8-bit sRGB image with straight (not premultiplied) alpha.
class Image {
public:
    Image() = default;
    Image(int width, int height, Rgba fill = {});

    int width() const { return width_; }
    int height() const { return height_; }
    bool empty() const { return pixels_.empty(); }

    Rgba& at(int x, int y) { return pixels_[index(x, y)]; }
    const Rgba& at(int x, int y) const { return pixels_[index(x, y)]; }

    std::vector<Rgba>& pixels() { return pixels_; }
    const std::vector<Rgba>& pixels() const { return pixels_; }

private:
    std::size_t index(int x, int y) const {
        return static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) +
               static_cast<std::size_t>(x);
    }
    int width_ = 0;
    int height_ = 0;
    std::vector<Rgba> pixels_;
};

// Paths are UTF-8. Both functions throw std::runtime_error on failure.
Image loadImage(const std::string& path);
void savePng(const Image& image, const std::string& path);

// Area-averaged resize in linear light, so shrinking does not darken or alias.
Image resizeArea(const Image& source, int width, int height);

}  // namespace iso
