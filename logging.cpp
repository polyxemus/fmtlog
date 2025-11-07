// logging

// Project headers
#include "logging.hpp"

#include "exceptions.hpp"

#include "utils/numbers.hpp"

// Standard headers
#include <array>
#include <cstdio>
#include <filesystem>
#include <mutex>
#include <thread>

// External headers
#include <dlfcn.h>
#include <unistd.h>

// fmtlog implementation
#define FMTLOG_HEADER_ONLY
#include "fmtlog-inl.h"

namespace fs = std::filesystem;

namespace logging {

// Internal state for managing fmtlog
namespace {
    std::optional<fs::path> current_log_file;
    FILE* log_fp = nullptr;
    bool use_colors = true;
    std::once_flag init_flag;
    std::unique_ptr<std::thread> polling_thread;
    std::atomic<bool> should_stop_polling{false};
}

//============================================================================
// region interface functions
//============================================================================

auto log_status(bool success) -> void {
    constexpr auto color_pass = "\033[1;32mPASS\033[0m"sv;
    constexpr auto color_fail = "\033[1;31mFAIL\033[0m"sv;
    auto color_status = success ? color_pass : color_fail;
    auto plain_status = success ? "PASS"sv : "FAIL"sv;

    if (use_colors && isatty(STDERR_FILENO)) {
        auto color_txt = fmt::format("Status: {}\n", color_status);
        fwrite(color_txt.data(), 1, color_txt.size(), stderr);
    } else {
        auto plain_txt = fmt::format("Status: {}\n", plain_status);
        fwrite(plain_txt.data(), 1, plain_txt.size(), stderr);
    }

    if (log_fp) {
        auto plain_txt = fmt::format("Status: {}\n", plain_status);
        fwrite(plain_txt.data(), 1, plain_txt.size(), log_fp);
        fflush(log_fp);
    }
    fflush(stderr);
    fmtlog::poll(true);
}

auto log_raw(string_view msg) -> void {
    fwrite(msg.data(), 1, msg.size(), stderr);
    fwrite("\n", 1, 1, stderr);
    fflush(stderr);

    if (log_fp) {
        fwrite(msg.data(), 1, msg.size(), log_fp);
        fwrite("\n", 1, 1, log_fp);
        fflush(log_fp);
    }
}

auto set_level(string_view level_name) -> void {
    level_enum level{};
    if (auto it = name_to_level.find(level_name); it != name_to_level.end()) {
        level = it->second;
    } else {
        throw AnerisError("invalid logging level {}", level_name);
    }
    fmtlog::setLogLevel(to_fmtlog_level(level));
}

auto init_logging(
    optional<string_view> fmt,
    const optional<fs::path>& log_file,
    optional<string_view> level_name,
    bool color,
    bool timestamp
) -> void {
    auto level = level_enum::info;
    if (level_name) {
        if (auto it = name_to_level.find(*level_name); it != name_to_level.end()) {
            level = it->second;
        } else {
            throw AnerisError("invalid logging level {}", *level_name);
        }
    }

    std::call_once(init_flag, [&]() {
        // Initialize fmtlog
        fmtlogWrapper<>::impl.init();

        use_colors = color;

        // Set up file logging if requested
        if (log_file) {
            current_log_file = *log_file;
            // Open file for appending
            log_fp = fopen(log_file->c_str(), "a");
            if (log_fp) {
                fmtlog::setLogFile(log_fp, false);  // We manage the FILE*
            }
        } else {
            // Log to stderr by default
            fmtlog::setLogFile(stderr, false);
        }

        // Start polling thread to collect and write logs
        fmtlog::startPollingThread(1000000);  // Poll every 1ms
    });

    fmtlog::setLogLevel(to_fmtlog_level(level));
}

auto get_log_file() -> optional<fs::path> {
    return current_log_file;
}

// endregion

}  // namespace logging
