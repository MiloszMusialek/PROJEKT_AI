#pragma once
#include <string>

namespace iso {

// Where the AI runtime and model files are. All paths are UTF-8.
struct Settings {
    std::string runtime;          // sd-cli.exe
    std::string model;            // Qwen-Image-Edit 2511
    std::string textEncoder;
    std::string vae;
    std::string fastLora;         // 4-step Lightning LoRA
    std::string anglesLora;
    std::string backgroundModel;  // BiRefNet, ONNX

    // Name and path of the first file that does not exist, empty when all are there.
    std::string firstMissing() const;
};

// Reads settings.json from the program's folder or one of its parents.
// Relative paths are relative to that file. Throws when it is missing or invalid.
Settings loadSettings();

}  // namespace iso
