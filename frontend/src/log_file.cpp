// The program's log file (log_file.hpp): stdout and stderr are sent through a pipe that a thread reads line by line,
// writing each line to <data>/log.txt (with the time), to logcat on the phone, and to the console the output went to
// before, when there is one (a PC started from a terminal).
#include "log_file.hpp"

#include <SDL3/SDL.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iterator>
#include <mutex>
#include <thread>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif
#ifdef __ANDROID__
#include <android/log.h>
#ifndef ST_LOG_TAG
#define ST_LOG_TAG "strecomp"
#endif
#endif

namespace fs = std::filesystem;

namespace st::log {
namespace {

constexpr uintmax_t kMaxBytes = 1 << 20;  // log.txt over this becomes log.old.txt
constexpr size_t kEarlyMax = 64 * 1024;   // the lines kept from before start()

std::mutex mutex;
fs::path dir;               // "" until start()
std::FILE* file = nullptr;  // log.txt
uintmax_t file_bytes = 0;
std::string early;  // what was printed before start()
std::string gpu;    // set_gpu() before start()
int console = -1;   // where the output went before (a terminal), or -1
bool piped = false;
std::atomic<bool> reader_done{false};

std::FILE* open_append(const fs::path& p) {
#ifdef _WIN32
    return _wfopen(p.c_str(), L"ab");
#else
    return std::fopen(p.c_str(), "ab");
#endif
}

void open_file() {  // (under the mutex)
    std::error_code ec;
    file = open_append(dir / "log.txt");
    file_bytes = file ? fs::file_size(dir / "log.txt", ec) : 0;
    if (ec) file_bytes = 0;
}

void rotate() {  // (under the mutex)
    std::fclose(file);
    file = nullptr;
    std::error_code ec;
    fs::remove(dir / "log.old.txt", ec);
    fs::rename(dir / "log.txt", dir / "log.old.txt", ec);
    open_file();
}

void write_gpu() {  // (under the mutex)
    if (dir.empty() || gpu.empty()) return;
    std::ofstream(dir / "gpu.txt", std::ios::binary) << gpu << '\n';
}

// One line, '\n' included.
void write_line(const char* s, size_t n) {
#ifdef __ANDROID__
    const std::string text(s, n && s[n - 1] == '\n' ? n - 1 : n);
    __android_log_write(ANDROID_LOG_INFO, ST_LOG_TAG, text.c_str());
#endif
    if (console >= 0) {
#ifdef _WIN32
        (void)_write(console, s, unsigned(n));
#else
        (void)!write(console, s, n);
#endif
    }
    char stamp[16] = "";
    const std::time_t now = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &now);
#else
    localtime_r(&now, &tm);
#endif
    std::strftime(stamp, sizeof stamp, "%H:%M:%S ", &tm);
    std::lock_guard<std::mutex> lock(mutex);
    if (!file) {
        if (early.size() < kEarlyMax) early.append(stamp).append(s, n);
        return;
    }
    std::fputs(stamp, file);
    std::fwrite(s, 1, n, file);
    std::fflush(file);
    file_bytes += n + std::strlen(stamp);
    if (file_bytes > kMaxBytes) rotate();
}

void read_pipe(int in) {
    char buf[2048];
    size_t used = 0;
    for (;;) {
#ifdef _WIN32
        const int n = _read(in, buf + used, unsigned(sizeof buf - 1 - used));
#else
        const ssize_t n = read(in, buf + used, sizeof buf - 1 - used);
#endif
        if (n <= 0) break;
        used += size_t(n);
        size_t start = 0;
        for (size_t i = 0; i < used; i++)
            if (buf[i] == '\n') write_line(buf + start, i + 1 - start), start = i + 1;
        if (start == 0 && used == sizeof buf - 1) {  // a line longer than the buffer: write it as it is
            buf[used++] = '\n';
            write_line(buf, used);
            used = 0;
        } else if (start > 0) {
            std::memmove(buf, buf + start, used - start);
            used -= start;
        }
    }
    if (used) buf[used++] = '\n', write_line(buf, used);
    reader_done = true;
}

#ifndef __ANDROID__
// At exit: give stdout and stderr back (which closes the pipe) and let the thread write what is left.
void finish() {
    std::fflush(stdout);
    std::fflush(stderr);
#ifdef _WIN32
    const int to = console >= 0 ? console : _open("NUL", _O_WRONLY);
    if (to < 0) return;
    _dup2(to, _fileno(stdout));
    _dup2(to, _fileno(stderr));
#else
    const int to = console >= 0 ? console : open("/dev/null", O_WRONLY);
    if (to < 0) return;
    dup2(to, 1);
    dup2(to, 2);
#endif
    for (int i = 0; i < 100 && !reader_done; i++) std::this_thread::sleep_for(std::chrono::milliseconds(5));
}
#endif

// stdout and stderr into a pipe, read by a thread of its own.
void start_pipe() {
    if (piped) return;
    piped = true;
    std::fflush(stdout);
    std::fflush(stderr);
#ifdef _WIN32
    int fds[2];
    if (_pipe(fds, 1 << 16, _O_BINARY | _O_NOINHERIT) != 0) return;
    // A GUI program has no stdout or stderr: give them a file descriptor to replace first.
    const int err = _fileno(stderr);
    if (err >= 0 && _get_osfhandle(err) >= 0) console = _dup(err);
    if (_fileno(stdout) < 0) (void)std::freopen("NUL", "w", stdout);
    if (_fileno(stderr) < 0) (void)std::freopen("NUL", "w", stderr);
    _dup2(fds[1], _fileno(stdout));
    _dup2(fds[1], _fileno(stderr));
    _close(fds[1]);
    std::setvbuf(stdout, nullptr, _IONBF, 0);  // (the CRT has no line buffering)
    std::setvbuf(stderr, nullptr, _IONBF, 0);
#else
    int fds[2];
    if (pipe(fds) != 0) return;
#ifndef __ANDROID__
    console = dup(2);  // (-1 when there is none; on the phone stderr goes nowhere: logcat instead)
#endif
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    std::setvbuf(stderr, nullptr, _IONBF, 0);
    dup2(fds[1], 1);
    dup2(fds[1], 2);
    close(fds[1]);
#endif
    const int in = fds[0];
    std::thread([in] { read_pipe(in); }).detach();
#ifndef __ANDROID__
    std::atexit(finish);
#endif
}

#ifdef __ANDROID__
// Android drops a native program's stdout and stderr: from the start, they go to logcat (and later to the file too).
struct EarlyPipe {
    EarlyPipe() { start_pipe(); }
} early_pipe;
#endif

void SDLCALL sdl_log(void*, int, SDL_LogPriority priority, const char* message) {
    static const char* const names[] = {"", "trace", "verbose", "debug", "info", "warn", "error", "critical"};
    const int p = int(priority);
    std::fprintf(stderr, "SDL %s: %s\n", p >= 0 && p < int(std::size(names)) ? names[p] : "", message);
}

}  // namespace

