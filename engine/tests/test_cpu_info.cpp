// The CPU model line of bug reports (frontend/src/cpu_info.cpp): reading /proc/cpuinfo and tidying names.
#include <cstdio>
#include <string>

#include "cpu_info.hpp"

static int failures = 0;
#define CHECK(c)                                                         \
    do {                                                                 \
        if (!(c)) {                                                      \
            std::fprintf(stderr, "%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #c); \
            failures++;                                                  \
        }                                                                \
    } while (0)

int main() {
    using ntr::cpu_model_from_cpuinfo;
    using ntr::tidy_cpu_name;

    // Windows pads ProcessorNameString; some names carry double spaces.
    CHECK(tidy_cpu_name("  Intel(R) Core(TM) i7-1185G7 @ 3.00GHz   ") == "Intel(R) Core(TM) i7-1185G7 @ 3.00GHz");
    CHECK(tidy_cpu_name("AMD Ryzen 9 7950X  16-Core Processor\t\r\n") == "AMD Ryzen 9 7950X 16-Core Processor");
    CHECK(tidy_cpu_name("") == "");
    CHECK(tidy_cpu_name("   ") == "");

    // x86 Linux: "model name", the same on every core.
    const std::string x86 =
        "processor\t: 0\nvendor_id\t: AuthenticAMD\nmodel name\t: AMD Ryzen 7 5800X3D 8-Core Processor\n\n"
        "processor\t: 1\nmodel name\t: AMD Ryzen 7 5800X3D 8-Core Processor\n";
    CHECK(cpu_model_from_cpuinfo(x86) == "AMD Ryzen 7 5800X3D 8-Core Processor");

    // ARM Linux (a Raspberry Pi, a Steam Deck-like ARM board): "Hardware" names the chip; "processor : 0" is a core.
    const std::string arm = "processor\t: 0\nBogoMIPS\t: 108.00\nCPU part\t: 0xd08\n\nHardware\t: BCM2835\n"
                            "Revision\t: c03111\nModel\t\t: Raspberry Pi 4 Model B Rev 1.1\n";
    CHECK(cpu_model_from_cpuinfo(arm) == "BCM2835");

    // Older ARM kernels: only "Processor".
    CHECK(cpu_model_from_cpuinfo("Processor\t: AArch64 Processor rev 4 (aarch64)\nprocessor\t: 0\n") ==
          "AArch64 Processor rev 4 (aarch64)");

    // Nothing usable: empty, not a core number.
    CHECK(cpu_model_from_cpuinfo("processor\t: 0\nprocessor\t: 1\n") == "");
    CHECK(cpu_model_from_cpuinfo("") == "");

    // The real thing on this machine: either a name or "" (never garbage with padding).
    const std::string here = ntr::cpu_model();
    CHECK(here == tidy_cpu_name(here));
    std::printf("cpu_model() here: \"%s\"\n", here.c_str());

    if (failures) std::fprintf(stderr, "%d check(s) failed\n", failures);
    else std::printf("test_cpu_info: all checks passed\n");
    return failures ? 1 : 0;
}
