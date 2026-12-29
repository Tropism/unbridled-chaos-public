#include "Bookmarks.h"

#include "core/Log.h"
#include "core/Text.h"

#include <windows.h>

#include <shellapi.h>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>

namespace fs = std::filesystem;

namespace {

// Reads one bookmark file. False, with the reason, if it is not a usable scene.
const uintmax_t kLargestBookmarkFile = 1024u * 1024u;

bool readBookmark(const fs::path& file, Bookmark& bookmark, std::string& error) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        error = "can't open " + uc::pathUtf8(file);
        return false;
    }
    // A bookmark is a few hundred bytes. Something enormous under that name is not one, and is not read.
    std::error_code ec;
    const auto bytes = fs::file_size(file, ec);
    if (ec || bytes > kLargestBookmarkFile) {
        error = uc::pathUtf8(file) + " is too big to be a bookmark";
        return false;
    }
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    uc::Json json;
    if (!uc::Json::parse(text, json, error) || !uc::fromJson(json, bookmark.scene, error)) {
        error = uc::pathUtf8(file) + ": " + error;
        return false;
    }
    bookmark.id = uc::pathUtf8(file.stem());
    bookmark.name = BookmarkStore::tidyName(json["name"].asString());
    if (bookmark.name.empty()) bookmark.name = bookmark.id;
    bookmark.thumbnail = fs::path(file).replace_extension(L".png");
    return true;
}

// An id made from the time, so ids sort in the order the bookmarks were made: "20261227-031502-417".
// Universal time, not the clock on the wall, which repeats an hour every autumn.
std::string idForNow() {
    SYSTEMTIME t;
    GetSystemTime(&t);
    char text[40];
    snprintf(text, sizeof(text), "%04d%02d%02d-%02d%02d%02d-%03d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond,
             t.wMilliseconds);
    return text;
}

bool sendToRecycleBin(const fs::path& file) {
    std::wstring from = fs::absolute(file).wstring();
    from.push_back(L'\0');  // the list of files ends with two zeros
    SHFILEOPSTRUCTW op{};
    op.wFunc = FO_DELETE;
    op.pFrom = from.c_str();
    // No questions or progress windows, except one: if this folder has no Recycle Bin (some network
    // folders), Windows asks before deleting for good, since the menu promised the Recycle Bin.
    op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI | FOF_WANTNUKEWARNING;
    return SHFileOperationW(&op) == 0 && !op.fAnyOperationsAborted;
}

}  // namespace

std::string BookmarkStore::idForNow() {
    return ::idForNow();
}

bool BookmarkStore::recycle(const fs::path& file) {
    return sendToRecycleBin(file);
}

BookmarkStore::BookmarkStore(fs::path folder, Order order, bool readOnly)
    : folder_(std::move(folder)), order_(order), readOnly_(readOnly) {}

std::string BookmarkStore::tidyName(const std::string& name) {
    std::string tidy;
    for (unsigned char c : name) tidy.push_back(c < 32 || c == 127 ? ' ' : static_cast<char>(c));
    const size_t first = tidy.find_first_not_of(' ');
    if (first == std::string::npos) return {};
    tidy = tidy.substr(first, tidy.find_last_not_of(' ') - first + 1);
    // At most 60 characters, never cutting one in half (in UTF-8 a character can be several bytes, and
    // the bytes after its first all look like 10xxxxxx).
    size_t characters = 0, end = 0;
    while (end < tidy.size() && characters < 60) {
        ++end;
        while (end < tidy.size() && (static_cast<unsigned char>(tidy[end]) & 0xC0) == 0x80) ++end;
        ++characters;
    }
    tidy.resize(end);
    const size_t last = tidy.find_last_not_of(' ');
    tidy.resize(last == std::string::npos ? 0 : last + 1);
    return tidy;
}

void BookmarkStore::reload() {
    bookmarks_.clear();
    ++version_;
    std::error_code ec;
    if (folder_.empty() || !fs::is_directory(folder_, ec)) return;
    // Stepped by hand with an error code: a folder that cannot be read part-way ends the list, not the program.
    for (fs::directory_iterator it(folder_, ec), end; !ec && it != end; it.increment(ec)) {
        const fs::directory_entry& entry = *it;
        std::error_code entryError;
        if (!entry.is_regular_file(entryError) || entry.path().extension() != L".json") continue;
        Bookmark bookmark;
        std::string error;
        if (readBookmark(entry.path(), bookmark, error))
            bookmarks_.push_back(std::move(bookmark));
        else
            uc::log::warn("bookmarks: skipped %s", error.c_str());
    }
    std::sort(bookmarks_.begin(), bookmarks_.end(),
              [&](const Bookmark& a, const Bookmark& b) { return order_ == Order::NewestFirst ? a.id > b.id : a.id < b.id; });
}

