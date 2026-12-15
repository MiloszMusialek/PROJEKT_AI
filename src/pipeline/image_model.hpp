#pragma once
#include <string>

#include "core/image.hpp"
#include "pipeline/progress.hpp"
#include "pipeline/settings.hpp"

namespace iso {

struct EditRequest {
    Image reference;
    std::string instruction;
    int width = 1024, height = 1024;  // rounded to multiples of 16
    bool turnCamera = false;          // adds the angles LoRA
    int seed = 42;
};

// Runs Qwen in its own process, so a crash or lack of memory cannot take the app down.
// Throws std::runtime_error with a readable message, or Cancelled.
Image editImage(const Settings& settings, const EditRequest& request, const Job& job);

}  // namespace iso
