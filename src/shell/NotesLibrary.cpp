#include "NotesLibrary.h"

#include "core/Log.h"
#include "core/Text.h"

#include <algorithm>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace {

const uintmax_t kLargestPage = 1024u * 1024u;

// A name that is safe to look for as a file: letters, digits, "-" and "_" only.
bool plainName(const std::string& name) {
    if (name.empty()) return false;
    for (const char c : name)
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_')) return false;
    return true;
}

}  // namespace

void NotesLibrary::load(const fs::path& root) {
    root_ = root;
    pages_.clear();
    problems_.clear();
    std::error_code ec;

    std::vector<fs::path> folders;
    folders.push_back(root / L"shell" / L"notes");
    for (fs::directory_iterator it(root / L"modules", ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_directory(ec)) continue;
        const std::wstring name = it->path().filename().wstring();
        if (name.empty() || name[0] == L'_') continue;  // left out of the app, as its module is
        folders.push_back(it->path() / L"notes");
    }
    for (const fs::path& folder : folders) {
        std::vector<fs::path> files;
        for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec))
            if (it->is_regular_file(ec) && it->path().extension() == L".md") files.push_back(it->path());
        ec.clear();
        std::sort(files.begin(), files.end());
        for (const fs::path& file : files) {
            const std::string id = uc::pathUtf8(file.stem());
            const std::string where = uc::pathUtf8(file);
            if (fs::file_size(file, ec) > kLargestPage || ec) {
                problems_.push_back(where + ": too large to be a notes page, or unreadable");
                ec.clear();
                continue;
            }
            std::ifstream in(file, std::ios::binary);
            std::stringstream text;
            text << in.rdbuf();
            uc::NotePage page;
            std::string error;
            if (!in || !uc::parseNote(text.str(), page, error)) {
                problems_.push_back(where + ": " + (error.empty() ? "could not be read" : error));
                continue;
            }
            page.id = id;
            if (!pages_.emplace(id, page).second) problems_.push_back(where + ": there is already a page called \"" + id + "\"");
        }
    }
    for (const std::string& problem : problems_) uc::log::warn("notes: %s", problem.c_str());
    uc::log::info("notes: %d pages", static_cast<int>(pages_.size()));
}

const uc::NotePage* NotesLibrary::find(const std::string& id) const {
    const auto found = pages_.find(id);
    return found == pages_.end() ? nullptr : &found->second;
}

std::vector<const uc::NotePage*> NotesLibrary::pages() const {
    std::vector<const uc::NotePage*> all;
    for (const auto& entry : pages_) all.push_back(&entry.second);
    return all;
}

bool NotesLibrary::sceneFor(const std::string& target, uc::Scene& scene, bool& asItOpens, std::string& error) const {
    const size_t slash = target.find('/');
    const std::string module = target.substr(0, slash);
    const std::string name = slash == std::string::npos ? std::string() : target.substr(slash + 1);
    asItOpens = slash == std::string::npos;
    if (!plainName(module) || (!asItOpens && !plainName(name))) {
        error = "\"" + target + "\" is not a module, or a module and a scene's name";
        return false;
    }
    if (asItOpens) {
        scene = uc::Scene{};
        scene.module = module;
        return true;
    }
    std::error_code ec;
    const fs::path folder = root_ / L"modules" / fs::u8path(module);
    for (const wchar_t* in : {L"places", L"notes"}) {
        const fs::path file = folder / in / fs::u8path(name + ".json");
        if (!fs::is_regular_file(file, ec)) continue;
        if (!uc::loadScene(file, scene, error)) return false;
        if (scene.module != module) {
            error = uc::pathUtf8(file) + " is a scene for \"" + scene.module + "\", not \"" + module + "\"";
            return false;
        }
        return true;
    }
    error = "there is no scene called \"" + name + "\" among the places or the notes of \"" + module + "\"";
    return false;
}
