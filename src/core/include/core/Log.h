#pragma once
#include <filesystem>

// Writes timestamped lines to the log file (and the debugger output). printf-style formatting.
// Every line has the user's own folder (C:\Users\<name>) written as %USERPROFILE%: logs get attached
// to reports anyone can read, and that folder's name is usually the person's.
namespace uc::log {
// (`carryOn`: add to the file as it stands, for a run that takes over from another.)
bool init(const std::filesystem::path& file, bool carryOn = false);
void shutdown();
// The file being written to (empty before init, and when it could not be opened).
std::filesystem::path file();
// Where the log of the run before this one is kept: beside `file`, with ".previous" before its ending.
std::filesystem::path previous(const std::filesystem::path& file);
void info(const char* fmt, ...);
void warn(const char* fmt, ...);
void error(const char* fmt, ...);
}  // namespace uc::log
