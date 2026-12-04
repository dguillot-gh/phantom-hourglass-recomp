// The achievements list the menus show (the PC menu's Trophies page, the Android app's page): plain data, filled by
// the game's own achievements code. A game without achievements leaves it empty, and the page says "Coming soon".
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ntr {

struct AchievementView {
    int number = 0;
    std::string id;
    std::string title;
    std::string description;
    int points = 0;
    const char* category = "";    // the game's name for its group ("Story", "Bosses", ...)
    bool unlocked = false;
    int64_t unlocked_at = 0;      // unix epoch seconds (0 if locked)
    int progress_cur = 0;
    int progress_max = 0;
};

struct AchievementsSnapshot {
    std::vector<AchievementView> items;
    int unlocked_count = 0;
    int total_count = 0;          // 0: the game has none (yet)
    int unlocked_points = 0;
    int total_points = 0;
};

}  // namespace ntr
