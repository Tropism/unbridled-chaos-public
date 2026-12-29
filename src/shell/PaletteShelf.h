#pragma once
#include "kit/Palette.h"

#include <filesystem>
#include <string>
#include <vector>

// Every palette there is to choose from, in the order they are listed: the built-in ones, then the
// ones the user has saved (each a small file in one folder), then, last, colours of the user's that
// are on screen or were a moment ago and have not been saved. Those are kept here until other unsaved
// colours take their place, so that stepping on to the next palette does not lose them.
class PaletteShelf {
public:
    enum class Kind { BuiltIn, Saved, Unsaved };

    // Nothing is read until reload(). The folder need not exist yet.
    explicit PaletteShelf(std::filesystem::path folder);
    // Reads the folder again. Files that are not palettes are skipped (and logged).
    void reload();

    const std::vector<uc::Palette>& all() const { return all_; }
    Kind kindOf(size_t index) const;
    // Goes up whenever the list changes.
    int version() const { return version_; }

    // Which of all() these colours are, or -1 if they are colours of the user's that notice() has not seen.
    int indexOf(const uc::ColourSettings& colour) const;
    // Sets the colours to one of all(). The index wraps round: one past the last is the first.
    void choose(int index, uc::ColourSettings& colour) const;
    // To be told the colours on screen, every frame. Colours of the user's that are not saved get a
    // place at the end of the list, so that stepping to another palette does not lose them; the last
    // few are kept. `edited` says the colours were just changed by hand: then they take the place of
    // the unsaved colours they were made from (which go, too, if the change led back to a palette
    // that is built in or saved).
    void notice(const uc::ColourSettings& colour, bool edited = false);
    static constexpr size_t kMostUnsaved = 6;

    bool hasSaved(const std::string& name) const;
    // A name no palette here has yet: "My palette 1", "My palette 2" and so on.
    std::string freshName() const;
    // Saves stops under a name, in place of a saved palette of that name if there is one. False, with
    // the reason, if the name is empty or a built-in palette's, or the file cannot be written.
    bool save(const std::string& name, const std::vector<uc::Palette::Stop>& stops, std::string& error);
    // Deletes a saved palette's file (to the Recycle Bin, or outright).
    bool remove(const std::string& name, bool toRecycleBin, std::string& error);

    // A name as it will be stored: no line breaks, no spaces at the ends, not too long.
    static std::string tidyName(const std::string& name);

private:
    struct Saved {
        std::string id;  // its file's name without ".json"
        uc::Palette palette;
    };
    void rebuild();

    std::filesystem::path folder_;
    std::vector<Saved> saved_;
    std::vector<uc::Palette> unsaved_;  // oldest first
    int shown_ = -1;                    // which of them was on screen at the last notice, or -1
    std::vector<uc::Palette> all_;
    int version_ = 0;
};
