#pragma once
#include <string>

// Writes a line where whoever started the program will see it: its redirected output if it has one
// (a script, a test run), otherwise the terminal it was started from. Also goes to the log.
// From a double-click there is nowhere to write, and only the log gets it.
void say(const std::string& line);
