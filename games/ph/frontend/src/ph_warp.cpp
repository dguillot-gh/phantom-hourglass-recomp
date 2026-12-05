// Developer warp (ph_warp.hpp).
#include "ph_warp.hpp"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <mutex>

#include "ntr/recomp.h"

namespace {

constexpr uint32_t kMapManager = 0x027E0E60u;

struct CourseInfo {
    const char* name;
    const char* label;
};
// zeldaret/ph docs/courses.md (index = course id).
constexpr CourseInfo kCourses[ph::warp::kCourseCount] = {
    {"sea", "Sea"},  // 0
    {"sea_minigame", "Cannon Game"},  // 1
    {"sea_fishing", "Fishing"},  // 2
    {"sea_salvage", "Salvage"},  // 3
    {"ship", "S.S. Linebeck"},  // 4
    {"ship_terry", "Beedle's Shop Ship"},  // 5
    {"ship_wonder", "Man of Smiles's Boat"},  // 6
    {"ship_flink", "Prince of Red Lions Ship"},  // 7
    {"ship_fisher", "S.S. Wayfarer"},  // 8
    {"ship_hoho", "Ho Ho Tribe"},  // 9
    {"ship_guard", "Nyave's Boat"},  // 10
    {"isle_main", "Mercay Island"},  // 11
    {"isle_pluck", "Molida Island"},  // 12
    {"isle_flame", "Isle of Ember"},  // 13
    {"isle_wind", "Isle of Gust"},  // 14
    {"isle_water", "Isle of Frost"},  // 15
    {"isle_power", "Goron Island"},  // 16
    {"isle_wisdom", "Isle of Ruins (High Water)"},  // 17
    {"isle_wisdom2", "Isle of Ruins (Low Water)"},  // 18
    {"isle_torii", "Cannon Island"},  // 19
    {"isle_hidari", "Bannan Island"},  // 20
    {"isle_myou", "Isle of the Dead"},  // 21
    {"isle_wizard", "Zauz's Island"},  // 22
    {"isle_shrine", "Spirit Island"},  // 23
    {"isle_small1", "Harrow Island"},  // 24
    {"isle_small2", "Maze Island"},  // 25
    {"isle_small3", "Uncharted Island"},  // 26
    {"isle_small5", "Dee Ess Island"},  // 27
    {"dngn_flame", "Temple of Fire"},  // 28
    {"dngn_wind", "Temple of Wind"},  // 29
    {"dngn_pluck", "Temple of Courage"},  // 30
    {"dngn_water", "Temple of Ice"},  // 31
    {"dngn_power", "Goron Temple"},  // 32
    {"dngn_wisdom", "Mutoh's Temple"},  // 33
    {"dngn_wisdom2", "Doylan's Temple"},  // 34
    {"dngn_wisdom3", "Max's Temple"},  // 35
    {"dngn_wisdom4", "Bremeur's Temple"},  // 36
    {"dngn_main", "Temple of the Ocean King"},  // 37
    {"dngn_main_f", "Temple of the Ocean King Lobby"},  // 38
    {"dngn_first", "Mountain Passage"},  // 39
    {"dngn_torii", "Cannon Island Cave"},  // 40
    {"dngn_ghost", "Ghost Ship"},  // 41
    {"boss_wind", "Cyclok"},  // 42
    {"boss_flame", "Blaaz"},  // 43
    {"boss_pluck", "Crayk"},  // 44
    {"boss_water", "Gleeok"},  // 45
    {"boss_power", "Dongorongo"},  // 46
    {"boss_wisdom", "Eox"},  // 47
    {"boss_ghost", "Diabolical Cubus Sisters"},  // 48
    {"boss_last1", "Bellum"},  // 49
    {"boss_last2", "Bellum's Ghost Ship"},  // 50
    {"boss_last3", "Bellumbeck"},  // 51
    {"demo_op", "demo_op"},  // 52
    {"demo_title", "demo_title"},  // 53
    {"demo_end", "demo_end"},  // 54
    {"demo_chase", "demo_chase"},  // 55
    {"seatest", "seatest"},  // 56
    {"wmtest2", "wmtest2"},  // 57
    {"player_dngn", "player_dngn"},  // 58
    {"enemytest", "enemytest"},  // 59
    {"eventtest", "eventtest"},  // 60
    {"roomtest", "roomtest"},  // 61
    {"battle00", "battle00"},  // 62
    {"battle01", "battle01"},  // 63
    {"battle02", "battle02"},  // 64
    {"battle03", "battle03"},  // 65
    {"battle04", "battle04"},  // 66
    {"battle05", "battle05"},  // 67
    {"battle06", "battle06"},  // 68
    {"battle07", "battle07"},  // 69
    {"battle11", "battle11"},  // 70
};

std::atomic<int> g_course{-1}, g_map{-1};
std::mutex g_mutex;
bool g_armed = false;
// Taken: the game asks for the same exit again every few frames while Link walks through, so every lookup is
// rewritten until the place changes (the course or map read in frame()).
bool g_taken = false;
int g_from_course = -1, g_from_map = -1;
int g_dest_course = 0, g_dest_map = 0, g_dest_entrance = 0;

bool in_ram(uint32_t a) { return a >= 0x02000000u && a < 0x02400000u; }

}  // namespace

