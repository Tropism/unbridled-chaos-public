#pragma once
#include <filesystem>
#include <string>
#include <string_view>

namespace uc {

std::string toUtf8(std::wstring_view text);
std::wstring toWide(std::string_view utf8);
std::string pathUtf8(const std::filesystem::path& path);
// Removes the last character of UTF-8 text, however many bytes it takes up.
void removeLastCharacter(std::string& utf8);
// A Windows error code as text: "0x887A0005 (the GPU device was removed)".
std::string hrToString(long hr);

}  // namespace uc
