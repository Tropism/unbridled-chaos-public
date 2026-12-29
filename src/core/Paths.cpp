#include "core/Paths.h"

#include <windows.h>

#include <shlobj.h>

#include <string>

namespace fs = std::filesystem;

namespace uc {

fs::path programFolder() {
    std::wstring path(MAX_PATH, L'\0');
    for (;;) {
        DWORD n = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
        if (n < path.size()) {
            path.resize(n);
            break;
        }
        path.resize(path.size() * 2);  // the path was cut short: try again with more room
    }
    return fs::path(path).parent_path();
}

fs::path shaderRoot() {
    std::error_code ec;
    fs::path folder = programFolder();
    if (fs::is_directory(folder / L"shaders", ec)) return folder / L"shaders";
    for (int up = 0; up < 6 && !folder.empty(); ++up) {
        if (fs::is_directory(folder / L"src" / L"kit", ec) && fs::is_directory(folder / L"src" / L"modules", ec)) return folder / L"src";
        fs::path parent = folder.parent_path();
        if (parent == folder) break;
        folder = parent;
    }
    return {};
}

fs::path documentsFolder() {
    PWSTR found = nullptr;
    fs::path folder;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, KF_FLAG_DEFAULT, nullptr, &found))) folder = found;
    CoTaskMemFree(found);
    return folder;
}

fs::path picturesFolder() {
    PWSTR found = nullptr;
    fs::path folder;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Pictures, KF_FLAG_DEFAULT, nullptr, &found))) folder = found;
    CoTaskMemFree(found);
    return folder;
}

fs::path videosFolder() {
    PWSTR found = nullptr;
    fs::path folder;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Videos, KF_FLAG_DEFAULT, nullptr, &found))) folder = found;
    CoTaskMemFree(found);
    return folder;
}

}  // namespace uc
