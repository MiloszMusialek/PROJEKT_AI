#pragma once
#include <atomic>
#include <functional>
#include <stdexcept>
#include <string>

namespace iso {

struct Cancelled : std::runtime_error {
    Cancelled() : std::runtime_error("Cancelled") {}
};

// Passed through long work, so it can report what it is doing and be stopped.
struct Job {
    std::function<void(const std::string& step, double fraction)> report;
    const std::atomic<bool>* cancel = nullptr;

    void step(const std::string& text, double fraction) const {
        check();
        if (report) report(text, fraction);
    }
    void check() const {
        if (cancel && *cancel) throw Cancelled();
    }
};

}  // namespace iso
