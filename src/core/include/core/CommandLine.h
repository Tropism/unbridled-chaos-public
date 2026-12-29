#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace uc {

// The program's arguments, taken out one named option at a time. Whatever nobody asked for is left
// in unused(), so a misspelt option is reported instead of ignored.
//     CommandLine args(programArguments());
//     bool windowed = args.flag(L"--windowed");
//     auto seconds = args.number(L"--run-seconds");
//     if (!args.ok()) { ...report args.problem()... }
class CommandLine {
public:
    explicit CommandLine(std::vector<std::wstring> args);  // without the program's own name

    // "--name": true if it was given (giving a flag twice is harmless).
    bool flag(std::wstring_view name);
    // "--name VALUE": the value, if the option was given. A missing value is a problem.
    std::optional<std::wstring> value(std::wstring_view name);
    // "--name 1.5": a problem unless the whole value is an ordinary number (not "inf" or "nan").
    std::optional<double> number(std::wstring_view name);
    // "--name 1280x720": a problem unless both are whole numbers above zero.
    struct Size {
        int width = 0, height = 0;
    };
    std::optional<Size> size(std::wstring_view name);

    // Records a problem the caller found itself ("--run-seconds must be above 0"). The first problem wins.
    void fail(const std::wstring& problem);

    // Arguments no call above has taken, in the order they were given.
    std::vector<std::wstring> unused() const;
    // True while every option asked for was well formed and nothing is left over.
    bool ok() const { return problem_.empty() && unused().empty(); }
    // What is wrong, in words (empty while ok()).
    std::wstring problem() const;

private:
    struct Arg {
        std::wstring text;
        bool used = false;
    };
    std::vector<Arg> args_;
    std::wstring problem_;  // the first malformed option
};

// This process's arguments, without the program name.
std::vector<std::wstring> programArguments();

}  // namespace uc
