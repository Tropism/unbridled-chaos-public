#pragma once
#include <windows.h>

#include <vector>

// Sets a variable of the environment (or clears it, given nothing) for as long as it lives, and
// puts back whatever was there: the whole run of tests may itself have been started with it set.
struct Environment {
    const wchar_t* name;
    std::vector<wchar_t> before;  // empty: it was not set
    Environment(const wchar_t* variable, const wchar_t* value) : name(variable) {
        const DWORD size = GetEnvironmentVariableW(name, nullptr, 0);  // (with the 0 that ends it)
        if (size > 0) {
            before.assign(size, L'\0');
            GetEnvironmentVariableW(name, before.data(), size);
        }
        SetEnvironmentVariableW(name, value);
    }
    ~Environment() { SetEnvironmentVariableW(name, before.empty() ? nullptr : before.data()); }
    Environment(const Environment&) = delete;
    Environment& operator=(const Environment&) = delete;
};
