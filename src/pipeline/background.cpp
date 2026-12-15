#include "pipeline/background.hpp"

#include <onnxruntime_cxx_api.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <stdexcept>

#include "core/cutout.hpp"

namespace iso {
namespace {

constexpr int kSize = 1024;
constexpr std::size_t kArea = static_cast<std::size_t>(kSize) * kSize;

std::vector<float> findSubject(const Settings& settings, const Image& image) {
    const Image small = resizeArea(image, kSize, kSize);
    std::vector<float> input(3 * kArea);
    for (std::size_t i = 0; i < kArea; ++i) {
        const Rgba p = small.pixels()[i];
        input[i] = (static_cast<float>(p.r) / 255 - 0.485f) / 0.229f;
        input[i + kArea] = (static_cast<float>(p.g) / 255 - 0.456f) / 0.224f;
        input[i + 2 * kArea] = (static_cast<float>(p.b) / 255 - 0.406f) / 0.225f;
    }
    Ort::Env env(ORT_LOGGING_LEVEL_ERROR, "background");
    Ort::Session session(env, std::filesystem::path(settings.backgroundModel).c_str(), Ort::SessionOptions{});
    Ort::AllocatorWithDefaultOptions allocator;
    const auto inName = session.GetInputNameAllocated(0, allocator);
    const auto outName = session.GetOutputNameAllocated(session.GetOutputCount() - 1, allocator);
    const char* inNames[] = {inName.get()};
    const char* outNames[] = {outName.get()};
    const std::array<std::int64_t, 4> shape{1, 3, kSize, kSize};
    const auto memory = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    const Ort::Value tensor =
        Ort::Value::CreateTensor<float>(memory, input.data(), input.size(), shape.data(), shape.size());
    const auto result = session.Run(Ort::RunOptions{nullptr}, inNames, &tensor, 1, outNames, 1);
    if (result[0].GetTensorTypeAndShapeInfo().GetElementCount() != kArea)
        throw std::runtime_error("unexpected mask size");
    const float* values = result[0].GetTensorData<float>();
    return {values, values + kArea};
}

}  // namespace

Image cutOutSubject(const Settings& settings, const Image& image, bool solid) {
    Image out = image;
    const auto clear =
        std::count_if(image.pixels().begin(), image.pixels().end(), [](Rgba p) { return p.a < 128; });
    if (static_cast<double>(clear) < 0.02 * static_cast<double>(image.pixels().size())) {
        std::vector<float> mask;
        try {
            mask = findSubject(settings, image);
        } catch (const std::exception& error) {
            throw std::runtime_error("Background removal failed: " + std::string(error.what()));
        }
        // Some exports already end with a sigmoid, others return raw scores.
        const auto [low, high] = std::minmax_element(mask.begin(), mask.end());
        const float least = *low < -0.01f || *high > 1.01f ? 0.0f : 0.5f;
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x) {
                const auto mx = static_cast<std::size_t>(x * kSize / image.width());
                const auto my = static_cast<std::size_t>(y * kSize / image.height());
                if (mask[my * kSize + mx] < least) out.at(x, y) = {};
            }
        if (solid) fillHoles(out, image);
    }
    for (Rgba& p : out.pixels()) p = p.a < 128 ? Rgba{} : Rgba{p.r, p.g, p.b, 255};
    keepLargestPart(out);
    if (contentBox(out).empty()) throw std::runtime_error("No subject was found in this image.");
    return out;
}

}  // namespace iso
