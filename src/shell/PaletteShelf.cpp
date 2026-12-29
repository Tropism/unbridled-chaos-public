#include "PaletteShelf.h"

#include "Bookmarks.h"

#include "core/Json.h"
#include "core/Log.h"
#include "core/Text.h"

#include <algorithm>
#include <fstream>
#include <iterator>

namespace fs = std::filesystem;

namespace {

const uintmax_t kLargestPaletteFile = 256u * 1024u;

bool isBuiltIn(const std::string& name) {
    const std::vector<uc::Palette>& all = uc::palettes();
    return std::any_of(all.begin(), all.end(), [&](const uc::Palette& palette) { return palette.name == name; });
}

// Reads one palette file. False, with the reason, if it is not a palette.
bool readPalette(const fs::path& file, uc::Palette& palette, std::string& error) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        error = "can't open " + uc::pathUtf8(file);
        return false;
    }
    std::error_code ec;
    const auto bytes = fs::file_size(file, ec);
    if (ec || bytes > kLargestPaletteFile) {
        error = uc::pathUtf8(file) + " is too big to be a palette";
        return false;
    }
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    uc::Json json;
    if (!uc::Json::parse(text, json, error)) {
        error = uc::pathUtf8(file) + ": " + error;
        return false;
    }
    palette.name = PaletteShelf::tidyName(json["name"].asString());
    palette.stops.clear();
    for (const uc::Json& item : json["stops"].items()) {
        uc::Palette::Stop stop;
        if (!item.isString() || !uc::stopFromText(item.asString(), stop)) {
            error = uc::pathUtf8(file) + ": a colour stop that is not like \"0.25 #ff8800\"";
            return false;
        }
        palette.stops.push_back(stop);
    }
    palette.stops = uc::tidiedStops(palette.stops);
    if (palette.name.empty() || palette.stops.empty()) {
        error = uc::pathUtf8(file) + ": a palette needs a name and at least one colour stop";
        return false;
    }
    return true;
}

}  // namespace

PaletteShelf::PaletteShelf(fs::path folder) : folder_(std::move(folder)) {
    rebuild();
}

std::string PaletteShelf::tidyName(const std::string& name) {
    return BookmarkStore::tidyName(name);
}

void PaletteShelf::reload() {
    saved_.clear();
    std::error_code ec;
    if (!folder_.empty() && fs::is_directory(folder_, ec)) {
        for (fs::directory_iterator it(folder_, ec), end; !ec && it != end; it.increment(ec)) {
            const fs::directory_entry& entry = *it;
            std::error_code entryError;
            if (!entry.is_regular_file(entryError) || entry.path().extension() != L".json") continue;
            Saved one;
            std::string error;
            if (!readPalette(entry.path(), one.palette, error)) {
                uc::log::warn("palettes: skipped %s", error.c_str());
                continue;
            }
            one.id = uc::pathUtf8(entry.path().stem());
            saved_.push_back(std::move(one));
        }
    }
    // In the order they were made. A name can be on the shelf once: a built-in palette's name, or a
    // second file with a name already seen, is passed over (the files are left where they are).
    std::sort(saved_.begin(), saved_.end(), [](const Saved& a, const Saved& b) { return a.id < b.id; });
    std::vector<Saved> kept;
    for (Saved& one : saved_) {
        const bool taken = isBuiltIn(one.palette.name) ||
                           std::any_of(kept.begin(), kept.end(), [&](const Saved& k) { return k.palette.name == one.palette.name; });
        if (taken)
            uc::log::warn("palettes: skipped %s.json: there is already a palette called \"%s\"", one.id.c_str(), one.palette.name.c_str());
        else
            kept.push_back(std::move(one));
    }
    saved_ = std::move(kept);
    rebuild();
}

void PaletteShelf::rebuild() {
    all_ = uc::palettes();
    for (const Saved& one : saved_) all_.push_back(one.palette);
    all_.insert(all_.end(), unsaved_.begin(), unsaved_.end());
    ++version_;
}

PaletteShelf::Kind PaletteShelf::kindOf(size_t index) const {
    const size_t builtIn = uc::palettes().size();
    return index < builtIn ? Kind::BuiltIn : index < builtIn + saved_.size() ? Kind::Saved : Kind::Unsaved;
}

int PaletteShelf::indexOf(const uc::ColourSettings& colour) const {
    const std::vector<uc::Palette>& builtIn = uc::palettes();
    if (colour.stops.empty()) return static_cast<int>(&uc::findPalette(colour.palette) - builtIn.data());
    const std::vector<uc::Palette::Stop> stops = uc::tidiedStops(colour.stops);
    for (size_t i = 0; i < saved_.size(); ++i)
        if (saved_[i].palette.name == colour.palette && saved_[i].palette.stops == stops) return static_cast<int>(builtIn.size() + i);
    for (size_t i = 0; i < unsaved_.size(); ++i)
        if (unsaved_[i].stops == stops) return static_cast<int>(builtIn.size() + saved_.size() + i);
    return -1;
}

void PaletteShelf::choose(int index, uc::ColourSettings& colour) const {
    const int count = static_cast<int>(all_.size());
    const size_t which = static_cast<size_t>(((index % count) + count) % count);
    colour.palette = all_[which].name;
    if (kindOf(which) == Kind::BuiltIn)
        colour.stops.clear();
    else
        colour.stops = all_[which].stops;
}

