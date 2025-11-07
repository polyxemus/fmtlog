// logging

#pragma once
// Project headers
#include "utils/containers.hpp"
#include "utils/format.hpp"

#include <fmt/compile.h>
#include <fmt/core.h>
#include <fmt/format.h>
#include <glaze/glaze.hpp>

// Standard headers
#include <array>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <variant>

// External headers
#include "fmtlog.h"

using std::optional;
using std::string;
using std::string_view;
using std::variant;
using namespace std::literals;
namespace fs = std::filesystem;

namespace logging {
    // Map our level enum to fmtlog's LogLevel
    enum class level_enum : uint8_t {
        trace = fmtlog::DBG,
        debug = fmtlog::DBG,
        info = fmtlog::INF,
        warn = fmtlog::WRN,
        err = fmtlog::ERR,
        critical = fmtlog::ERR,
        off = fmtlog::OFF
    };
} // namespace logging

template <>
struct glz::meta<logging::level_enum> {
    // clang-format off
    using T = logging::level_enum;
    using enum T;
    static constexpr string_view name = "level_enum";
    static constexpr auto value = enumerate(
        "TRACE", trace,
        "DEBUG", debug,
        "INFO", info,
        "WARNING", warn,
        "ERROR", err,
        "FATAL", critical,
        "OFF", off
    );
    // clang-format on
};


namespace logging {

template <typename... Args>
using format_string_t = fmt::format_string<Args...>;

static constexpr auto name_to_level = make_enum_name_map<level_enum>();
static constexpr auto default_pattern = "-%L- pds: %v"sv;
static constexpr auto asctime_pattern = "[%Y-%m-%d %H:%M:%S,%e] -%L- pds: %v"sv;

// Helper to convert level_enum to fmtlog::LogLevel
inline auto to_fmtlog_level(level_enum lvl) -> fmtlog::LogLevel {
    return static_cast<fmtlog::LogLevel>(lvl);
}

template <typename T>
inline auto trace(const T &msg) -> void {
    if constexpr (std::is_convertible_v<T, string_view>) {
        logd("{}", msg);
    } else {
        logd("{}", msg);
    }
}

template <typename T>
inline auto debug(const T &msg) -> void {
    if constexpr (std::is_convertible_v<T, string_view>) {
        logd("{}", msg);
    } else {
        logd("{}", msg);
    }
}

template <typename T>
inline auto info(const T &msg) -> void {
    if constexpr (std::is_convertible_v<T, string_view>) {
        logi("{}", msg);
    } else {
        logi("{}", msg);
    }
}

template <typename T>
inline auto warning(const T &msg) -> void {
    if constexpr (std::is_convertible_v<T, string_view>) {
        logw("{}", msg);
    } else {
        logw("{}", msg);
    }
}

template <typename T>
inline auto error(const T &msg) -> void {
    if constexpr (std::is_convertible_v<T, string_view>) {
        loge("{}", msg);
    } else {
        loge("{}", msg);
    }
}

template <typename T>
inline auto fatal(const T &msg) -> void {
    if constexpr (std::is_convertible_v<T, string_view>) {
        loge("{}", msg);
    } else {
        loge("{}", msg);
    }
}

template <typename... Args>
inline auto log(level_enum lvl, format_string_t<Args...> fmt, Args &&...args) -> void {
    auto fmtlog_level = to_fmtlog_level(lvl);
    switch (fmtlog_level) {
        case fmtlog::DBG:
            logd(fmt, std::forward<Args>(args)...);
            break;
        case fmtlog::INF:
            logi(fmt, std::forward<Args>(args)...);
            break;
        case fmtlog::WRN:
            logw(fmt, std::forward<Args>(args)...);
            break;
        case fmtlog::ERR:
            loge(fmt, std::forward<Args>(args)...);
            break;
        default:
            break;
    }
}

template <typename... Args>
requires(sizeof...(Args) > 0)
inline auto trace(format_string_t<Args...> fmt, Args &&...args) -> void {
    logd(fmt, std::forward<Args>(args)...);
}

template <typename... Args>
requires(sizeof...(Args) > 0)
inline auto debug(format_string_t<Args...> fmt, Args &&...args) -> void {
    logd(fmt, std::forward<Args>(args)...);
}

template <typename... Args>
requires(sizeof...(Args) > 0)
inline auto info(format_string_t<Args...> fmt, Args &&...args) -> void {
    logi(fmt, std::forward<Args>(args)...);
}

template <typename... Args>
requires(sizeof...(Args) > 0)
inline auto warning(format_string_t<Args...> fmt, Args &&...args) -> void {
    logw(fmt, std::forward<Args>(args)...);
}

template <typename... Args>
requires(sizeof...(Args) > 0)
inline auto error(format_string_t<Args...> fmt, Args &&...args) -> void {
    loge(fmt, std::forward<Args>(args)...);
}

template <typename... Args>
requires(sizeof...(Args) > 0)
inline auto fatal(format_string_t<Args...> fmt, Args &&...args) -> void {
    loge(fmt, std::forward<Args>(args)...);
}

auto log_status(bool success) -> void;

auto log_raw(string_view msg) -> void;

auto init_logging(
    optional<string_view> fmt = std::nullopt,
    const optional<fs::path>& log_file = std::nullopt,
    optional<string_view> level_name = std::nullopt,
    bool color = true,
    bool timestamp = false
) -> void;

auto get_log_file() -> optional<fs::path>;

auto set_level(string_view level_name) -> void;

inline auto set_level(level_enum lvl) -> void {
    fmtlog::setLogLevel(to_fmtlog_level(lvl));
}

inline auto flush() -> void {
    fmtlog::poll(true);
}

} // namespace logging
