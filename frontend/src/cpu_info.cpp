#include "cpu_info.hpp"

#include <fstream>
#include <iterator>
#include <sstream>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif defined(__APPLE__)
#include <sys/sysctl.h>
#endif

namespace ntr {

std::string tidy_cpu_name(const std::string& s) {
    std::string out;
    bool space = false;
    for (char c : s) {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            space = !out.empty();
            continue;
        }
        if (space) out += ' ';
        out += c;
        space = false;
    }
    return out;
}

std::string cpu_model_from_cpuinfo(const std::string& text) {
    std::string hardware, processor;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        const size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        const std::string key = tidy_cpu_name(line.substr(0, colon));
        const std::string value = tidy_cpu_name(line.substr(colon + 1));
        if (value.empty()) continue;
        if (key == "model name") return value;  // x86 (the same on every core: the first is enough)
        if (key == "Hardware" && hardware.empty()) hardware = value;
        // ARM: "Processor : AArch64 Processor rev 4 (aarch64)" names the chip; "processor : 0" is a core number.
        if (key == "Processor" && processor.empty()) processor = value;
    }
    return !hardware.empty() ? hardware : processor;
}

std::string cpu_model() {
#if defined(_WIN32)
    char name[256] = {};
    DWORD size = sizeof name;
    if (RegGetValueA(HKEY_LOCAL_MACHINE, "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", "ProcessorNameString",
                     RRF_RT_REG_SZ, nullptr, name, &size) == ERROR_SUCCESS)
        return tidy_cpu_name(name);
    return "";
#elif defined(__APPLE__)
    char name[256] = {};
    size_t size = sizeof name;
    if (sysctlbyname("machdep.cpu.brand_string", name, &size, nullptr, 0) == 0) return tidy_cpu_name(name);
    return "";
#else
    std::ifstream f("/proc/cpuinfo");
    if (!f) return "";
    const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return cpu_model_from_cpuinfo(text);
#endif
}

}  // namespace ntr
