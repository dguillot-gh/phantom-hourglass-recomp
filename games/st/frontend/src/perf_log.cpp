// Frame timing (performance) log: perf_log.hpp.
#include "perf_log.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <deque>
#include <fstream>
#include <mutex>

namespace fs = std::filesystem;

namespace ntr::perf {
namespace {

constexpr int kFramesPerLine = 60;      // one summary a second (the DS's 59.83 frames)
constexpr size_t kLinesKept = 120;      // two minutes in perf.txt
constexpr int kWriteEveryLines = 10;    // perf.txt rewritten every ten seconds
constexpr double kSlowMs = 25.0;        // a frame this long is a visible hitch (1.5 DS frames)
constexpr int kSlowLinesPerSecond = 8;  // (the log stays readable through a long slowdown)

std::atomic<bool> g_enabled{false};

struct Part {
    double sum = 0, max = 0;
    void add(double v) { sum += v, max = std::max(max, v); }
};

struct State {
    std::mutex mutex;
    fs::path path;
    std::string about;
    std::deque<std::string> lines;
    int lines_since_write = 0;
    // this second's
    int frames = 0, late = 0, slow_logged = 0, slow = 0;
    Part game, render, draw, swap, wait, total;
    double audio_sum = 0, audio_min = 1e9;
    int audio_count = 0, audio_dropped = 0, audio_dry = 0;
    int cutscene_frames = 0;
    std::string renderer = "?";
    bool cutscene = false;
    std::chrono::steady_clock::time_point since{};
    uint64_t frame_no = 0;
};

State& state() {
    static State s;
    return s;
}

std::string clock_text() {
    const std::time_t now = std::time(nullptr);
    char text[16] = "--:--:--";
    if (const std::tm* t = std::localtime(&now)) std::strftime(text, sizeof text, "%H:%M:%S", t);
    return text;
}

// perf.txt, whole (the caller holds the mutex).
void write_locked(State& s) {
    if (s.path.empty()) return;
    const fs::path tmp = s.path.string() + ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) return;
        f << "Frame timing, one line a second (the last " << kLinesKept << " seconds of play).\n"
          << s.about << "\n"
          << "Times in ms, average/worst over the second: game = the game's code, render = melonDS drawing on the CPU\n"
          << "(only with the Performance log on), draw = the final picture, swap = handing it to the GPU (long: the GPU\n"
          << "is behind), wait = time left before the next frame. late = frames that missed their time. audio = sound\n"
          << "queued (ms, its lowest), dropped = sound thrown away (behind), dry = new sound found the queue empty (the\n"
          << "output may have run out: crackles). cutscene = the game's HUD was gone most of the second.\n\n";
        for (const std::string& l : s.lines) f << l << "\n";
        if (!f.flush()) return;
    }
    std::error_code ec;
    fs::rename(tmp, s.path, ec);
    if (ec) {  // (Windows: an existing file may refuse the rename)
        fs::remove(s.path, ec);
        fs::rename(tmp, s.path, ec);
    }
    s.lines_since_write = 0;
}

void reset_second(State& s) {
    s.frames = s.late = s.slow = s.slow_logged = 0;
    s.game = s.render = s.draw = s.swap = s.wait = s.total = Part{};
    s.audio_sum = 0, s.audio_min = 1e9, s.audio_count = s.audio_dropped = s.audio_dry = 0;
    s.cutscene_frames = 0;
}

std::string avg_max(const Part& p, int n) {
    char text[32];
    std::snprintf(text, sizeof text, "%.1f/%.1f", n ? p.sum / n : 0.0, p.max);
    return text;
}

}  // namespace

void set_enabled(bool on) { g_enabled = on; }
bool enabled() { return g_enabled.load(); }

void start(const fs::path& data_dir, const std::string& about) {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    s.path = data_dir / "perf.txt";
    s.about = about;
    s.since = std::chrono::steady_clock::now();
    if (g_enabled) std::fprintf(stderr, "perf: performance log on: %s\n", about.c_str());
}

void set_context(const std::string& renderer, bool cutscene) {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    s.renderer = renderer;
    s.cutscene = cutscene;
}

void audio(double queued_ms, bool dropped) {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    if (dropped) {
        s.audio_dropped++;
        return;
    }
    s.audio_sum += queued_ms, s.audio_count++;
    s.audio_min = std::min(s.audio_min, queued_ms);
    if (queued_ms <= 0.0 && s.frame_no > 120) s.audio_dry++;  // (not while the sound starts up)
}

void frame(const Frame& f) {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    if (s.frame_no++ == 0) {  // (the first second starts at the first frame, not at start(): loading is not play)
        s.since = std::chrono::steady_clock::now();
        return;
    }
    s.frames++;
    s.game.add(f.game), s.render.add(f.render), s.draw.add(f.draw), s.swap.add(f.swap), s.wait.add(f.wait);
    s.total.add(f.total);
    s.late += f.late;
    s.cutscene_frames += s.cutscene;
    if (f.total > kSlowMs) {
        s.slow++;
        if (g_enabled && s.slow_logged++ < kSlowLinesPerSecond)
            std::fprintf(stderr, "perf: slow frame %llu: %.1f ms (game %.1f, render %.1f, draw %.1f, swap %.1f)%s\n",
                         (unsigned long long)s.frame_no, f.total, f.game, f.render, f.draw, f.swap,
                         s.cutscene ? " cutscene" : "");
    }
    if (s.frames < kFramesPerLine) return;

    const auto now = std::chrono::steady_clock::now();
    const double secs = std::chrono::duration<double>(now - s.since).count();
    s.since = now;
    const int n = s.frames;
    char audio_text[96];
    if (s.audio_count)
        std::snprintf(audio_text, sizeof audio_text, "audio %.0f ms (min %.0f), dropped %d, dry %d",
                      s.audio_sum / s.audio_count, s.audio_min, s.audio_dropped, s.audio_dry);
    else
        std::snprintf(audio_text, sizeof audio_text, "audio off");
    char head[64], worst[80];
    std::snprintf(head, sizeof head, "%s %5.1f fps", clock_text().c_str(), secs > 0 ? n / secs : 0.0);
    std::snprintf(worst, sizeof worst, "worst %.1f ms, late %d, slow %d", s.total.max, s.late, s.slow);
    const std::string line = std::string(head) + " | game " + avg_max(s.game, n) +
                             " | render " + (g_enabled ? avg_max(s.render, n) : std::string("-")) +
                             " | draw " + avg_max(s.draw, n) + " | swap " + avg_max(s.swap, n) +
                             " | wait " + avg_max(s.wait, n) + " | " + worst + " | " + audio_text + " | " + s.renderer +
                             (s.cutscene_frames > n / 2 ? " | cutscene" : "");
    if (g_enabled) std::fprintf(stderr, "perf: %s\n", line.c_str());
    s.lines.push_back(line);
    while (s.lines.size() > kLinesKept) s.lines.pop_front();
    if (++s.lines_since_write >= kWriteEveryLines) write_locked(s);
    reset_second(s);
}

void flush() {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    if (!s.lines.empty()) write_locked(s);
}

}  // namespace ntr::perf