namespace ph::warp {

const char* course_name(int course) { return course >= 0 && course < kCourseCount ? kCourses[course].name : nullptr; }
const char* course_label(int course) { return course >= 0 && course < kCourseCount ? kCourses[course].label : nullptr; }

int parse_course(const std::string& text) {
    if (text.empty()) return -1;
    char* end = nullptr;
    const long n = std::strtol(text.c_str(), &end, 10);
    if (end && *end == 0) return n >= 0 && n < kCourseCount ? int(n) : -1;
    for (int i = 0; i < kCourseCount; i++)
        if (text == kCourses[i].name) return i;
    return -1;
}

void frame(const std::function<uint32_t(uint32_t)>& peek32) {
    int course = -1, map = -1;
    // gMapManager holds a pointer to the MapManager, whose first field is the Course (ph_temple.cpp also accepts
    // the MapManager itself there).
    uint32_t mm = peek32(kMapManager);
    if (in_ram(mm)) {
        uint32_t c = peek32(mm);
        if (!in_ram(c)) c = mm;  // (it held the MapManager itself)
        const uint32_t idx = peek32(c);
        if (idx < uint32_t(kCourseCount)) {
            course = int(idx);
            const uint32_t pos = peek32(c + 0x1Cu);
            const uint32_t x = pos & 0xFFu, y = (pos >> 8) & 0xFFu;
            if (x < 10 && y < 10) {
                const uint32_t at = c + 0x20u + x * 10u + y;
                map = int((peek32(at & ~3u) >> ((at & 3u) * 8)) & 0xFFu);
            }
        }
    }
    g_course = course;
    g_map = map;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_taken && course >= 0 && (course != g_from_course || map != g_from_map)) {
        g_taken = false;
        std::fprintf(stderr, "warp: arrived in course %d map %d\n", course, map);
    }
}

int current_course() { return g_course.load(); }
int current_map() { return g_map.load(); }

std::string where_text() {
    const int course = g_course.load();
    if (course < 0) return "course: none";
    char line[128];
    std::snprintf(line, sizeof line, "course %d %s (%s)  map %d", course, course_name(course), course_label(course),
                  g_map.load());
    return line;
}

void arm(int course, int map, int entrance) {
    if (!course_name(course)) return;
    std::lock_guard<std::mutex> lock(g_mutex);
    g_armed = true;
    g_taken = false;
    g_dest_course = course;
    g_dest_map = std::clamp(map, 0, 255);
    g_dest_entrance = std::clamp(entrance, 0, 255);
    std::fprintf(stderr, "warp: armed course %d %s map %d entrance %d (the next exit Link takes)\n", course,
                 course_name(course), g_dest_map, g_dest_entrance);
}

void disarm() {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_armed = false;
    g_taken = false;
}

bool armed() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_armed;
}

std::string armed_text() {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_armed) return {};
    char line[128];
    std::snprintf(line, sizeof line, "warp armed: %s map %d entrance %d (take any exit)", course_label(g_dest_course),
                  g_dest_map, g_dest_entrance);
    return line;
}

bool take(NtrCpu* c, uint32_t out) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_taken) {  // (the same walk through: asked again)
        ntr_wr32(c, out + 0x00u, uint32_t(g_dest_course));
        ntr_wr8(c, out + 0x12u, uint8_t(g_dest_map));
        ntr_wr8(c, out + 0x13u, uint8_t(g_dest_entrance));
        return true;
    }
    if (!g_armed) return false;
    // Not on the title / opening / ending (courses 52-55 demo_*, or none): the title looks up an exit of its own.
    const int from = g_course.load();
    if (from < 0 || (from >= 52 && from <= 55)) return false;
    g_armed = false;
    g_taken = true;
    g_from_course = from;
    g_from_map = g_map.load();
    std::fprintf(stderr, "warp: exit from course %d -> course %d map %d entrance %d (was course %d map %d entrance %d)\n",
                 g_course.load(), g_dest_course, g_dest_map, g_dest_entrance, int32_t(ntr_rd32(c, out + 0x00u)),
                 ntr_rd8(c, out + 0x12u), ntr_rd8(c, out + 0x13u));
    ntr_wr32(c, out + 0x00u, uint32_t(g_dest_course));
    ntr_wr8(c, out + 0x12u, uint8_t(g_dest_map));
    ntr_wr8(c, out + 0x13u, uint8_t(g_dest_entrance));
    return true;
}

}  // namespace ph::warp