void start(const fs::path& to) {
    if (to.empty()) return;
    std::error_code ec;
    fs::create_directories(to, ec);
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (!dir.empty()) return;
        dir = to;
        // A new run starts a new file once the last one is big enough to be worth keeping apart.
        if (fs::file_size(dir / "log.txt", ec) > kMaxBytes / 2 && !ec) {
            fs::remove(dir / "log.old.txt", ec);
            fs::rename(dir / "log.txt", dir / "log.old.txt", ec);
        }
        open_file();
        if (file) {
            std::fputs("---- start ----\n", file);
            std::fwrite(early.data(), 1, early.size(), file);
            std::fflush(file);
            file_bytes += early.size() + 16;
        }
        early.clear();
        early.shrink_to_fit();
        write_gpu();
    }
    start_pipe();
    SDL_SetLogOutputFunction(sdl_log, nullptr);
}

std::string tail(size_t max_bytes) {
    std::lock_guard<std::mutex> lock(mutex);
    if (dir.empty()) return early.size() > max_bytes ? early.substr(early.size() - max_bytes) : early;
    if (file) std::fflush(file);
    std::string all;
    for (const char* name : {"log.old.txt", "log.txt"}) {
        std::ifstream f(dir / name, std::ios::binary);
        all.append(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    }
    if (all.size() <= max_bytes) return all;
    all.erase(0, all.size() - max_bytes);
    const size_t nl = all.find('\n');
    return nl == std::string::npos ? all : all.substr(nl + 1);
}

void set_gpu(const std::string& text) {
    std::lock_guard<std::mutex> lock(mutex);
    gpu = text;
    write_gpu();
}

}  // namespace st::log
