#pragma once
#include <filesystem>

namespace uc {

// The folder UnbridledChaos.exe (or the test program) is in.
std::filesystem::path programFolder();

// The folder shader files are found under, by the name they have in the source tree
// ("modules/mandelbrot/field.hlsl"). A "shaders" folder beside the program wins; otherwise this is the
// project's own src folder, found by walking up from the program, so an edited shader reloads live.
// Empty if neither exists.
std::filesystem::path shaderRoot();

// The user's Documents folder. Empty if Windows cannot say where it is.
std::filesystem::path documentsFolder();
// The user's Pictures folder, likewise.
std::filesystem::path picturesFolder();
// The user's Videos folder, likewise.
std::filesystem::path videosFolder();

}  // namespace uc
