// The game build with clang on desktop Linux (pc_optimizer.hpp): the same as on Windows, but with the system's own
// clang (`clang` on the PATH, or $PH_CLANG) instead of one packed into the program: Linux players install it from
// their distribution (e.g. `sudo apt install clang`). Without it, the setup builds the game with TinyCC as before
// (a working, slower game).
#include "pc_optimizer.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <thread>
#include <vector>

#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;

namespace fs = std::filesystem;

namespace ph {

const ClangPackEntry kClangPack[] = {{"", 0, 0}};
const int kClangPackCount = 0;

namespace {

// The clang to use: $PH_CLANG, else the first clang (or clang-NN) found on the PATH; "" when none.
std::string find_clang() {
    if (const char* env = std::getenv("PH_CLANG"); env && *env && access(env, X_OK) == 0) return env;
    const char* path = std::getenv("PATH");
    if (!path) return "";
    std::string p = path;
    std::vector<std::string> dirs;
    for (size_t at = 0; at <= p.size();) {
        const size_t end = std::min(p.find(':', at), p.size());
        if (end > at) dirs.push_back(p.substr(at, end - at));
        at = end + 1;
    }
    for (const auto& d : dirs)
        if (access((d + "/clang").c_str(), X_OK) == 0) return d + "/clang";
    // Distributions that only ship versioned names (clang-18 ...): the newest.
    for (int v = 30; v >= 14; v--)
        for (const auto& d : dirs) {
            const std::string c = d + "/clang-" + std::to_string(v);
            if (access(c.c_str(), X_OK) == 0) return c;
        }
    return "";
}

// Runs argv with its output to `log`; returns the exit code (-1: could not start).
int run(const std::vector<std::string>& args, const fs::path& log) {
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 1, log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    posix_spawn_file_actions_adddup2(&fa, 1, 2);
    std::vector<char*> argv;
    for (const auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);
    pid_t pid = 0;
    const int rc = posix_spawn(&pid, argv[0], &fa, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&fa);
    if (rc != 0) return -1;
    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {}
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

std::string tail(const fs::path& log) {
    std::ifstream f(log, std::ios::binary);
    std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return s.size() > 1500 ? s.substr(s.size() - 1500) : s;
}

// Free memory (MemAvailable in /proc/meminfo), bytes; 0 when unknown.
unsigned long long available_memory() {
    std::ifstream f("/proc/meminfo");
    std::string key;
    unsigned long long kb = 0;
    std::string unit;
    while (f >> key >> kb >> unit)
        if (key == "MemAvailable:") return kb << 10;
    return 0;
}

}  // namespace

bool pc_opt_available() { return !find_clang().empty(); }
fs::path pc_opt_dir(const fs::path& data_dir) { return data_dir / "opt"; }

std::string pc_clang_build(const fs::path& data_dir, const fs::path& out_module, std::atomic<int>& progress) {
    std::error_code ec;
    const fs::path opt = pc_opt_dir(data_dir), gen = opt / "gen", obj = opt / "obj";
    std::ofstream log(data_dir / "opt-build.log", std::ios::app);
    progress = 0;
    const auto t0 = std::chrono::steady_clock::now();
    const auto secs = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };

    const std::string clang = find_clang();
    if (clang.empty()) {
        fs::remove_all(opt, ec);
        return "no clang installed (install it for a faster game, e.g. sudo apt install clang)";
    }

    struct Src { fs::path path; uintmax_t size; };
    std::vector<Src> sources;
    uintmax_t total = 0;
    for (const auto& e : fs::directory_iterator(gen, ec))
        if (e.path().extension() == ".c") sources.push_back({e.path(), e.file_size(ec)}), total += sources.back().size;
    if (sources.empty()) return "no C to compile in " + gen.string();
    std::sort(sources.begin(), sources.end(), [](const Src& a, const Src& b) { return a.size > b.size; });
    fs::create_directories(obj, ec);

    // Every thread, up to 16; about 0.6 GB of memory each at most.
    unsigned jobs = std::max(1u, std::min(16u, std::thread::hardware_concurrency()));
    if (const unsigned long long mem = available_memory())
        jobs = unsigned(std::max<unsigned long long>(1, std::min<unsigned long long>(jobs, mem / (600ull << 20))));
    log << "clang build (" << clang << "): " << sources.size() << " files, " << (total >> 20) << " MB of C, " << jobs
        << " at once, -O2\n";
    std::atomic<size_t> next{0};
    std::atomic<uintmax_t> done{0};
    std::mutex m;
    std::string error;
    std::vector<std::thread> pool;
    for (unsigned j = 0; j < jobs; j++)
        pool.emplace_back([&] {
            for (size_t i; (i = next++) < sources.size();) {
                {
                    std::lock_guard<std::mutex> l(m);
                    if (!error.empty()) return;
                }
                const Src& s = sources[i];
                const fs::path o = obj / (s.path.stem().string() + ".o"), tmp = obj / (s.path.stem().string() + ".o.tmp");
                const fs::path lg = obj / (s.path.stem().string() + ".log");
                const std::vector<std::string> cmd = {clang, "-O2", "-w", "-c", "-fPIC", "-ffreestanding", "-nostdinc",
                                                      "-isystem", (opt / "inc").string(), "-I" + gen.string(),
                                                      "-I" + (opt / "rt").string(), "-DNTR_GAME_MODULE=1",
                                                      s.path.string(), "-o", tmp.string()};
                std::error_code rec;
                if (run(cmd, lg) != 0 || (fs::rename(tmp, o, rec), rec)) {
                    std::lock_guard<std::mutex> l(m);
                    if (error.empty()) error = "compiling " + s.path.filename().string() + " failed:\n" + tail(lg);
                    return;
                }
                progress = int(95 * (done += s.size) / std::max<uintmax_t>(1, total));
            }
        });
    for (auto& t : pool) t.join();
    const double compiled = secs();
    if (error.empty()) {
        // A shared object with the C library for memcpy and friends (like the TinyCC build), no executable stack.
        const fs::path tmp = out_module.string() + ".tmp";
        std::vector<std::string> cmd = {clang, "-shared", "-Wl,-z,noexecstack", "-o", tmp.string()};
        for (const auto& e : fs::directory_iterator(obj, ec))
            if (e.path().extension() == ".o") cmd.push_back(e.path().string());
        const fs::path lg = opt / "link.log";
        fs::create_directories(out_module.parent_path(), ec);
        if (run(cmd, lg) != 0) {
            error = "linking failed:\n" + tail(lg);
        } else {
            fs::remove(out_module, ec);
            fs::rename(tmp, out_module, ec);
            if (ec) error = "cannot store " + out_module.string() + ": " + ec.message();
        }
    }
    if (error.empty()) {
        char line[160];
        std::snprintf(line, sizeof line, "done: compile %.1f s, link %.1f s, %ju MB\n", compiled, secs() - compiled,
                      uintmax_t(fs::file_size(out_module, ec) >> 20));
        log << line;
        std::fprintf(stderr, "clang build %s", line);
    } else {
        log << "failed: " << error << "\n";
        std::fprintf(stderr, "clang build failed: %s\n", error.c_str());
    }
    fs::remove_all(opt, ec);
    progress = 100;
    return error;
}

}  // namespace ph
