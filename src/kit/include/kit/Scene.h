#pragma once
#include "core/Json.h"
#include "kit/Palette.h"
#include "kit/View.h"

#include <filesystem>
#include <map>
#include <string>

namespace uc {

// Everything needed to draw one picture again: which module, where it is looking, its settings and its
// colours. Bookmarks, exported pictures and the reference tests are all scenes.
struct Scene {
    std::string module;  // a ModuleInfo::id
    View2D view;
    std::map<std::string, double> params;  // the module's own settings, by name
    ColourSettings colour;

    // A setting's value, or the fallback if the scene does not have it.
    double param(const std::string& name, double fallback) const;
};

bool operator==(const Scene& a, const Scene& b);
inline bool operator!=(const Scene& a, const Scene& b) {
    return !(a == b);
}

// As JSON:
//   { "module": "mandelbrot", "view": { "x": -0.75, "y": 0, "height": 2.7 }, "params": { "iterations": 0 },
//     "colour": { "palette": "Ember", "offset": 0, "stretch": 1, "smoothness": 1, "cycle": 0 } }
// "params" and "colour" may be left out, and so may anything inside "colour". Other members are ignored,
// so a file may carry more (a bookmark carries its name).
Json toJson(const Scene& scene);
// False, with the reason in `error`, if the JSON is not a usable scene.
bool fromJson(const Json& json, Scene& scene, std::string& error);

bool saveScene(const std::filesystem::path& file, const Scene& scene);
bool loadScene(const std::filesystem::path& file, Scene& scene, std::string& error);

}  // namespace uc
