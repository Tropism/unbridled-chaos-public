#pragma once
#include "kit/Notes.h"
#include "kit/Scene.h"

#include <filesystem>
#include <map>
#include <string>
#include <vector>

// Every notes page the program has: the shell's own (src/shell/notes) and each module's
// (src/modules/<name>/notes), read once when the program starts. A page's id is its file's name without
// ".md", and ids are shared by them all: a module's page may link to the shell's and to another module's.
class NotesLibrary {
public:
    // `root` is the folder the shell and the modules are under (the same one shaders are found under).
    void load(const std::filesystem::path& root);

    const uc::NotePage* find(const std::string& id) const;  // null if there is none
    // The pages, in the order of their ids.
    std::vector<const uc::NotePage*> pages() const;
    // What was wrong with the files, if anything: a page that could not be read, two with one name.
    const std::vector<std::string>& problems() const { return problems_; }

    // The scene a "show:" link means, given the part after "show:".
    //   "mandelbrot"                     the module as it opens; `scene` is left with only its module set
    //   "mandelbrot/01-seahorse-valley"  that place of the module's, or a scene of that name in its notes folder
    // False, with the reason in `error`, if there is no such scene.
    bool sceneFor(const std::string& target, uc::Scene& scene, bool& asItOpens, std::string& error) const;

private:
    std::filesystem::path root_;
    std::map<std::string, uc::NotePage> pages_;
    std::vector<std::string> problems_;
};
