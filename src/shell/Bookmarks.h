#pragma once
#include "core/Image.h"
#include "kit/Scene.h"

#include <filesystem>
#include <string>
#include <vector>

// One saved view: a scene with a name and a small picture of it.
struct Bookmark {
    std::string id;    // its file's name without ".json": unique within its folder
    std::string name;  // what the user called it
    uc::Scene scene;
    std::filesystem::path thumbnail;  // a PNG beside the scene file; it may be missing
};

// The bookmarks in one folder. Each is two files: <id>.json, an ordinary scene file with one extra member,
// "name" (so it can be opened with --scene or drawn with --render), and <id>.png, its thumbnail.
//
// The user's own bookmarks are one store; a module's built-in places to visit are another, read-only.
class BookmarkStore {
public:
    enum class Order {
        NewestFirst,  // the user's own: ids are made from the time, so the latest id is the latest bookmark
        ByFileName,   // built-in places: in the order their file names sort ("01-...", "02-...")
    };

    // Nothing is read or written until reload(). The folder need not exist yet.
    BookmarkStore(std::filesystem::path folder, Order order, bool readOnly);

    // Reads the folder again. Files that are not usable scenes are skipped (and logged).
    void reload();

    const std::vector<Bookmark>& all() const { return bookmarks_; }
    const Bookmark* find(const std::string& id) const;
    const std::filesystem::path& folder() const { return folder_; }
    bool readOnly() const { return readOnly_; }
    // Goes up whenever the list changes, so whoever holds pictures of the thumbnails knows to look again.
    int version() const { return version_; }

    // A name for the next bookmark that no bookmark here has yet: "View 1", "View 2" and so on.
    std::string freshName() const;

    // Saves a new bookmark. An empty name gets freshName(). The thumbnail may be empty (then there is
    // none). Returns the new bookmark, or null with the reason in `error`.
    const Bookmark* add(const std::string& name, const uc::Scene& scene, const uc::Image& thumbnail, std::string& error);
    bool rename(const std::string& id, const std::string& name, std::string& error);
    // Deletes the bookmark's files. With `toRecycleBin` they go to Windows' Recycle Bin, where they can
    // be got back; otherwise they are deleted outright.
    bool remove(const std::string& id, bool toRecycleBin, std::string& error);

    // A name as it will be stored: no line breaks, no spaces at the ends, at most 60 characters.
    static std::string tidyName(const std::string& name);
    // For whatever else keeps the user's files (their palettes): a file name made from the time, so
    // that names sort in the order the files were made, and a file sent to Windows' Recycle Bin.
    static std::string idForNow();
    static bool recycle(const std::filesystem::path& file);

private:
    bool write(const Bookmark& bookmark, std::string& error) const;

    std::filesystem::path folder_;
    Order order_;
    bool readOnly_;
    std::vector<Bookmark> bookmarks_;
    int version_ = 0;
};
