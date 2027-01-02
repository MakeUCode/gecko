#include "gecko/reporter.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <io.h>
#include <windows.h>
#else
#include <sys/ioctl.h>
#include <unistd.h>
#endif

namespace gecko {

namespace {

#ifdef _WIN32
struct ConsoleColorGuard {
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    WORD original_attrs = 0;
    bool valid = false;

    ConsoleColorGuard() {
        if (out != INVALID_HANDLE_VALUE && out != nullptr) {
            DWORD mode = 0;
            if (GetConsoleMode(out, &mode)) {
                SetConsoleMode(out, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
            }
            CONSOLE_SCREEN_BUFFER_INFO info{};
            if (GetConsoleScreenBufferInfo(out, &info)) {
                original_attrs = info.wAttributes;
                valid = true;
            }
        }
        SetConsoleOutputCP(CP_UTF8);
    }

    void set(WORD attrs) const {
        if (valid) {
            SetConsoleTextAttribute(out, attrs);
        }
    }

    void restore() const {
        if (valid) {
            SetConsoleTextAttribute(out, original_attrs);
        }
    }

    ~ConsoleColorGuard() {
        restore();
    }
};
#endif

bool should_use_color() {
    if (std::getenv("NO_COLOR") != nullptr) {
        return false;
    }
#ifdef _WIN32
    return _isatty(_fileno(stdout)) != 0;
#else
    return isatty(STDOUT_FILENO) != 0;
#endif
}

std::string make_bar(double value, double max_value, bool use_color, int width = 24) {
    if (max_value <= 0.0 || value <= 0.0) {
        return std::string(static_cast<std::size_t>(width), '.');
    }
    int filled = static_cast<int>((value / max_value) * static_cast<double>(width) + 0.5);
    filled = std::clamp(filled, 1, width);
    const std::string solid(static_cast<std::size_t>(filled), '#');
    const std::string empty(static_cast<std::size_t>(width - filled), '.');
    if (!use_color) {
        return solid + empty;
    }
    return "\033[92m" + solid + "\033[90m" + empty + "\033[0m";
}

// Progress text contains only ASCII, single-cell glyphs and ANSI SGR sequences.
std::size_t progress_columns(const std::string& text) {
    std::size_t width = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\033' && i + 1 < text.size() && text[i + 1] == '[') {
            const auto end = text.find('m', i + 2);
            if (end != std::string::npos) {
                i = end;
                continue;
            }
        }
        if ((static_cast<unsigned char>(text[i]) & 0xc0U) != 0x80U) {
            ++width;
        }
    }
    return width;
}

} // namespace

struct Rgb {
    int r;
    int g;
    int b;
    bool operator==(const Rgb& o) const = default;
};

constexpr int kW = 46;
constexpr int kH = 24;

constexpr Rgb kBody{111, 191, 92};
constexpr Rgb kBelly{190, 226, 128};
constexpr Rgb kSpot{255, 170, 52};
constexpr Rgb kOutline{30, 98, 42};
constexpr Rgb kIris{255, 204, 64};
constexpr Rgb kPupil{18, 18, 18};
constexpr Rgb kGlint{255, 255, 255};
constexpr Rgb kPad{226, 244, 206};
constexpr Rgb kTongue{235, 84, 96};

bool in_ellipse(double x, double y, double cx, double cy, double rx, double ry) {
    const double dx = (x - cx) / rx;
    const double dy = (y - cy) / ry;
    return dx * dx + dy * dy <= 1.0;
}

bool in_circle(double x, double y, double cx, double cy, double r) {
    const double dx = x - cx;
    const double dy = y - cy;
    return dx * dx + dy * dy <= r * r;
}

bool in_segment(double x, double y, double x1, double y1, double x2, double y2, double r) {
    const double dx = x2 - x1;
    const double dy = y2 - y1;
    const double len_sq = dx * dx + dy * dy;
    const double t = std::clamp(((x - x1) * dx + (y - y1) * dy) / len_sq, 0.0, 1.0);
    const double px = x - (x1 + t * dx);
    const double py = y - (y1 + t * dy);
    return px * px + py * py <= r * r;
}

enum class SolidKind { None, Head, Body };

SolidKind solid_at(double x, double y) {
    if (in_ellipse(x, y, 34.0, 9.5, 6.2, 5.4)) {
        return SolidKind::Head;
    }
    if (in_ellipse(x, y, 21.0, 12.5, 11.5, 5.8)) {
        return SolidKind::Body;
    }
    constexpr double kPi = 3.14159265358979323846;
    for (int i = 0; i <= 40; ++i) {
        const double t = static_cast<double>(i) / 40.0;
        const double tx = 13.0 - 10.0 * t;
        const double ty = 14.0 - 4.0 * std::sin(kPi * t) - 10.0 * t;
        const double r = 2.2 - 1.5 * t;
        if (in_circle(x, y, tx, ty, r)) {
            return SolidKind::Body;
        }
    }
    if (in_segment(x, y, 28.0, 16.0, 30.0, 21.0, 1.5)) {
        return SolidKind::Body;
    }
    if (in_segment(x, y, 14.0, 16.0, 11.0, 21.0, 1.5)) {
        return SolidKind::Body;
    }
    return SolidKind::None;
}

std::optional<Rgb> colour_at(double x, double y) {
    if (in_circle(x, y, 36.6, 8.4, 1.1)) {
        return kPupil;
    }
    if (in_circle(x, y, 35.0, 8.2, 2.3) && !in_circle(x, y, 36.6, 8.4, 1.1)) {
        return kIris;
    }
    if (in_circle(x, y, 35.4, 7.4, 0.45)) {
        return kGlint;
    }
    if (in_segment(x, y, 38.6, 13.0, 41.8, 13.0, 0.55)) {
        return kTongue;
    }
    if (in_circle(x, y, 30.2, 21.2, 1.4) || in_circle(x, y, 9.4, 21.2, 1.4)) {
        return kPad;
    }
    struct Spot { double x, y, r; };
    constexpr std::array<Spot, 6> kSpots{{
        {17.0, 9.0, 1.2}, {22.0, 7.8, 1.1}, {26.0, 10.5, 1.0},
        {14.0, 12.2, 1.0}, {20.0, 14.5, 0.8}, {9.5, 9.8, 0.9}
    }};
    for (const auto& s : kSpots) {
        if (in_circle(x, y, s.x, s.y, s.r)) {
            return kSpot;
        }
    }
    const SolidKind kind = solid_at(x, y);
    if (kind == SolidKind::None) {
        return std::nullopt;
    }
    if (kind == SolidKind::Body && in_ellipse(x, y, 21.0, 16.3, 9.5, 1.7)) {
        return kBelly;
    }
    return kBody;
}

std::string paint_cell(const std::optional<Rgb>& top, const std::optional<Rgb>& bottom, bool use_color) {
    if (!use_color) {
        return (top.has_value() || bottom.has_value()) ? "#" : " ";
    }
    if (!top.has_value() && !bottom.has_value()) {
        return " ";
    }
    if (!top.has_value()) {
        return "\033[38;2;" + std::to_string(bottom->r) + ";" + std::to_string(bottom->g) + ";" +
               std::to_string(bottom->b) + "m\xE2\x96\x84\033[0m";
    }
    if (!bottom.has_value()) {
        return "\033[38;2;" + std::to_string(top->r) + ";" + std::to_string(top->g) + ";" +
               std::to_string(top->b) + "m\xE2\x96\x80\033[0m";
    }
    return "\033[38;2;" + std::to_string(top->r) + ";" + std::to_string(top->g) + ";" +
           std::to_string(top->b) + "m\033[48;2;" + std::to_string(bottom->r) + ";" +
           std::to_string(bottom->g) + ";" + std::to_string(bottom->b) + "m\xE2\x96\x80\033[0m";
}

void print_banner() {
    const bool use_color = should_use_color();
#ifdef _WIN32
    std::optional<ConsoleColorGuard> console;
    if (use_color) {
        console.emplace();
    }
#endif

    std::vector<std::vector<std::optional<Rgb>>> grid(
        kH, std::vector<std::optional<Rgb>>(kW, std::nullopt));
    for (int y = 0; y < kH; ++y) {
        for (int x = 0; x < kW; ++x) {
            grid[y][x] = colour_at(static_cast<double>(x), static_cast<double>(y));
        }
    }

    for (int y = 0; y < kH; ++y) {
        for (int x = 0; x < kW; ++x) {
            if (!grid[y][x].has_value() || solid_at(x, y) == SolidKind::None) {
                continue;
            }
            constexpr std::array<std::pair<int, int>, 4> kDirs{{{1, 0}, {-1, 0}, {0, 1}, {0, -1}}};
            for (const auto& [dx, dy] : kDirs) {
                const int nx = x + dx;
                const int ny = y + dy;
                if (nx < 0 || nx >= kW || ny < 0 || ny >= kH || !grid[ny][nx].has_value()) {
                    const Rgb c = *grid[y][x];
                    if (c != kPupil && c != kIris && c != kGlint && c != kTongue) {
                        grid[y][x] = kOutline;
                    }
                    break;
                }
            }
        }
    }

    std::cout << '\n';
    for (int y = 0; y < kH; y += 2) {
        for (int x = 0; x < kW; ++x) {
            std::cout << paint_cell(grid[y][x], grid[y + 1][x], use_color);
        }
        if (y == 10) {
            std::cout << "  " << (use_color ? "\033[1;38;2;111;191;92m" : "")
                      << "G E C K O   v0.1.0" << (use_color ? "\033[0m" : "");
        } else if (y == 12) {
            std::cout << "  " << (use_color ? "\033[38;2;190;226;128m" : "")
                      << "Measure what happens when your API gets busy." << (use_color ? "\033[0m" : "");
        }
        std::cout << '\n';
    }
    std::cout << '\n';
}

CursorHideGuard::CursorHideGuard(bool enabled) : enabled_(enabled) {
    if (enabled_) {
        std::cout << "\033[?25l" << std::flush;
    }
}

CursorHideGuard::~CursorHideGuard() {
    if (enabled_) {
        std::cout << "\033[?25h" << std::flush;
    }
}

bool should_render_live_progress(bool quiet) {
    return !quiet && should_use_color();
}

int terminal_columns() {
#ifdef _WIN32
    CONSOLE_SCREEN_BUFFER_INFO info{};
    const HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (out != nullptr && out != INVALID_HANDLE_VALUE && GetConsoleScreenBufferInfo(out, &info)) {
        const int cols = info.srWindow.Right - info.srWindow.Left + 1;
        if (cols > 0) {
            return cols;
        }
    }
#else
    winsize size{};
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0 && size.ws_col > 0) {
        return size.ws_col;
    }
#endif
    return 80;
}

