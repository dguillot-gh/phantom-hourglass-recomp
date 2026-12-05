// "Report a bug" (PC): one text file with what a report needs -- the program's version and commit, the ROM's release
// and SHA-1 (never the ROM), the system, GPU and driver, settings.ini, the game build's logs and the end of log.txt
// (log_file.hpp) -- saved in the data folder as bug-report-<date>.txt. Then the folder opens, and GitHub's "new issue"
// page with a short summary filled in, asking the player to attach the file. The phone's is BugReport.java.
#pragma once

#include <filesystem>
#include <string>

namespace ntr {

struct BugReportInfo {
    std::filesystem::path data_dir;
    std::string rom_code;     // "AZEE"
    std::string rom_release;  // the known dump's description
    std::string rom_sha1;
    std::string renderer;     // the renderer chosen, in short ("GPU 4x")
};

// Writes <data>/bug-report-<date>.txt; its path, or "" with `error`.
std::filesystem::path write_bug_report(const BugReportInfo& info, std::string& error);

// Opens the data folder and GitHub's new-issue page; false with `error` when it cannot.
bool open_bug_report(const std::filesystem::path& report, const BugReportInfo& info, std::string& error);

}  // namespace ntr
