#include "core/image.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

#include "core/color.hpp"

#ifdef _MSC_VER
#pragma warning(push, 0)
#pragma warning(disable : 4996)
#endif
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image.h>
#include <stb_image_write.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

namespace iso {

Image::Image(int width, int height, Rgba fill) : width_(width), height_(height) {
    if (width <= 0 || height <= 0) throw std::invalid_argument("image size must be positive");
    pixels_.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height), fill);
}

Image loadImage(const std::string& path) {
    int w = 0, h = 0, channels = 0;
    stbi_uc* data = stbi_load(path.c_str(), &w, &h, &channels, 4);
    if (!data) throw std::runtime_error("Could not open image: " + path);
    Image image(w, h);
    std::memcpy(image.pixels().data(), data, image.pixels().size() * sizeof(Rgba));
    stbi_image_free(data);
    return image;
}

void savePng(const Image& image, const std::string& path) {
    if (image.empty()) throw std::runtime_error("Nothing to save: " + path);
    if (!stbi_write_png(path.c_str(), image.width(), image.height(), 4, image.pixels().data(),
                        image.width() * 4))
        throw std::runtime_error("Could not save image: " + path);
}

Image resizeArea(const Image& source, int width, int height) {
    Image out(width, height);
    const double sx = static_cast<double>(source.width()) / width;
    const double sy = static_cast<double>(source.height()) / height;
    for (int y = 0; y < height; ++y) {
        const double y0 = y * sy, y1 = (y + 1) * sy;
        const int lastY = std::min(source.height(), static_cast<int>(std::ceil(y1 - 1e-9)));
        for (int x = 0; x < width; ++x) {
            const double x0 = x * sx, x1 = (x + 1) * sx;
            const int lastX = std::min(source.width(), static_cast<int>(std::ceil(x1 - 1e-9)));
            ColorSum sum;
            for (int v = static_cast<int>(y0); v < lastY; ++v) {
                const double wy = std::min<double>(v + 1, y1) - std::max<double>(v, y0);
                for (int u = static_cast<int>(x0); u < lastX; ++u) {
                    const double wx = std::min<double>(u + 1, x1) - std::max<double>(u, x0);
                    if (wx > 0 && wy > 0) sum.add(source.at(u, v), wx * wy);
                }
            }
            out.at(x, y) = sum.average();
        }
    }
    return out;
}

}  // namespace iso
