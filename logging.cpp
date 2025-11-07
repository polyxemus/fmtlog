// logging

// Project headers
#include "logging.hpp"

// Standard headers
#include <array>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <mutex>
#include <stdexcept>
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
    bool use_timestamp = false;
    std::once_flag init_flag;
    std::unique_ptr<std::thread> polling_thread;
    std::atomic<bool> should_stop_polling{false};

    // ANSI color codes matching original spdlog implementation
    constexpr auto reset = "\033[m"sv;
    constexpr auto cyan_bold = "\033[1;36m"sv;
    constexpr auto green_bold = "\033[1;32m"sv;
    constexpr auto black = "\033[m"sv;
    constexpr auto yellow_bold = "\033[1;33m"sv;
    constexpr auto dark_yellow_bold = "\033[1;38;5;142m"sv;
    constexpr auto red_bold = "\033[1;31m"sv;
    constexpr auto magenta_bold = "\033[1;35m"sv;

    auto get_level_color(fmtlog::LogLevel level) -> string_view {
        switch (level) {
            case fmtlog::DBG: return green_bold;
            case fmtlog::INF: return black;
            case fmtlog::WRN: return yellow_bold;
            case fmtlog::ERR: return red_bold;
            default: return black;
        }
    }

    auto get_level_string(fmtlog::LogLevel level) -> string_view {
        switch (level) {
            case fmtlog::DBG: return "D"sv;
            case fmtlog::INF: return "I"sv;
            case fmtlog::WRN: return "W"sv;
            case fmtlog::ERR: return "E"sv;
            default: return "?"sv;
        }
    }

    // Custom log callback to format messages exactly like spdlog did
    void log_callback(int64_t ns, fmtlog::LogLevel level, fmt::string_view location,
                     size_t basePos, fmt::string_view threadName, fmt::string_view msg,
                     size_t bodyPos, size_t logFilePos) {
        // Extract just the message body (after the header)
        fmt::string_view body = bodyPos < msg.size()
            ? fmt::string_view(msg.data() + bodyPos, msg.size() - bodyPos)
            : fmt::string_view();

        std::string formatted_msg;
        if (use_timestamp) {
            // Format: [%Y-%m-%d %H:%M:%S,%e] -%L- pds: %v
            auto time_ns = ns;
            auto time_s = time_ns / 1000000000;
            auto time_ms = (time_ns / 1000000) % 1000;
            std::time_t time_t_val = time_s;
            std::tm tm_val;
            localtime_r(&time_t_val, &tm_val);

            char time_buf[64];
            std::strftime(time_buf, sizeof(time_buf), "%Y-%m-%d %H:%M:%S", &tm_val);

            formatted_msg = fmt::format("[{},{:03d}] -{}- pds: {}",
                                       time_buf, time_ms,
                                       get_level_string(level), body);
        } else {
            // Format: -%L- pds: %v
            formatted_msg = fmt::format("-{}- pds: {}", get_level_string(level), body);
        }

        // Write to stderr with color if terminal
        if (use_colors && isatty(STDERR_FILENO)) {
            auto color = get_level_color(level);
            auto colored = fmt::format("{}{}{}\n", color, formatted_msg, reset);
            fwrite(colored.data(), 1, colored.size(), stderr);
        } else {
            auto plain = fmt::format("{}\n", formatted_msg);
            fwrite(plain.data(), 1, plain.size(), stderr);
        }

        // Write plain text to file
        if (log_fp) {
            auto plain = fmt::format("{}\n", formatted_msg);
            fwrite(plain.data(), 1, plain.size(), log_fp);
        }
    }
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
        throw std::runtime_error(fmt::format("invalid logging level {}", level_name));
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
            throw std::runtime_error(fmt::format("invalid logging level {}", *level_name));
        }
    }

    std::call_once(init_flag, [&]() {
        // Initialize fmtlog
        fmtlogWrapper<>::impl.init();

        use_colors = color;
        use_timestamp = timestamp;

        // Set up file logging if requested
        if (log_file) {
            current_log_file = *log_file;
            // Open file for appending
            log_fp = fopen(log_file->c_str(), "a");
        }

        // Disable fmtlog's built-in file output - we handle it in the callback
        fmtlog::setLogFile(static_cast<FILE*>(nullptr), false);

        // Set empty header pattern - we do all formatting in callback
        fmtlog::setHeaderPattern("");

        // Register our custom callback for all log levels
        fmtlog::setLogCB(log_callback, fmtlog::DBG);

        // Start polling thread to collect and write logs
        fmtlog::startPollingThread(1000000);  // Poll every 1ms
    });

    fmtlog::setLogLevel(to_fmtlog_level(level));
}

auto get_log_file() -> optional<fs::path> {
    return current_log_file;
}

auto flush() -> void {
    // Poll fmtlog to process all pending messages
    fmtlog::poll(true);
    // Flush our file handles
    fflush(stderr);
    if (log_fp) {
        fflush(log_fp);
    }
}

// endregion

}  // namespace logging
