// The CPU's model name, for bug reports: which processor a slowdown or a crash happened on.
#pragma once

#include <string>

namespace ntr {

// The processor's name as the system gives it ("AMD Ryzen 9 7950X 16-Core Processor", "Apple M2"), or "" when it
// cannot be read. Windows: the registry's ProcessorNameString; Linux: /proc/cpuinfo; macOS: sysctl.
std::string cpu_model();

// The name in /proc/cpuinfo's text: "model name" (x86), else "Hardware" or "Processor" (ARM), else "".
std::string cpu_model_from_cpuinfo(const std::string& text);

// Trims spaces and tabs at both ends and folds runs of spaces (Windows pads the name with them).
std::string tidy_cpu_name(const std::string& s);

}  // namespace ntr
