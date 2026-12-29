#include "core/Log.h"

#include <windows.h>

#include <share.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>

namespace {
FILE* g_file = nullptr;
std::filesystem::path g_path;
// The user's own folder (C:\Users\<name>). A log is attached to reports anyone can
// read, and that folder's name is usually the person's: it is written as %USERPROFILE% instead.
std::string g_home;

bool sameLetter(char a, char b) {
    const auto plain = [](char c) { return c == '/' ? '\\' : (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; };
    return plain(a) == plain(b);
}

// `message` with every mention of the user's own folder, however it is spelt, replaced.
void hideHome(char* message, size_t room) {
    if (g_home.size() < 4) return;
    std::string out;
    const size_t length = strlen(message);
    for (size_t i = 0; i < length;) {
        size_t n = 0;
        while (n < g_home.size() && i + n < length && sameLetter(message[i + n], g_home[n])) ++n;
        // (Only as a whole folder name: C:\Users\Ann is not hidden in C:\Users\Anna.)
        const char after = i + n < length ? message[i + n] : '\0';
        const bool whole = after == '\0' || strchr("\\/\"' :,;).]>|\n\t", after) != nullptr;
        if (n == g_home.size() && whole) {
            out += "%USERPROFILE%";
            i += n;
        } else {
            out += message[i++];
        }
    }
    snprintf(message, room, "%s", out.c_str());
}
std::mutex g_mutex;
LARGE_INTEGER g_start{};
LARGE_INTEGER g_freq{};

void write(const char* level, const char* fmt, va_list args) {
    char message[4096];
    vsnprintf(message, sizeof(message), fmt, args);

    std::lock_guard<std::mutex> lock(g_mutex);
    hideHome(message, sizeof(message));

    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    double seconds = g_freq.QuadPart ? double(now.QuadPart - g_start.QuadPart) / double(g_freq.QuadPart) : 0.0;

    char line[4200];
    snprintf(line, sizeof(line), "[%9.3f] %-5s %s\n", seconds, level, message);

    OutputDebugStringA(line);
    if (g_file) {
        fputs(line, g_file);
        fflush(g_file);
    }
}
}  // namespace

namespace uc::log {

bool init(const std::filesystem::path& file, bool carryOn) {
    QueryPerformanceFrequency(&g_freq);
    QueryPerformanceCounter(&g_start);
    std::lock_guard<std::mutex> lock(g_mutex);
    {
        wchar_t home[MAX_PATH] = {};
        const DWORD got = GetEnvironmentVariableW(L"USERPROFILE", home, MAX_PATH);
        char plain[MAX_PATH * 3] = {};
        g_home.clear();
        if (got > 0 && got < MAX_PATH && WideCharToMultiByte(CP_UTF8, 0, home, -1, plain, sizeof(plain), nullptr, nullptr) > 0)
            g_home = plain;
        while (!g_home.empty() && (g_home.back() == '\\' || g_home.back() == '/')) g_home.pop_back();
    }
    if (g_file) fclose(g_file);
    // The run before this one is kept under another name: a program that stopped for some fault
    // is usually started again before anyone thinks of its log, and that would wipe what it said.
    // (If it cannot be moved, because another copy of the program has it open, it is written over as before.)
    if (!carryOn) MoveFileExW(file.c_str(), previous(file).c_str(), MOVEFILE_REPLACE_EXISTING);
    // Shared so the log can be read while the app is running.
    g_file = _wfsopen(file.c_str(), carryOn ? L"a" : L"w", _SH_DENYNO);
    g_path = g_file ? file : std::filesystem::path();
    return g_file != nullptr;
}

std::filesystem::path previous(const std::filesystem::path& file) {
    std::filesystem::path kept = file;
    kept.replace_extension();
    kept += L".previous";
    kept += file.extension();
    return kept;
}

std::filesystem::path file() {
    return g_path;
}

void shutdown() {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_file) {
        fclose(g_file);
        g_file = nullptr;
    }
}

void info(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    write("info", fmt, args);
    va_end(args);
}

void warn(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    write("warn", fmt, args);
    va_end(args);
}

void error(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    write("ERROR", fmt, args);
    va_end(args);
}

}  // namespace uc::log
