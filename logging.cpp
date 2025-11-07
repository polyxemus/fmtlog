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

// External headers
#include <dlfcn.h>
#include <unistd.h>

#include <spdlog/sinks/null_sink.h>
#include <spdlog/sinks/rotating_file_sink.h>
#include <spdlog/sinks/stdout_sinks.h>

namespace fs = std::filesystem;

namespace logging {

//============================================================================
// region interface functions
//============================================================================

auto log_status(bool success) -> void {
    auto logger = spdlog::default_logger();
    if (!logger) {
        return;
    }
    constexpr auto color_pass = "\033[1;32mPASS\033[0m"sv;
    constexpr auto color_fail = "\033[1;31mFAIL\033[0m"sv;
    auto color_status = success ? color_pass : color_fail;
    auto plain_status = success ? "PASS"sv : "FAIL"sv;
    auto color_txt = fmt::format("Status: {}", color_status);
    auto plain_txt = fmt::format("Status: {}", plain_status);

    const auto& sinks = logger->sinks();
    for (const auto& sink : sinks) {
        spdlog::details::log_msg msg;
        msg.logger_name = logger->name();
        msg.level = spdlog::level::info;
        msg.time = spdlog::details::os::now();
        msg.payload = spdlog::string_view_t(plain_txt.data(), plain_txt.size());
        auto console_sink = std::dynamic_pointer_cast<console_sink_mt>(sink);
        if (console_sink) {
            if (console_sink->should_log(msg.level)) {
                if (console_sink->should_do_colors()) {
                    msg.payload =
                        spdlog::string_view_t(color_txt.data(), color_txt.size());
                }
                console_sink->log(msg);
            }
        } else {
            if (sink->should_log(msg.level)) {
                sink->log(msg);
            }
        }
    }
    logger->flush();
}

auto log_raw(string_view msg) -> void {
    auto logger = spdlog::default_logger();
    if (!logger) {
        return;
    }
    const auto& sinks = logger->sinks();
    for (const auto& sink : sinks) {
        if (auto console_sink = std::dynamic_pointer_cast<console_sink_mt>(sink)) {
            console_sink->log_raw(msg);
        } else if (auto file_sink = std::dynamic_pointer_cast<file_sink_mt>(sink)) {
            file_sink->log_raw(msg);
        }
    }
}

auto set_level(string_view level_name) -> void {
    level_enum level{};
    if (auto it = name_to_level.find(level_name); it != name_to_level.end()) {
        level = it->second;
    } else {
        throw AnerisError("invalid logging level {}", level_name);
    }
    spdlog::set_level(level);
}

auto init_logging(
    optional<string_view> fmt,
    const optional<fs::path>& log_file,
    optional<string_view> level_name,
    bool color,
    bool timestamp
) -> void {
    auto level = spdlog::level::info;
    if (level_name) {
        if (auto it = name_to_level.find(*level_name); it != name_to_level.end()) {
            level = it->second;
        } else {
            throw AnerisError("invalid logging level {}", *level_name);
        }
    }
    static std::once_flag flag;
    std::call_once(flag, [&]() {
        string_view pattern = [&]() {
            if (fmt) {
                return fmt.value();
            }
            if (timestamp) {
                return asctime_pattern;
            }
            return default_pattern;
        }();

        auto screen_sink = std::make_shared<console_sink_mt>();
        screen_sink->set_pattern(std::string(pattern));
        if (!color) {
            screen_sink->set_color_mode(spdlog::color_mode::never);
        }
        auto logger = std::make_shared<spdlog::logger>("pds", screen_sink);
        if (log_file) {
            auto file_sink = std::make_shared<file_sink_mt>(*log_file);
            file_sink->set_pattern(std::string(pattern));
            logger->sinks().push_back(file_sink);
        }
        spdlog::set_default_logger(logger);
    });

    spdlog::set_level(level);
}

auto get_log_file() -> optional<fs::path> {
    using namespace spdlog;
    auto logger = default_logger();
    if (!logger) {
        return {};
    }
    const auto& sinks = logger->sinks();
    for (const auto& sink : sinks) {
        auto file_sink = std::dynamic_pointer_cast<file_sink_mt>(sink);
        if (file_sink) {
            return fs::path{file_sink->filename()};
        }
    }
    return {};
}

// endregion

//============================================================================
// region console_sink_mt
//============================================================================

console_sink_mt::console_sink_mt(spdlog::color_mode mode)
    : target_file_(stderr),
      mutex_(spdlog::details::console_mutex::mutex()),
      formatter_(
          std::make_unique<spdlog::pattern_formatter>(std::string(default_pattern))
      ) {
    using namespace spdlog;
    set_color_mode_(mode);
    colors_.at(level::trace) = to_string_(cyan_bold);
    colors_.at(level::debug) = to_string_(green_bold);
    colors_.at(level::info) = to_string_(black);
    if (term_num_colors() > 8) {
        colors_.at(level::warn) = to_string_(dark_yellow_bold);
    } else {
        colors_.at(level::warn) = to_string_(yellow_bold);
    }
    colors_.at(level::err) = to_string_(red_bold);
    colors_.at(level::critical) = to_string_(magenta_bold);
}

auto console_sink_mt::set_color_mode_(spdlog::color_mode mode) -> void {
    using spdlog::color_mode;
    using namespace spdlog::details::os;
    switch (mode) {
        case color_mode::always:
            should_do_colors_ = true;
            return;
        case color_mode::automatic:
            should_do_colors_ = in_terminal(target_file_) && is_color_terminal();
            return;
        case color_mode::never:
            should_do_colors_ = false;
            return;
        default:
            should_do_colors_ = false;
    }
}

auto console_sink_mt::print_ccode_(const spdlog::string_view_t& color_code) const
    -> void {
    using namespace spdlog::details::os;
    fwrite_bytes(color_code.data(), color_code.size(), target_file_);
}

auto console_sink_mt::print_range_(
    const spdlog::memory_buf_t& formatted, size_t start, size_t end
) const -> void {
    using namespace spdlog::details::os;
    fwrite_bytes(formatted.data() + start, end - start, target_file_);
}

auto console_sink_mt::to_string_(const spdlog::string_view_t& sv) -> string {
    return {sv.data(), sv.size()};
}

auto console_sink_mt::flush() -> void {
    std::lock_guard<mutex_t> lock(mutex_);
    fflush(target_file_);
}

auto console_sink_mt::log(const spdlog::details::log_msg& msg) -> void {
    // Wrap the originally formatted message in color codes.
    // If color is not supported in the terminal, log as is instead.
    std::lock_guard<mutex_t> lock(mutex_);
    msg.color_range_start = 0;
    msg.color_range_end = 0;
    spdlog::memory_buf_t formatted;
    formatter_->format(msg, formatted);
    if (should_do_colors_) {
        print_ccode_(colors_.at(static_cast<size_t>(msg.level)));
        print_range_(formatted, 0, formatted.size());
        print_ccode_(reset);
    } else {
        print_range_(formatted, 0, formatted.size());
    }
    fflush(target_file_);
}

auto console_sink_mt::log_raw(const string_view txt) -> void {
    spdlog::memory_buf_t buf;
    buf.append(txt);
    buf.append("\n"sv);
    print_range_(buf, 0, buf.size());
    flush();
}

auto console_sink_mt::set_pattern(const std::string& pattern) -> void {
    std::lock_guard<mutex_t> lock(mutex_);
    formatter_ = std::make_unique<spdlog::pattern_formatter>(pattern);
}

auto console_sink_mt::set_formatter(std::unique_ptr<spdlog::formatter> sink_formatter)
    -> void {
    std::lock_guard<mutex_t> lock(mutex_);
    formatter_ = std::move(sink_formatter);
}

auto console_sink_mt::set_color_mode(spdlog::color_mode mode) -> void {
    std::lock_guard<mutex_t> lock(mutex_);
    set_color_mode_(mode);
}

// endregion

//============================================================================
// region file_sink_mt
//============================================================================

file_sink_mt::file_sink_mt(
    const spdlog::filename_t& filename,
    bool truncate,
    const spdlog::file_event_handlers& event_handlers
)
    : file_helper_{event_handlers} {
    file_helper_.open(filename, truncate);
}

auto file_sink_mt::filename() const -> const spdlog::filename_t& {
    return file_helper_.filename();
}

auto file_sink_mt::truncate() -> void {
    std::lock_guard lock(mutex_);
    file_helper_.reopen(true);
}

auto file_sink_mt::log_raw(const string_view txt) -> void {
    spdlog::memory_buf_t buf;
    buf.append(txt);
    buf.append("\n"sv);
    file_helper_.write(buf);
    flush();
}

auto file_sink_mt::sink_it_(const spdlog::details::log_msg& msg) -> void {
    spdlog::memory_buf_t formatted;
    formatter_->format(msg, formatted);
    file_helper_.write(formatted);
}

auto file_sink_mt::flush_() -> void {
    file_helper_.flush();
}

// endregion

//============================================================================
// region helper functions
//============================================================================

// try to see if the terminal supports more than 8 colors. I don't want to link
// to libncurses just for this, so this attempts to dynamically load it
auto term_num_colors() -> size_t {
    static size_t num_colors = 8;
    static std::once_flag flag;
    std::call_once(flag, [&]() {
        constexpr std::array libnames = {
            "libncurses.dylib",
            "libncurses.so",
        };
        struct DlCloser {
            void operator()(void* h) const {
                if (h) {
                    dlclose(h);
                }
            }
        };
        std::unique_ptr<void, DlCloser> lib{nullptr};
        for (const auto name : libnames) {
            if (void* h = dlopen(name, RTLD_LAZY | RTLD_LOCAL)) {
                lib.reset(h);
                break;
            }
        }
        if (!lib) {
            return;
        }

        using setupterm_fn = int (*)(const char* /*term*/, int /*fd*/, int* /*err*/);
        using tigetnum_fn = int (*)(const char* /*capname*/);

        auto setupterm = reinterpret_cast<setupterm_fn>(dlsym(lib.get(), "setupterm"));
        auto tigetnum = reinterpret_cast<tigetnum_fn>(dlsym(lib.get(), "tigetnum"));
        if (!setupterm || !tigetnum) {
            return;
        }
        int err = 0;
        if (setupterm(nullptr, STDERR_FILENO, &err) != 0 || err <= 0) {
            return;
        }
        if (int colors = tigetnum("colors"); colors > 0) {
            num_colors = numeric_cast<size_t>(colors);
        }
    });
    return num_colors;
}

// endregion

//
// std::string PDSLogger::finalize(
//     const std::string& tmp_path,
//     const std::string& cmd,
//     bool no_log_file,
//     const std::string& log_file,
//     bool log_append
// ) {
//     std::string logpath = tmp_path;
//
//     if (!log_file.empty()) {
//         // Copy log to specified file
//         get_logger()->info("log file: {}", log_file);
//
//         try {
//             if (log_append && fs::exists(log_file)) {
//                 // Append to existing file
//                 std::ifstream fin(tmp_path);
//                 std::ofstream fout(log_file, std::ios::app);
//
//                 std::string line;
//                 while (std::getline(fin, line)) {
//                     fout << line << "\n";
//                 }
//
//                 fs::remove(tmp_path);
//             } else {
//                 // Create directories if needed
//                 fs::create_directories(fs::path(log_file).parent_path());
//                 fs::rename(tmp_path, log_file);
//             }
//
//             logpath = log_file;
//         } catch (const std::exception& e) {
//             std::cerr << "Could not copy log file to " << log_file << ": " << e.what()
//             << std::endl;
//         }
//     } else if (no_log_file) {
//         // Remove temporary log file
//         try {
//             fs::remove(tmp_path);
//             logpath = "";
//         } catch (const std::exception& e) {
//             std::cerr << "Could not remove temporary log file: " << e.what() <<
//             std::endl;
//         }
//     } else {
//         // Create timestamped log file
//         auto now = std::chrono::system_clock::now();
//         auto now_t = std::chrono::system_clock::to_time_t(now);
//         auto now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
//             now.time_since_epoch()
//         ).count() % 1000;
//
//         std::tm* tm_now = std::localtime(&now_t);
//
//         char time_buf[32];
//         std::strftime(time_buf, sizeof(time_buf), "%d_%b_%y-%H_%M_%S", tm_now);
//
//         std::string timestamp = std::string(time_buf) + "-" + std::to_string(now_ms);
//         std::string prefix = "pds." + cmd;
//
//         std::string fname = prefix + "." + timestamp + ".log";
//         std::string lname = prefix + ".latest.log";
//
//         std::string dpath = fs::current_path().string();
//         logpath = fs::path(dpath) / fname;
//         std::string linkpath = fs::path(dpath) / lname;
//
//         try {
//             fs::create_directories(fs::path(logpath).parent_path());
//
//             if (log_append && fs::exists(linkpath) && fs::is_symlink(linkpath)) {
//                 // Append to latest log file
//                 std::string linkdest = fs::read_symlink(linkpath);
//                 logpath = fs::path(fs::path(linkpath).parent_path() / linkdest);
//                 logpath = fs::canonical(logpath);
//
//                 get_logger()->info("log file: {}", logpath);
//
//                 std::ifstream fin(tmp_path);
//                 std::ofstream fout(logpath, std::ios::app);
//
//                 std::string line;
//                 while (std::getline(fin, line)) {
//                     fout << line << "\n";
//                 }
//             } else {
//                 // Create new log file
//                 get_logger()->info("log file: {}", logpath);
//
//                 if (fs::exists(linkpath)) {
//                     fs::remove(linkpath);
//                 }
//
//                 fs::rename(tmp_path, logpath);
//                 fs::create_symlink(fname, linkpath);
//             }
//
//             // Clean up old log files
//             glob_t glob_result;
//             std::string pattern = dpath + "/" + prefix + ".*.log";
//
//             if (glob(pattern.c_str(), GLOB_TILDE, nullptr, &glob_result) == 0) {
//                 std::vector<std::pair<std::time_t, std::string>> date_files;
//
//                 for (size_t i = 0; i < glob_result.gl_pathc; ++i) {
//                     std::string file = glob_result.gl_pathv[i];
//
//                     // Skip the symlink
//                     if (file.find(".latest.log") != std::string::npos) {
//                         continue;
//                     }
//
//                     try {
//                         // Extract the timestamp
//                         std::string date_str = fs::path(file).stem().string();
//                         size_t last_dot_pos = date_str.find_last_of('.');
//                         if (last_dot_pos != std::string::npos) {
//                             date_str = date_str.substr(last_dot_pos + 1);
//
//                             // Convert to time
//                             struct std::tm tm_date = {};
//                             std::istringstream ss(date_str);
//                             ss >> std::get_time(&tm_date, "%d_%b_%y-%H_%M_%S");
//
//                             if (!ss.fail()) {
//                                 std::time_t time = std::mktime(&tm_date);
//                                 date_files.emplace_back(time, file);
//                             }
//                         }
//                     } catch (const std::exception&) {
//                         // Ignore errors in parsing
//                     }
//                 }
//
//                 // Sort by date
//                 std::sort(date_files.begin(), date_files.end());
//
//                 // Remove old files, keep the last 4
//                 if (date_files.size() > 4) {
//                     for (size_t i = 0; i < date_files.size() - 4; ++i) {
//                         fs::remove(date_files[i].second);
//                     }
//                 }
//
//                 globfree(&glob_result);
//             }
//         } catch (const std::exception& e) {
//             std::cerr << "Error handling log file: " << e.what() << std::endl;
//         }
//     }
//
//     // Set permissions if needed
//     if (!logpath.empty()) {
//         try {
//             fs::permissions(logpath, fs::perms::owner_read | fs::perms::owner_write |
//                                      fs::perms::group_read | fs::perms::others_read);
//         } catch (const std::exception&) {
//             // Ignore permission errors
//         }
//     }
//
//     return logpath;
// }
//

}  // namespace logging
