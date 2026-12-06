// The ROM dumps this game knows (ntr::KnownRom, common/include/ntr/rom.hpp). The engine (common/) does the
// lookups; the table is the game's.
#include "ntr/rom.hpp"

namespace ntr {

// Phantom Hourglass (USA and Europe). Each region's clean and patched dumps share one config
// (frontend/config/azee for USA, frontend/config/azep for Europe, from zeldaret/ph): the patches change code
// inside the game's functions and append their own helpers without moving existing function starts.
static const KnownRom kKnownRoms[] = {
    {"4c8f52dd719918bbcd46e73a8bae8628139c1b85", "", 0, "AZEE", "USA",
     "The Legend of Zelda - Phantom Hourglass (USA) (En,Fr,Es)", true},
    {"106ea240a9247d36dda67336439667898abbb98e", "ffcbc12c", 0, "AZEE", "USA (PT-BR)",
     "The Legend of Zelda - Phantom Hourglass (USA) (PT-BR)", true},
    {"7e0d26d143992f1eee182b24f1abb9e7f038eacf", "404e6312", 0, "AZEE", "USA (D-pad patch)",
     "The Legend of Zelda - Phantom Hourglass (USA) (D-pad patch)", true},
    {"2e61c66d449c64e4d79a4b8694712803f45878c1", "b47fcfc9", 0, "AZEE", "USA (D-pad patch PT-BR)",
     "The Legend of Zelda - Phantom Hourglass (USA) (D-pad patch PT-BR)", true},
    {"8915d99da2dd99bd2c05bc7a79fd2660a5e8ce5e", "5b02447a", 0, "AZEE", "USA (Button controls patch)",
     "The Legend of Zelda - Phantom Hourglass (USA) (Button controls patch)", true},
    {"02be55db55cf254bd064d2b3eb368b92a5b4156d", "", 0, "AZEP", "Europe",
     "The Legend of Zelda - Phantom Hourglass (Europe) (En,Fr,De,Es,It)", true},
    {"8e3bbda6056c47f06fecf1a06d9f144a19283d88", "fbb3c296", 0, "AZEP", "Europe (D-pad patch)",
     "The Legend of Zelda - Phantom Hourglass (Europe) (D-pad patch)", true},
};

namespace ph {
std::span<const KnownRom> known_roms() { return kKnownRoms; }
}  // namespace ph

#ifndef NTR_SUITE_BUILD
std::span<const KnownRom> known_roms() { return ph::known_roms(); }
#endif

}  // namespace ntr
