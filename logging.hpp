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
#include <spdlog/details/console_globals.h>
#include <spdlog/details/file_helper.h>
#include <spdlog/pattern_formatter.h>
#include <spdlog/sinks/base_sink.h>
#include <spdlog/sinks/sink.h>
#include <spdlog/spdlog.h>

using std::optional;
using std::string;
using std::string_view;
using std::variant;
using namespace std::literals;
namespace fs = std::filesystem;

template <>
struct glz::meta<spdlog::level::level_enum> {
    // clang-format off
    using T = spdlog::level::level_enum;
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
    // clang-format off
};


namespace logging {

using spdlog::level::level_enum;
using spdlog::format_string_t;
using spdlog::default_logger_raw;

static constexpr auto name_to_level = make_enum_name_map<level_enum>();
static constexpr auto default_pattern = "-%L- pds: %v"sv;
static constexpr auto asctime_pattern = "[%Y-%m-%d %H:%M:%S,%e] -%L- pds: %v"sv;

template <typename T>
inline auto trace(const T &msg) -> void {
    if (auto logger = default_logger_raw()) {
        logger->trace(msg);
    }
}

template <typename T>
inline auto debug(const T &msg) -> void {
    if (auto logger = default_logger_raw()) {
        logger->debug(msg);
    }
}

template <typename T>
inline auto info(const T &msg) -> void {
    if (auto logger = default_logger_raw()) {
        logger->info(msg);
    }
}

template <typename T>
inline auto warning(const T &msg) -> void {
    if (auto logger = default_logger_raw()) {
        logger->warn(msg);
    }
}

template <typename T>
inline auto error(const T &msg) -> void {
    if (auto logger = default_logger_raw()) {
        logger->error(msg);
    }
}

template <typename T>
inline auto fatal(const T &msg) -> void {
    if (auto logger = default_logger_raw()) {
        logger->critical(msg);
    }
}

template <typename... Args>
inline auto log(level_enum lvl, format_string_t<Args...> fmt, Args &&...args) -> void {
    if (auto logger = default_logger_raw()) {
        logger->log(spdlog::source_loc{}, lvl, fmt, std::forward<Args>(args)...);
    }
}

template <typename... Args>
requires(sizeof...(Args) > 0)
inline auto trace(format_string_t<Args...> fmt, Args &&...args) -> void {
    if (auto logger = default_logger_raw()) {
        logger->trace(fmt, std::forward<Args>(args)...);
    }
}

template <typename... Args>
requires(sizeof...(Args) > 0)
inline auto debug(format_string_t<Args...> fmt, Args &&...args) -> void {
    if (auto logger = default_logger_raw()) {
        logger->debug(fmt, std::forward<Args>(args)...);
    }
}

template <typename... Args>
requires(sizeof...(Args) > 0)
inline auto info(format_string_t<Args...> fmt, Args &&...args) -> void {
    if (auto logger = default_logger_raw()) {
        logger->info(fmt, std::forward<Args>(args)...);
    }
}

template <typename... Args>
requires(sizeof...(Args) > 0)
inline auto warning(format_string_t<Args...> fmt, Args &&...args) -> void {
    if (auto logger = default_logger_raw()) {
        logger->warn(fmt, std::forward<Args>(args)...);
    }
}

template <typename... Args>
requires(sizeof...(Args) > 0)
inline auto error(format_string_t<Args...> fmt, Args &&...args) -> void {
    if (auto logger = default_logger_raw()) {
        logger->error(fmt, std::forward<Args>(args)...);
    }
}

template <typename... Args>
requires(sizeof...(Args) > 0)
inline auto fatal(format_string_t<Args...> fmt, Args &&...args) -> void {
    if (auto logger = default_logger_raw()) {
        logger->critical(fmt, std::forward<Args>(args)...);
    }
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
    spdlog::set_level(lvl);
}

inline auto flush() -> void {
    if (auto logger = default_logger_raw()) {
        logger->flush();
    }
}

struct console_sink_mt : spdlog::sinks::sink {
    using mutex_t = spdlog::details::console_mutex::mutex_t;
    explicit console_sink_mt(spdlog::color_mode mode = spdlog::color_mode::automatic);
    ~console_sink_mt() override = default;