std::string format_latency_sparkline(std::span<const long long> samples, bool unicode) {
    constexpr std::array<const char*, 8> blocks{{"\xE2\x96\x81", "\xE2\x96\x82", "\xE2\x96\x83", "\xE2\x96\x84",
                                                 "\xE2\x96\x85", "\xE2\x96\x86", "\xE2\x96\x87", "\xE2\x96\x88"}};
    if (samples.empty()) {
        return {};
    }
    const long long maximum = std::max(1LL, *std::max_element(samples.begin(), samples.end()));
    std::string result;
    for (const long long sample : samples) {
        const auto level = static_cast<std::size_t>(std::clamp(
            std::round(7.0 * static_cast<double>(sample) / maximum), 0.0, 7.0));
        if (unicode) {
            result += blocks[level];
        } else {
            result += static_cast<char>('1' + level);
        }
    }
    return result;
}

void prepare_live_terminal() {
#ifdef _WIN32
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (out != INVALID_HANDLE_VALUE && out != nullptr) {
        DWORD mode = 0;
        if (GetConsoleMode(out, &mode)) {
            SetConsoleMode(out, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
        }
    }
    SetConsoleOutputCP(CP_UTF8);
#endif
}

std::string format_progress_line(int completed,
                                 int total,
                                 int errors,
                                 double elapsed_sec,
                                 std::size_t tick,
                                 bool use_color,
                                 int duration_seconds,
                                 int in_flight,
                                 int concurrency,
                                 std::span<const long long> latency_samples,
                                 int columns) {
    constexpr std::array<const char*, 10> kSpinner{{
        "\xE2\xA0\x8B", "\xE2\xA0\x99", "\xE2\xA0\xB9", "\xE2\xA0\xB8", "\xE2\xA0\xBC",
        "\xE2\xA0\xB4", "\xE2\xA0\xA6", "\xE2\xA0\xA7", "\xE2\xA0\x87", "\xE2\xA0\x8F"
    }};

    const bool timed_mode = duration_seconds > 0;
    const int safe_total = std::max(1, total);
    const int clamped_completed = timed_mode ? std::max(0, completed) : std::clamp(completed, 0, safe_total);
    const double target_sec = static_cast<double>(std::max(1, duration_seconds));
    const double ratio = timed_mode ? std::clamp(elapsed_sec / target_sec, 0.0, 1.0)
                                    : static_cast<double>(clamped_completed) / static_cast<double>(safe_total);
    const double pct = ratio * 100.0;
    const double rps = (elapsed_sec > 0.0) ? (static_cast<double>(clamped_completed) / elapsed_sec) : 0.0;

    const auto render_full = [&](int bar_width, bool show_eta, bool show_active, std::span<const long long> shown_samples) {
        const int filled = std::clamp(static_cast<int>(std::round(ratio * bar_width)), 0, bar_width);

        std::ostringstream oss;
        oss << std::fixed << std::setprecision(1);

        if (use_color) {
            oss << "\033[38;2;111;191;92m" << kSpinner[tick % kSpinner.size()] << "\033[0m ";
            oss << "\033[38;5;242m[\033[0m";
            for (int i = 0; i < bar_width; ++i) {
                if (i < filled) {
                    const int g = 191 + (i * 55) / std::max(1, bar_width - 1);
                    const int r = 111 - (i * 50) / std::max(1, bar_width - 1);
                    oss << "\033[38;2;" << r << ";" << g << ";92m\xE2\x96\x88";
                } else {
                    oss << "\033[38;5;239m\xE2\x96\x91";
                }
            }
            oss << "\033[0m\033[38;5;242m]\033[0m ";
            oss << "\033[1;38;2;190;226;128m" << std::setw(5) << pct << "%\033[0m ";
            if (timed_mode) {
                oss << elapsed_sec << "s/" << target_sec << "s (" << clamped_completed << " req) ";
            } else {
                oss << clamped_completed << "/" << safe_total << " req ";
            }
            oss << "\033[38;5;240m\xE2\x94\x82\033[0m ";
            oss << "\033[38;2;111;191;92m" << rps << " req/s\033[0m ";
            oss << "\033[38;5;240m\xE2\x94\x82\033[0m ";
            if (errors == 0) {
                oss << "\033[38;2;111;191;92m0 err\033[0m";
            } else {
                oss << "\033[91m" << errors << " err\033[0m";
            }
            if (timed_mode) {
                const double remaining = std::max(0.0, target_sec - elapsed_sec);
                if (show_eta && remaining > 0.0) {
                    oss << " \033[38;5;240m\xE2\x94\x82\033[0m \033[38;5;246mrem " << remaining << "s\033[0m";
                }
            } else {
                oss << " \033[38;5;240m\xE2\x94\x82\033[0m \033[38;5;246m" << elapsed_sec << "s";
                if (show_eta && clamped_completed > 0 && clamped_completed < safe_total && rps > 0.0) {
                    const double eta = static_cast<double>(safe_total - clamped_completed) / rps;
                    oss << " (eta " << eta << "s)";
                }
                oss << "\033[0m";
            }
        } else {
            oss << "[" << std::string(static_cast<std::size_t>(filled), '#')
                << std::string(static_cast<std::size_t>(bar_width - filled), '.') << "] "
                << std::setw(5) << pct << "% ";
            if (timed_mode) {
                oss << elapsed_sec << "s/" << target_sec << "s (" << clamped_completed << " req) | ";
            } else {
                oss << clamped_completed << "/" << safe_total << " req | ";
            }
            oss << rps << " req/s | " << errors << " err";
            if (timed_mode) {
                if (show_eta) {
                    oss << " | rem " << std::max(0.0, target_sec - elapsed_sec) << "s";
                }
            } else {
                oss << " | " << elapsed_sec << "s";
                if (show_eta && clamped_completed > 0 && clamped_completed < safe_total && rps > 0.0) {
                    const double eta = static_cast<double>(safe_total - clamped_completed) / rps;
                    oss << " (eta " << eta << "s)";
                }
            }
        }

        if (show_active && concurrency > 0) {
            oss << " | " << std::clamp(in_flight, 0, concurrency) << "/" << concurrency << " active";
        }
        if (!shown_samples.empty()) {
            oss << " | latency " << format_latency_sparkline(shown_samples, use_color);
        }
        return oss.str();
    };

    auto full = render_full(24, true, true, latency_samples);
    if (columns <= 0) {
        return full;
    }

    // Leave the final terminal cell unused so a write cannot trigger auto-wrap.
    const auto available = static_cast<std::size_t>(std::max(0, columns - 1));
    if (progress_columns(full) <= available) {
        return full;
    }
    // Preserve the colored bar and sampled latency whenever possible. Shorten
    // the bar first, then drop optional trailing information before falling back.
    for (const int bar_width : {12, 8}) {
        full = render_full(bar_width, true, true, latency_samples);
        if (progress_columns(full) <= available) {
            return full;
        }
    }
    for (const bool show_active : {true, false}) {
        full = render_full(8, false, show_active, latency_samples);
        if (progress_columns(full) <= available) {
            return full;
        }
    }
    // Shorten the displayed history on narrow terminals before hiding it.
    for (const std::size_t count : {6U, 3U, 0U}) {
        full = render_full(8, false, false, latency_samples.last(std::min(count, latency_samples.size())));
        if (progress_columns(full) <= available) {
            return full;
        }
    }

    std::ostringstream compact;
    compact << std::fixed << std::setprecision(0) << pct << "% ";
    if (timed_mode) {
        compact << elapsed_sec << "s/" << target_sec << "s " << clamped_completed << " req ";
    } else {
        compact << clamped_completed << "/" << safe_total << " ";
    }
    compact << rps << " req/s " << errors << " err";
    if (concurrency > 0) {
        compact << " " << std::clamp(in_flight, 0, concurrency) << "/" << concurrency << " active";
    }
    auto compact_text = compact.str();
    if (compact_text.size() <= available) {
        if (!latency_samples.empty()) {
            const auto with_latency = compact_text + " | latency " + format_latency_sparkline(latency_samples, use_color);
            if (progress_columns(with_latency) <= available) {
                return with_latency;
            }
        }
        return compact_text;
    }

    // Narrow terminals still get a bounded ASCII progress indicator.
    std::ostringstream minimal;
    minimal << std::fixed << std::setprecision(0) << pct << "% ";
    if (timed_mode) {
        minimal << elapsed_sec << "s/" << target_sec << "s " << clamped_completed << " req";
    } else {
        minimal << clamped_completed << "/" << safe_total;
    }
    return minimal.str().substr(0, available);
}

void clear_progress_line() {
    std::cout << "\r\033[2K" << std::flush;
}

void print_report(const Config& config, const Metrics& metrics) {
    const bool use_color = should_use_color();
#ifdef _WIN32
    std::optional<ConsoleColorGuard> console;
    if (use_color) {
        console.emplace();
    }
#endif
    print_banner();

    const char* green  = use_color ? "\033[92m" : "";
    const char* yellow = use_color ? "\033[93m" : "";
    const char* red    = use_color ? "\033[91m" : "";
    const char* cyan   = use_color ? "\033[96m" : "";
    const char* bold   = use_color ? "\033[1m" : "";
    const char* reset  = use_color ? "\033[0m" : "";

    std::cout << std::fixed << std::setprecision(2);
    std::cout << bold << "=== Load Test Configuration ===" << reset << '\n'
              << "  Target URL:      " << cyan << config.url << reset << '\n'
              << "  HTTP Method:     " << config.method << '\n';
    if (config.duration_seconds > 0) {
        std::cout << "  Target Duration: " << config.duration_seconds << " s\n";
    } else {
        std::cout << "  Total Requests:  " << config.requests << '\n';
    }
    std::cout << "  Concurrency:     " << config.concurrency << '\n'
              << "  Timeout:         " << config.timeout_seconds << " s\n";
    if (config.follow_redirects) {
        std::cout << "  Follow Redirects: yes (max 10)\n";
    }
    std::cout << '\n';

    const char* err_color = (metrics.failed_requests == 0) ? green : red;

    std::cout << bold << "=== Execution Summary ===" << reset << '\n';
    if (config.duration_seconds > 0) {
        std::cout << "  Total Requests:  " << metrics.total_requests << '\n';
    }
    std::cout << "  Total Duration:  " << metrics.total_duration_sec << " s\n"
              << "  Throughput:      " << green << metrics.requests_per_sec << " req/s" << reset << '\n'
              << "  Successful:      " << green << metrics.successful_requests << reset << '\n'
              << "  Failed:          " << err_color << metrics.failed_requests << reset
              << " (transport: " << metrics.transport_errors
              << ", HTTP >=400: " << metrics.http_errors << ")\n"
              << "  Error Rate:      " << err_color << metrics.error_rate_percent << " %" << reset << "\n";

    if (metrics.transport_errors > 0 && !metrics.sample_error.empty()) {
        std::cout << "  Sample Error:    " << red << metrics.sample_error << reset << "\n";
    }
    std::cout << "\n";

    if (config.follow_redirects) {
        const std::string& final_url =
            metrics.sample_effective_url.empty() ? config.url : metrics.sample_effective_url;
        std::cout << bold << "=== Redirect Information ===" << reset << '\n'
                  << "  Original URL:    " << config.url << '\n'
                  << "  Final URL:       " << cyan << final_url << reset << '\n'
                  << "  Redirects:       " << metrics.max_redirects
                  << " (total hops: " << metrics.total_redirects << ")\n";
        if (metrics.sample_final_status > 0) {
            std::cout << "  Final Status:    " << metrics.sample_final_status << '\n';
        }
        std::cout << '\n';
    }

    const double max_lat = metrics.max_latency_ms;
    std::cout << bold << "=== Latency Distribution (ms) ===" << reset << '\n'
              << "  Min:          " << std::setw(8) << metrics.min_latency_ms << " ms  [" << make_bar(metrics.min_latency_ms, max_lat, use_color) << "]\n"
              << "  Avg:          " << std::setw(8) << metrics.avg_latency_ms << " ms  [" << make_bar(metrics.avg_latency_ms, max_lat, use_color) << "]\n"
              << "  P50 (Median): " << std::setw(8) << metrics.p50_latency_ms << " ms  [" << make_bar(metrics.p50_latency_ms, max_lat, use_color) << "]\n"
              << "  P95:          " << std::setw(8) << metrics.p95_latency_ms << " ms  [" << make_bar(metrics.p95_latency_ms, max_lat, use_color) << "]\n"
              << "  P99:          " << std::setw(8) << metrics.p99_latency_ms << " ms  [" << make_bar(metrics.p99_latency_ms, max_lat, use_color) << "]\n"
              << "  Max:          " << std::setw(8) << metrics.max_latency_ms << " ms  [" << make_bar(metrics.max_latency_ms, max_lat, use_color) << "]\n\n";

    if (!metrics.status_counts.empty()) {
        std::cout << bold << "=== HTTP Status Codes ===" << reset << '\n';
        for (const auto& [code, count] : metrics.status_counts) {
            const char* status_color = (code >= 200 && code < 300) ? green
                                     : (code >= 300 && code < 400) ? yellow
                                                                   : red;
            std::cout << "  [" << status_color << code << reset << "]            " << count << " responses\n";
        }
        std::cout << '\n';
    }
}

bool print_auto_verdict(const Metrics& metrics) {
    const bool use_color = should_use_color();
#ifdef _WIN32
    std::optional<ConsoleColorGuard> console;
    if (use_color) {
        console.emplace();
    }
#endif
    const bool zero_errors = (metrics.failed_requests == 0);
    const bool fast_p95 = (metrics.p95_latency_ms <= 1000.0);
    const bool passed = zero_errors && fast_p95;

    const char* green = use_color ? "\033[92m" : "";
    const char* red   = use_color ? "\033[91m" : "";
    const char* bold  = use_color ? "\033[1m" : "";
    const char* reset = use_color ? "\033[0m" : "";

    std::cout << bold << "=== Gecko Auto Check ===" << reset << '\n';
    std::cout << "  Error Rate == 0%:  " << (zero_errors ? green : red) << (zero_errors ? "PASS" : "FAIL") << reset << '\n';
    std::cout << "  P95 <= 1000 ms:    " << (fast_p95 ? green : red) << (fast_p95 ? "PASS" : "FAIL") << reset << '\n';
    std::cout << "  Overall Verdict:   " << (passed ? green : red) << (passed ? "[PASS]" : "[FAIL]") << reset << "\n\n";
    return passed;
}

} // namespace gecko
