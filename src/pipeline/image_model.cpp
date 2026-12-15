#include "pipeline/image_model.hpp"

#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <filesystem>
#include <memory>
#include <vector>

namespace iso {
namespace fs = std::filesystem;
namespace {

std::wstring widen(const std::string& text) {
    if (text.empty()) return {};
    const int size = static_cast<int>(text.size());
    const int length = MultiByteToWideChar(CP_UTF8, 0, text.data(), size, nullptr, 0);
    std::wstring out(static_cast<std::size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), size, out.data(), length);
    return out;
}

// Quoting rules of CommandLineToArgvW.
std::wstring quoted(const std::string& argument) {
    std::wstring out = L"\"";
    std::size_t slashes = 0;
    for (wchar_t c : widen(argument)) {
        if (c == L'\\') {
            ++slashes;
        } else {
            if (c == L'"') out.append(slashes + 1, L'\\');
            slashes = 0;
        }
        out += c;
    }
    out.append(slashes, L'\\');
    return out + L"\"";
}

struct HandleCloser {
    void operator()(HANDLE handle) const {
        if (handle && handle != INVALID_HANDLE_VALUE) CloseHandle(handle);
    }
};
using Handle = std::unique_ptr<void, HandleCloser>;

struct TempFolder {
    fs::path path;
    TempFolder() {
        static std::atomic<int> count{0};
        path = fs::temp_directory_path() /
               ("projekt_ai_" + std::to_string(GetCurrentProcessId()) + "_" + std::to_string(count++));
        fs::create_directories(path);
    }
    ~TempFolder() {
        std::error_code ignored;
        fs::remove_all(path, ignored);
    }
};

// Runs a program without a window and returns its output.
std::string run(const std::vector<std::string>& arguments, DWORD& exitCode, const Job& job) {
    SECURITY_ATTRIBUTES inherit{sizeof(inherit), nullptr, TRUE};
    HANDLE readRaw = nullptr, writeRaw = nullptr;
    if (!CreatePipe(&readRaw, &writeRaw, &inherit, 0)) throw std::runtime_error("Could not start the AI runtime.");
    Handle read(readRaw), write(writeRaw);
    SetHandleInformation(read.get(), HANDLE_FLAG_INHERIT, 0);
    Handle nothing(CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit, OPEN_EXISTING,
                               0, nullptr));

    // Closing the job ends the AI process too, even when the app itself crashes.
    Handle group(CreateJobObjectW(nullptr, nullptr));
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(group.get(), JobObjectExtendedLimitInformation, &limits, sizeof(limits));

    std::wstring command;
    for (const std::string& argument : arguments) command += quoted(argument) + L" ";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = nothing.get();
    startup.hStdOutput = startup.hStdError = write.get();
    PROCESS_INFORMATION info{};
    if (!CreateProcessW(widen(arguments[0]).c_str(), command.data(), nullptr, nullptr, TRUE,
                        CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, nullptr, &startup, &info))
        throw std::runtime_error("Could not start the AI runtime: " + arguments[0]);
    Handle process(info.hProcess), thread(info.hThread);
    AssignProcessToJobObject(group.get(), process.get());
    ResumeThread(thread.get());
    write.reset();

    std::string output;
    char buffer[4096];
    for (;;) {
        if (job.cancel && *job.cancel) {
            TerminateJobObject(group.get(), 1);
            WaitForSingleObject(process.get(), 5000);  // so its files can be deleted
            throw Cancelled();
        }
        const bool finished = WaitForSingleObject(process.get(), 50) == WAIT_OBJECT_0;
        DWORD available = 0;
        while (PeekNamedPipe(read.get(), nullptr, 0, nullptr, &available, nullptr) && available > 0) {
            DWORD got = 0;
            if (!ReadFile(read.get(), buffer, std::min<DWORD>(available, sizeof(buffer)), &got, nullptr)) break;
            output.append(buffer, got);
        }
        if (finished) break;
    }
    GetExitCodeProcess(process.get(), &exitCode);
    return output;
}

}  // namespace

Image editImage(const Settings& settings, const EditRequest& request, const Job& job) {
    if (const std::string missing = settings.firstMissing(); !missing.empty())
        throw std::runtime_error("File not found. " + missing);
    const fs::path fast(settings.fastLora), angles(settings.anglesLora);
    if (request.turnCamera && fast.parent_path() != angles.parent_path())
        throw std::runtime_error("Both LoRA files must be in the same folder.");

    TempFolder folder;
    const std::string input = (folder.path / "in.png").string(), output = (folder.path / "out.png").string();
    savePng(request.reference, input);
    const auto size = [](int v) { return std::to_string(std::max(256, (v + 8) / 16 * 16)); };
    std::string prompt = request.instruction + "<lora:" + fast.stem().string() + ":1>";
    if (request.turnCamera) prompt += "<lora:" + angles.stem().string() + ":0.9>";

    DWORD code = 0;
    const std::string log = run(
        {settings.runtime, "--diffusion-model", settings.model, "--llm", settings.textEncoder, "--vae",
         settings.vae, "--lora-model-dir", fast.parent_path().string(), "--model-args",
         "qwen_image_zero_cond_t=true", "--flow-shift", "3", "--offload-to-cpu", "--cfg-scale", "1.0",
         "--sampling-method", "euler", "--steps", "4", "-W", size(request.width), "-H", size(request.height),
         "-s", std::to_string(request.seed), "-r", input, "-p", prompt, "-o", output},
        code, job);
    if (code != 0 || !fs::exists(folder.path / "out.png")) {
        if (log.find("out of memory") != std::string::npos || log.find("failed to allocate") != std::string::npos)
            throw std::runtime_error(
                "The graphics card ran out of memory. Close other programs that use it and try again.");
        throw std::runtime_error("The AI runtime stopped with an error.\n" +
                                 (log.size() > 600 ? log.substr(log.size() - 600) : log));
    }
    return loadImage(output);
}

}  // namespace iso
