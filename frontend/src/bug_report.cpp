// "Report a bug" on the PC (bug_report.hpp).
#include "bug_report.hpp"

#include <SDL3/SDL.h>

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iterator>
#include <sstream>

#include "cpu_info.hpp"
#include "log_file.hpp"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sys/utsname.h>
#endif

#ifndef PH_BUILD_LABEL
#define PH_BUILD_LABEL "(unknown version)"
#endif
#ifndef PH_REPORT_GAME
#define PH_REPORT_GAME "Phantom Hourglass Recomp"
#endif
#ifndef PH_REPORT_REPO
#define PH_REPORT_REPO "dguillot-gh/phantom-hourglass-recomp"
#endif

namespace fs = std::filesystem;

namespace ph {
namespace {

std::string read_text(const fs::path& p, size_t max_bytes) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return {};
    std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (s.size() > max_bytes) s = "[...]\n" + s.substr(s.size() - max_bytes);
    return s;
}

std::string os_name() {
#ifdef _WIN32
    // (GetVersionEx says 8 to a program without a manifest; ntdll's RtlGetVersion tells the truth)
    struct Ver {
        ULONG size, major, minor, build, platform;
        WCHAR sp[128];
    } v{sizeof(Ver), 0, 0, 0, 0, {}};
    if (HMODULE nt = GetModuleHandleW(L"ntdll.dll"))
        if (auto get = reinterpret_cast<LONG(WINAPI*)(Ver*)>(reinterpret_cast<void*>(GetProcAddress(nt, "RtlGetVersion"))))
            get(&v);
    char text[96];
    std::snprintf(text, sizeof text, "Windows %lu.%lu build %lu", v.major, v.minor, v.build);
    return text;
#else
    utsname u{};
    if (uname(&u) != 0) return SDL_GetPlatform();
    return std::string(u.sysname) + " " + u.release + " " + u.machine;
#endif
}

// The player's home folder in the text, as ~ (their user name is in it).
std::string scrub(std::string s) {
#ifdef _WIN32
    const char* home = std::getenv("USERPROFILE");
#else
    const char* home = std::getenv("HOME");
#endif
    if (!home || std::strlen(home) < 4) return s;
    for (const std::string& h : {std::string(home), fs::path(home).generic_string()})
        for (size_t at = s.find(h); at != std::string::npos; at = s.find(h, at + 1)) s.replace(at, h.size(), "~");
    return s;
}

std::string first_line(const std::string& s) { return s.substr(0, s.find_first_of("\r\n")); }

std::string url_encode(const std::string& s) {
    std::string out;
    for (unsigned char c : s) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out += char(c);
        } else {
            char hex[4];
            std::snprintf(hex, sizeof hex, "%%%02X", c);
            out += hex;
        }
    }
    return out;
}

std::string now_text(const char* format) {
    const std::time_t now = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &now);
#else
    localtime_r(&now, &tm);
#endif
    char text[40];
    std::strftime(text, sizeof text, format, &tm);
    return text;
}

void section(std::ostringstream& out, const std::string& name, const std::string& text) {
    out << "\n==== " << name << " ====\n" << (text.empty() ? "(none)\n" : text);
    if (!text.empty() && text.back() != '\n') out << '\n';
}

}  // namespace

fs::path write_bug_report(const BugReportInfo& info, std::string& error) {
    std::error_code ec;
    const fs::path& d = info.data_dir;
    std::ostringstream out;
    out << PH_REPORT_GAME " bug report\n";
    out << "Written:  " << now_text("%Y-%m-%d %H:%M:%S") << "\n";
    out << "App:      " PH_BUILD_LABEL "\n";
    out << "ROM:      " << info.rom_code << " " << info.rom_release << ", SHA-1 " << info.rom_sha1 << "\n";
    out << "System:   " << os_name() << ", " << SDL_GetNumLogicalCPUCores() << " CPU threads, " << SDL_GetSystemRAM()
        << " MB RAM\n";
    const std::string cpu = ntr::cpu_model();
    out << "CPU:      " << (cpu.empty() ? "(not known)" : cpu) << "\n";
    const char* video = SDL_GetCurrentVideoDriver();
    out << "Display:  " << (video ? video : "?");
    if (const SDL_DisplayMode* m = SDL_GetCurrentDisplayMode(SDL_GetPrimaryDisplay()))
        out << ", " << m->w << "x" << m->h << " @ " << m->refresh_rate << " Hz";
    out << "\n";
    out << "GPU:      " << first_line(read_text(d / "gpu.txt", 400)) << "  (OpenGL version, renderer)\n";
    out << "Renderer: " << info.renderer << "\n";
    out << "Data:     " << (fs::exists(d.parent_path() / "portable.txt", ec) ? "portable (data\\ beside the program)"
                                                                            : "per user") << "\n";
    if (fs::exists(d / "game" / "ph_game.dll", ec))
        out << "Game:     game/ph_game.dll, " << (fs::file_size(d / "game" / "ph_game.dll", ec) >> 10)
            << " KB, built by the exe with SHA-1 " << first_line(read_text(d / "game" / "ph_game.id", 100)) << "\n";
    section(out, "settings.ini", read_text(d / "settings.ini", 16 * 1024));
    section(out, "perf.txt (frame timing, one line a second, the last two minutes of play)", read_text(d / "perf.txt", 40 * 1024));
    section(out, "opt-build.log (the game build)", read_text(d / "opt-build.log", 24 * 1024));
    section(out, "link.log", read_text(d / "opt" / "link.log", 8 * 1024));
    section(out, "log.txt (the end)", log::tail(96 * 1024));

    fs::create_directories(d, ec);
    const fs::path path = d / ("bug-report-" + now_text("%Y%m%d-%H%M%S") + ".txt");
    std::ofstream f(path, std::ios::binary);
    f << scrub(out.str());
    if (!f.flush()) {
        error = "Cannot write " + scrub(path.string());
        return {};
    }
    std::fprintf(stderr, "bug report: %s\n", path.filename().string().c_str());
    return path;
}

bool open_bug_report(const fs::path& report, const BugReportInfo& info, std::string& error) {
    std::error_code ec;
    const auto u8 = fs::absolute(info.data_dir, ec).generic_u8string();
    const std::string folder = "file:///" + std::string(u8.begin(), u8.end());
    if (!SDL_OpenURL(folder.c_str())) error = "Cannot open the data folder: " + std::string(SDL_GetError());

    // A short summary only (the file has the rest): a long URL is refused.
    const std::string gpu = first_line(read_text(info.data_dir / "gpu.txt", 400)).substr(0, 100);
    const std::string title = "Bug: ";
    const std::string body = "**What happened** (and what you were doing):\n\n\n**Can you make it happen again?**\n\n\n"
                             "---\nApp " PH_BUILD_LABEL ", ROM " + info.rom_code + ", " + os_name() + ", " + gpu +
                             ", " + info.renderer + "\n\n**Please attach " + report.filename().string() +
                             "** (drag it here from the folder that just opened).";
    const std::string url = "https://github.com/" PH_REPORT_REPO "/issues/new?title=" + url_encode(title) +
                            "&body=" + url_encode(body);
    if (!SDL_OpenURL(url.c_str())) {
        error = "Cannot open the browser: " + std::string(SDL_GetError());
        return false;
    }
    return error.empty();
}

}  // namespace ph
