#include "pipeline/settings.hpp"

#define NOMINMAX
#include <windows.h>

#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <utility>

namespace iso {
namespace fs = std::filesystem;

std::string Settings::firstMissing() const {
    const std::pair<const char*, const std::string*> files[] = {
        {"AI runtime", &runtime},      {"Qwen model", &model},       {"text encoder", &textEncoder},
        {"VAE", &vae},                 {"Lightning LoRA", &fastLora}, {"angles LoRA", &anglesLora},
        {"background model", &backgroundModel}};
    for (const auto& [name, path] : files) {
        std::error_code error;
        if (!fs::is_regular_file(fs::path(*path), error)) return std::string(name) + ": " + *path;
    }
    return {};
}

Settings loadSettings() {
    std::wstring buffer(32768, L'\0');
    buffer.resize(GetModuleFileNameW(nullptr, buffer.data(), 32768));
    for (fs::path folder = fs::path(buffer).parent_path();; folder = folder.parent_path()) {
        const fs::path file = folder / "settings.json";
        if (fs::exists(file)) {
            try {
                std::ifstream stream(file);
                const nlohmann::json json = nlohmann::json::parse(stream);
                const auto path = [&](const char* key) {
                    return (folder / fs::path(json.at(key).get<std::string>())).lexically_normal().string();
                };
                return {path("runtime"),  path("model"),      path("textEncoder"), path("vae"),
                        path("fastLora"), path("anglesLora"), path("backgroundModel")};
            } catch (const nlohmann::json::exception& error) {
                throw std::runtime_error("settings.json is not valid: " + std::string(error.what()));
            }
        }
        if (folder == folder.parent_path()) break;
    }
    throw std::runtime_error("settings.json was not found. Copy settings.example.json and set the model paths.");
}

}  // namespace iso