void PaletteShelf::notice(const uc::ColourSettings& colour, bool edited) {
    const int before = shown_ >= 0 && shown_ < static_cast<int>(unsaved_.size()) ? shown_ : -1;
    shown_ = -1;
    const uc::Palette now = uc::paletteFor(colour);
    const bool kept = colour.stops.empty() || std::any_of(saved_.begin(), saved_.end(), [&](const Saved& one) {
                          return one.palette.name == now.name && one.palette.stops == now.stops;
                      });
    if (kept) {
        // Built in or saved: nothing to look after. Colours changed by hand back into such a palette
        // (the editor's "Undo changes", a name typed back) leave no unsaved copy behind.
        if (edited && before >= 0) {
            unsaved_.erase(unsaved_.begin() + before);
            rebuild();
        }
        return;
    }
    for (size_t i = 0; i < unsaved_.size(); ++i) {
        if (unsaved_[i].stops != now.stops) continue;
        shown_ = static_cast<int>(i);
        if (unsaved_[i].name != now.name) {
            unsaved_[i].name = now.name;
            rebuild();
        }
        return;
    }
    if (edited && before >= 0) {
        unsaved_[static_cast<size_t>(before)] = now;
        shown_ = before;
    } else {
        // Colours from elsewhere (a bookmark, a saved palette just deleted) or the first change to a
        // palette: a place of their own. The oldest goes when there are too many.
        unsaved_.push_back(now);
        if (unsaved_.size() > kMostUnsaved) unsaved_.erase(unsaved_.begin());
        shown_ = static_cast<int>(unsaved_.size()) - 1;
    }
    rebuild();
}

bool PaletteShelf::hasSaved(const std::string& name) const {
    return std::any_of(saved_.begin(), saved_.end(), [&](const Saved& one) { return one.palette.name == name; });
}

std::string PaletteShelf::freshName() const {
    for (int n = 1;; ++n) {
        const std::string name = "My palette " + std::to_string(n);
        if (!hasSaved(name) && !isBuiltIn(name)) return name;
    }
}

bool PaletteShelf::save(const std::string& name, const std::vector<uc::Palette::Stop>& stops, std::string& error) {
    Saved one;
    one.palette.name = tidyName(name);
    one.palette.stops = uc::tidiedStops(stops);
    if (one.palette.name.empty()) {
        error = "it needs a name";
        return false;
    }
    if (isBuiltIn(one.palette.name)) {
        error = "\"" + one.palette.name + "\" is the name of a built-in palette, so it needs another";
        return false;
    }
    if (one.palette.stops.empty()) {
        error = "there are no colours to save";
        return false;
    }
    // A saved palette of this name is replaced: its file is written again.
    const auto found = std::find_if(saved_.begin(), saved_.end(), [&](const Saved& s) { return s.palette.name == one.palette.name; });
    std::error_code ec;
    if (found != saved_.end()) {
        one.id = found->id;
    } else {
        // A file name made from the time; two palettes saved in the same thousandth of a second
        // (or a file left there by hand) must not share one.
        const std::string stem = BookmarkStore::idForNow();
        one.id = stem;
        for (int n = 2; fs::exists(folder_ / fs::u8path(one.id + ".json"), ec); ++n) one.id = stem + "-" + std::to_string(n);
    }

    uc::Json json = uc::Json::object();
    uc::Json list = uc::Json::array();
    for (const uc::Palette::Stop& stop : one.palette.stops) list.push(uc::stopText(stop));
    json.set("name", one.palette.name).set("stops", list);
    const std::string text = json.write();
    fs::create_directories(folder_, ec);
    // Written beside the real file and then swapped in, so a crash part-way cannot leave half a palette.
    const fs::path file = folder_ / fs::u8path(one.id + ".json");
    const fs::path partial = folder_ / fs::u8path(one.id + ".json.part");
    {
        std::ofstream out(partial, std::ios::binary | std::ios::trunc);
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        out.flush();
        if (!out) {
            error = "can't write to " + uc::pathUtf8(folder_);
            fs::remove(partial, ec);
            return false;
        }
    }
    fs::rename(partial, file, ec);
    if (ec) {
        error = "can't write " + uc::pathUtf8(file);
        fs::remove(partial, ec);
        return false;
    }
    // Colours that were waiting unsaved under this name, or are these very colours, are the saved ones now.
    unsaved_.erase(
        std::remove_if(unsaved_.begin(), unsaved_.end(),
                       [&](const uc::Palette& waiting) { return waiting.stops == one.palette.stops || waiting.name == one.palette.name; }),
        unsaved_.end());
    shown_ = -1;
    if (found != saved_.end())
        *found = one;
    else
        saved_.push_back(one);
    rebuild();
    return true;
}

bool PaletteShelf::remove(const std::string& name, bool toRecycleBin, std::string& error) {
    const auto found = std::find_if(saved_.begin(), saved_.end(), [&](const Saved& s) { return s.palette.name == name; });
    if (found == saved_.end()) {
        error = "there is no saved palette called \"" + name + "\"";
        return false;
    }
    const fs::path file = folder_ / fs::u8path(found->id + ".json");
    std::error_code ec;
    // A file that is already gone (deleted in Explorer while the app ran) counts as deleted.
    if (fs::exists(file, ec)) {
        if (toRecycleBin)
            BookmarkStore::recycle(file);
        else
            fs::remove(file, ec);
    }
    if (fs::exists(file, ec)) {
        error = "can't delete " + uc::pathUtf8(file);
        return false;
    }
    saved_.erase(found);
    rebuild();
    return true;
}
