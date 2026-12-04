// The program's log file: everything it prints (stdout, stderr and SDL's log) also goes to <data>/log.txt, a small
// rotating file (over about 1 MB it becomes log.old.txt and a new log.txt starts), so a player can send it in a bug
// report (bug_report.cpp on the PC, BugReport.java on the phone). Before, the PC exe's output went nowhere (a GUI
// program) and the phone's to logcat only; the phone still gets logcat too, and a PC started from a console still
// prints there.
#pragma once

#include <filesystem>
#include <string>

namespace ntr::log {

// Starts the log in `dir` (the data folder). The lines printed before this are kept and written first.
void start(const std::filesystem::path& dir);

// The last `max_bytes` of the log (log.old.txt then log.txt), cut at a line start. "" before start().
std::string tail(size_t max_bytes);

// Remembers the GPU and driver (OpenGL's version and renderer strings) for the bug report: <data>/gpu.txt.
void set_gpu(const std::string& text);

}  // namespace ntr::log
