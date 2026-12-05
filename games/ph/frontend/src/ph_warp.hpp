// Developer warp (--dev only; ENGINE-PLAN F2b): where Link is (course and map, for the debug overlay) and an "armed"
// destination. The next exit the game looks up (a door, stairs, a map's edge, boarding: MapBase::FindExit, hooked in
// ph_temple.cpp) is rewritten to it, so the game's own transition loads the place. Course ids: zeldaret/ph
// docs/courses.md. The game's MapManager (0x027E0E60, both releases): +0 the Course (+0x00 its index, +0x1C the grid
// position x, y, +0x20 the 10x10 grid of map numbers).
#pragma once

#include <cstdint>
#include <functional>
#include <string>

struct NtrCpu;

namespace ph::warp {

constexpr int kCourseCount = 71;
// A course's internal name ("isle_main") and what players call it ("Mercay Island"); nullptr if out of range.
const char* course_name(int course);
const char* course_label(int course);
// A course id from a number or an internal name ("11", "isle_main"); -1 if neither.
int parse_course(const std::string& text);

// Once a frame (game thread): reads where Link is.
void frame(const std::function<uint32_t(uint32_t)>& peek32);
int current_course();  // -1: none (title, file select)
int current_map();

// "course 11 isle_main (Mercay Island)  map 3", or "course: none".
std::string where_text();

// The destination for the next exit: course, map, entrance (map and entrance 0: the course's first).
void arm(int course, int map, int entrance);
void disarm();
bool armed();
std::string armed_text();  // "warp armed: ... (take any exit)", empty if none

// From the FindExit hook, after the game filled *out: rewrites it to the armed destination (then disarms).
// Returns true if it did.
bool take(NtrCpu* c, uint32_t out);

}  // namespace ph::warp
