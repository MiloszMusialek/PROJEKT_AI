#pragma once
#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

#include "pipeline/progress.hpp"

namespace iso {

// One piece of work in the background. `finish` runs on the UI thread, from poll().
class Task {
public:
    ~Task() { stop(); }

    void start(std::function<void(const Job&)> work, std::function<void(const std::string& error)> finish) {
        stop();
        cancel_ = false;
        done_ = false;
        error_.clear();
        step_.clear();
        fraction_ = 0;
        finish_ = std::move(finish);
        running_ = true;
        thread_ = std::thread([this, work = std::move(work)] {
            Job job;
            job.cancel = &cancel_;
            job.report = [this](const std::string& step, double fraction) {
                const std::lock_guard lock(mutex_);
                step_ = step;
                fraction_ = fraction;
            };
            std::string error;
            try {
                work(job);
            } catch (const Cancelled&) {
                error = kCancelled;
            } catch (const std::exception& e) {
                error = e.what();
            }
            const std::lock_guard lock(mutex_);
            error_ = error;
            done_ = true;
        });
    }

    void poll() {
        std::string error;
        {
            const std::lock_guard lock(mutex_);
            if (!running_ || !done_) return;
            error = error_;
        }
        thread_.join();
        running_ = false;
        const auto finish = std::move(finish_);
        if (finish) finish(error);
    }

    // Stops the work and drops its result.
    void stop() {
        cancel_ = true;
        if (thread_.joinable()) thread_.join();
        running_ = false;
    }

    void requestCancel() { cancel_ = true; }
    bool running() const { return running_; }
    bool cancelling() const { return running_ && cancel_; }
    std::string step() const {
        const std::lock_guard lock(mutex_);
        return step_;
    }
    double fraction() const {
        const std::lock_guard lock(mutex_);
        return fraction_;
    }

    static constexpr const char* kCancelled = "Cancelled";

private:
    std::thread thread_;
    mutable std::mutex mutex_;
    std::atomic<bool> cancel_{false};
    bool done_ = false;
    bool running_ = false;
    std::string error_, step_;
    double fraction_ = 0;
    std::function<void(const std::string&)> finish_;
};

}  // namespace iso