const Bookmark* BookmarkStore::find(const std::string& id) const {
    for (const Bookmark& bookmark : bookmarks_)
        if (bookmark.id == id) return &bookmark;
    return nullptr;
}

std::string BookmarkStore::freshName() const {
    for (int n = 1;; ++n) {
        const std::string name = "View " + std::to_string(n);
        const bool taken = std::any_of(bookmarks_.begin(), bookmarks_.end(), [&](const Bookmark& b) { return b.name == name; });
        if (!taken) return name;
    }
}

bool BookmarkStore::write(const Bookmark& bookmark, std::string& error) const {
    std::error_code ec;
    fs::create_directories(folder_, ec);
    uc::Json json = uc::toJson(bookmark.scene);
    json.set("name", bookmark.name);
    const std::string text = json.write();
    // Written beside the real file and then swapped in, so a crash part-way cannot leave half a bookmark.
    const fs::path file = folder_ / fs::u8path(bookmark.id + ".json");
    const fs::path partial = folder_ / fs::u8path(bookmark.id + ".json.part");
    {
        std::ofstream out(partial, std::ios::binary | std::ios::trunc);
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        out.flush();  // before the check: a full disk shows up only when the bytes really go out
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
    return true;
}

const Bookmark* BookmarkStore::add(const std::string& name, const uc::Scene& scene, const uc::Image& thumbnail, std::string& error) {
    if (readOnly_) {
        error = "these bookmarks cannot be changed";
        return nullptr;
    }
    Bookmark bookmark;
    bookmark.name = tidyName(name);
    if (bookmark.name.empty()) bookmark.name = freshName();
    bookmark.scene = scene;
    // Two bookmarks made in the same millisecond still need different ids.
    const std::string stem = idForNow();
    bookmark.id = stem;
    std::error_code ec;
    for (int n = 2; find(bookmark.id) || fs::exists(folder_ / fs::u8path(bookmark.id + ".json"), ec); ++n)
        bookmark.id = stem + "-" + std::to_string(n);
    bookmark.thumbnail = folder_ / fs::u8path(bookmark.id + ".png");

    if (!write(bookmark, error)) return nullptr;
    // A bookmark without its picture still works, so failing to save the picture is only logged.
    if (thumbnail.width > 0 && !uc::savePng(bookmark.thumbnail, thumbnail))
        uc::log::warn("bookmarks: the thumbnail %s could not be written", uc::pathUtf8(bookmark.thumbnail).c_str());

    const std::string id = bookmark.id;
    bookmarks_.push_back(std::move(bookmark));
    std::sort(bookmarks_.begin(), bookmarks_.end(),
              [&](const Bookmark& a, const Bookmark& b) { return order_ == Order::NewestFirst ? a.id > b.id : a.id < b.id; });
    ++version_;
    return find(id);
}

bool BookmarkStore::rename(const std::string& id, const std::string& name, std::string& error) {
    if (readOnly_) {
        error = "these bookmarks cannot be changed";
        return false;
    }
    const std::string tidy = tidyName(name);
    if (tidy.empty()) {
        error = "a bookmark needs a name";
        return false;
    }
    for (Bookmark& bookmark : bookmarks_) {
        if (bookmark.id != id) continue;
        Bookmark renamed = bookmark;
        renamed.name = tidy;
        if (!write(renamed, error)) return false;
        bookmark.name = tidy;
        ++version_;
        return true;
    }
    error = "there is no such bookmark";
    return false;
}

bool BookmarkStore::remove(const std::string& id, bool toRecycleBin, std::string& error) {
    if (readOnly_) {
        error = "these bookmarks cannot be changed";
        return false;
    }
    const auto found = std::find_if(bookmarks_.begin(), bookmarks_.end(), [&](const Bookmark& b) { return b.id == id; });
    if (found == bookmarks_.end()) {
        error = "there is no such bookmark";
        return false;
    }
    const fs::path file = folder_ / fs::u8path(id + ".json");
    std::error_code ec;
    // A file that is already gone (deleted in Explorer while the app ran) counts as deleted.
    if (fs::exists(file, ec)) {
        if (toRecycleBin)
            sendToRecycleBin(file);
        else
            fs::remove(file, ec);
    }
    if (fs::exists(file, ec)) {
        error = "can't delete " + uc::pathUtf8(file);
        return false;
    }
    // The picture goes the same way; one left behind does no harm.
    if (fs::exists(found->thumbnail, ec)) {
        if (toRecycleBin)
            sendToRecycleBin(found->thumbnail);
        else
            fs::remove(found->thumbnail, ec);
    }
    bookmarks_.erase(found);
    ++version_;
    return true;
}
