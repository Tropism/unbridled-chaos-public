#include "core/CommandLine.h"

#include <windows.h>

#include <shellapi.h>

#include <cmath>
#include <cwchar>
#include <utility>

namespace uc {

CommandLine::CommandLine(std::vector<std::wstring> args) {
    args_.reserve(args.size());
    for (auto& a : args) args_.push_back({std::move(a), false});
}

bool CommandLine::flag(std::wstring_view name) {
    bool found = false;
    for (auto& a : args_) {
        if (!a.used && a.text == name) {
            a.used = true;
            found = true;
        }
    }
    return found;
}

std::optional<std::wstring> CommandLine::value(std::wstring_view name) {
    for (size_t i = 0; i < args_.size(); ++i) {
        if (args_[i].used || args_[i].text != name) continue;
        args_[i].used = true;
        // Another option where the value should be ("--log --windowed") counts as no value.
        if (i + 1 >= args_.size() || args_[i + 1].used || args_[i + 1].text.rfind(L"--", 0) == 0) {
            if (problem_.empty()) problem_ = std::wstring(name) + L" needs a value";
            return std::nullopt;
        }
        args_[i + 1].used = true;
        return args_[i + 1].text;
    }
    return std::nullopt;
}

std::optional<double> CommandLine::number(std::wstring_view name) {
    auto text = value(name);
    if (!text) return std::nullopt;
    wchar_t* end = nullptr;
    double v = std::wcstod(text->c_str(), &end);
    if (text->empty() || *end != L'\0' || !std::isfinite(v)) {
        if (problem_.empty()) problem_ = std::wstring(name) + L" needs a number, not \"" + *text + L"\"";
        return std::nullopt;
    }
    return v;
}

std::optional<CommandLine::Size> CommandLine::size(std::wstring_view name) {
    auto text = value(name);
    if (!text) return std::nullopt;
    Size s;
    wchar_t extra = 0;
    // The trailing %c catches anything after the height ("1280x720px").
    if (swscanf_s(text->c_str(), L"%dx%d%c", &s.width, &s.height, &extra, 1) != 2 || s.width <= 0 || s.height <= 0) {
        if (problem_.empty()) problem_ = std::wstring(name) + L" needs a size like 1280x720, not \"" + *text + L"\"";
        return std::nullopt;
    }
    return s;
}

void CommandLine::fail(const std::wstring& problem) {
    if (problem_.empty()) problem_ = problem;
}

std::vector<std::wstring> CommandLine::unused() const {
    std::vector<std::wstring> left;
    for (const auto& a : args_)
        if (!a.used) left.push_back(a.text);
    return left;
}

std::wstring CommandLine::problem() const {
    if (!problem_.empty()) return problem_;
    auto left = unused();
    if (left.empty()) return L"";
    // Left over, yet the same word was taken once already: an option with a value, given twice.
    for (const auto& a : args_)
        if (a.used && a.text == left.front() && a.text.rfind(L"--", 0) == 0) return L"given more than once: " + left.front();
    return L"unknown argument: " + left.front();
}

std::vector<std::wstring> programArguments() {
    std::vector<std::wstring> args;
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return args;
    for (int i = 1; i < argc; ++i) args.emplace_back(argv[i]);
    LocalFree(argv);
    return args;
}

}  // namespace uc