    explicit console_sink_mt(const console_sink_mt &other) = delete;
    console_sink_mt(console_sink_mt &&other) = delete;

    console_sink_mt &operator=(const console_sink_mt &other) = delete;
    console_sink_mt &operator=(console_sink_mt &&other) = delete;

    auto log(const spdlog::details::log_msg &msg) -> void override;
    auto flush() -> void override;
    auto set_pattern(const std::string &pattern) -> void final;
    auto set_formatter(std::unique_ptr<spdlog::formatter> sink_formatter) -> void override;
    auto set_color_mode(spdlog::color_mode mode) -> void;
    auto should_do_colors() const -> bool {
        return should_do_colors_;
    }
    auto log_raw(string_view txt) -> void;

    // Formatting codes
    static constexpr auto reset = "\033[m"sv;
    static constexpr auto bold = "\033[1m"sv;
    static constexpr auto dark = "\033[2m"sv;
    static constexpr auto underline = "\033[4m"sv;
    static constexpr auto blink = "\033[5m"sv;
    static constexpr auto reverse = "\033[7m"sv;
    static constexpr auto concealed = "\033[8m"sv;
    static constexpr auto clear_line = "\033[K"sv;

    // Foreground colors
    static constexpr auto black = "\033[m"sv;
    static constexpr auto red = "\033[31m"sv;
    static constexpr auto green = "\033[32m"sv;
    static constexpr auto yellow = "\033[33m"sv;
    static constexpr auto blue = "\033[34m"sv;
    static constexpr auto magenta = "\033[35m"sv;
    static constexpr auto cyan = "\033[36m"sv;
    static constexpr auto white = "\033[37m"sv;

    // extended
    static constexpr auto dark_yello = "\033[142m"sv;

    // Bold colors
    static constexpr auto red_bold = "\033[1;31m"sv;
    static constexpr auto green_bold = "\033[1;32m"sv;
    static constexpr auto yellow_bold = "\033[1;33m"sv;
    static constexpr auto magenta_bold = "\033[1;35m"sv;
    static constexpr auto cyan_bold = "\033[1;36m"sv;

    static constexpr auto dark_yellow_bold = "\033[1;38;5;142m"sv;

private:
    FILE *target_file_;
    mutex_t &mutex_;
    bool should_do_colors_;
    std::unique_ptr<spdlog::formatter> formatter_;
    std::array<string, spdlog::level::n_levels> colors_;
    auto set_color_mode_(spdlog::color_mode mode) -> void;
    auto print_ccode_(const spdlog::string_view_t &color_code) const -> void;
    auto print_range_(const spdlog::memory_buf_t &formatted, size_t start, size_t end) const -> void;
    static auto to_string_(const spdlog::string_view_t &sv) -> string;
};


struct file_sink_mt : spdlog::sinks::base_sink<std::mutex> {
    explicit file_sink_mt(
        const spdlog::filename_t &filename,
        bool truncate = false,
        const spdlog::file_event_handlers &event_handlers = {}
    );
    auto filename() const -> const spdlog::filename_t &;
    auto truncate() -> void;
    auto log_raw(string_view txt) -> void;

protected:
    auto sink_it_(const spdlog::details::log_msg &msg) -> void override;
    auto flush_() -> void override;

private:
    spdlog::details::file_helper file_helper_;
};


auto term_num_colors() -> size_t;

} // namespace logging

// Explicit extern template declaration for spdlog's pre-compiled template
// Must be outside any namespace to match spdlog's namespace structure
namespace spdlog::sinks {
    extern template class base_sink<std::mutex>;
}
