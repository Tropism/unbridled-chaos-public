#include "kit/Scene.h"

#include "core/Text.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>

namespace uc {

double Scene::param(const std::string& name, double fallback) const {
    auto found = params.find(name);
    return found == params.end() ? fallback : found->second;
}

bool operator==(const Scene& a, const Scene& b) {
    return a.module == b.module && a.view == b.view && a.params == b.params && a.colour == b.colour;
}

Json toJson(const Scene& scene) {
    Json view = Json::object();
    const Point2D centre = centreOf(scene.view);
    view.set("x", centre.x).set("y", centre.y).set("height", scene.view.height);
    if (!scene.view.origin.isZero()) {
        // A deep view: x and y above are only the nearest doubles. The place itself is written out
        // in decimal, with digits enough to say where it is to far less than a pixel.
        const double depth = scene.view.height > 0.0 ? -std::log10(scene.view.height) : 0.0;
        const int digits = static_cast<int>(std::min(std::max(depth, 0.0) + 25.0, 335.0));
        const BigPoint exact = exactCentre(scene.view);
        Json deep = Json::object();
        deep.set("x", exact.x.decimal(digits)).set("y", exact.y.decimal(digits));
        view.set("deep", deep);
    }
    Json params = Json::object();
    for (const auto& [name, value] : scene.params) params.set(name, value);
    Json colour = Json::object();
    colour.set("palette", scene.colour.palette.empty() ? defaultPalette().name : scene.colour.palette)
        .set("offset", scene.colour.offset)
        .set("stretch", scene.colour.stretch)
        .set("smoothness", scene.colour.smoothness)
        .set("cycle", scene.colour.cycle);
    // (Only a picture that is lit says how, or one whose light has been moved and put out, so
    // that it is found where it was left: the rest are written as they always were.)
    const ColourSettings ordinary;
    if (scene.colour.relief > 0.0) colour.set("relief", scene.colour.relief);
    if (scene.colour.relief > 0.0 || scene.colour.light != ordinary.light || scene.colour.lightHeight != ordinary.lightHeight)
        colour.set("light", scene.colour.light).set("lightHeight", scene.colour.lightHeight);
    if (!scene.colour.stops.empty()) {
        // Colours of the user's own making go with the scene, so that it needs nothing else to be drawn again.
        Json stops = Json::array();
        for (const Palette::Stop& stop : scene.colour.stops) stops.push(stopText(stop));
        colour.set("stops", stops);
    }
    Json json = Json::object();
    json.set("module", scene.module).set("view", view).set("params", params).set("colour", colour);
    return json;
}

bool fromJson(const Json& json, Scene& scene, std::string& error) {
    if (!json.isObject()) {
        error = "a scene must be a JSON object";
        return false;
    }
    Scene read;
    read.module = json["module"].asString();
    if (read.module.empty()) {
        error = "the scene does not say which module it is for (\"module\")";
        return false;
    }
    const Json& view = json["view"];
    if (!view["x"].isNumber() || !view["y"].isNumber() || !view["height"].isNumber()) {
        error = "the scene's \"view\" needs numbers called x, y and height";
        return false;
    }
    read.view = {view["x"].asNumber(), view["y"].asNumber(), view["height"].asNumber()};
    const Json& deep = view["deep"];
    if (!deep.isNull()) {
        // The place to hundreds of digits, as text: the view is then measured from exactly there.
        BigPoint place;
        if (!deep["x"].isString() || !deep["y"].isString() || !BigFixed::fromDecimal(deep["x"].asString(), place.x) ||
            !BigFixed::fromDecimal(deep["y"].asString(), place.y)) {
            error = "the scene's deep view needs x and y written out in digits, in quotes";
            return false;
        }
        read.view.x = read.view.y = 0.0;
        read.view.origin = place;
    }
    if (!(read.view.height > 0.0) || !std::isfinite(read.view.height)) {
        error = "the scene's view height must be above 0";
        return false;
    }
    for (const auto& [name, value] : json["params"].members()) {
        if (!value.isNumber()) {
            error = "the scene's setting \"" + name + "\" is not a number";
            return false;
        }
        read.params[name] = value.asNumber();
    }
    const Json& colour = json["colour"];
    if (!colour.isNull() && !colour.isObject()) {
        error = "the scene's \"colour\" must be an object";
        return false;
    }
    for (const auto& [name, value] : colour.members()) {
        const bool known = name == "offset" || name == "stretch" || name == "smoothness" || name == "cycle" || name == "relief" ||
                           name == "light" || name == "lightHeight";
        if (name == "palette" ? !value.isString() : known && !value.isNumber()) {
            error = "the scene's colour setting \"" + name + "\" is not a " + (name == "palette" ? "name in quotes" : "number");
            return false;
        }
    }
    if (colour["palette"].isString()) read.colour.palette = colour["palette"].asString();
    if (colour["offset"].isNumber()) read.colour.offset = colour["offset"].asNumber();
    if (colour["stretch"].isNumber()) read.colour.stretch = colour["stretch"].asNumber();
    if (colour["smoothness"].isNumber()) read.colour.smoothness = colour["smoothness"].asNumber();
    if (colour["cycle"].isNumber()) read.colour.cycle = colour["cycle"].asNumber();
    if (colour["relief"].isNumber()) read.colour.relief = colour["relief"].asNumber();
    if (colour["light"].isNumber()) read.colour.light = colour["light"].asNumber();
    if (colour["lightHeight"].isNumber()) read.colour.lightHeight = colour["lightHeight"].asNumber();
    if (!colour["stops"].isNull()) {
        if (!colour["stops"].isArray()) {
            error = "the scene's colour \"stops\" must be a list";
            return false;
        }
        for (const Json& item : colour["stops"].items()) {
            Palette::Stop stop;
            if (!item.isString() || !stopFromText(item.asString(), stop)) {
                error = "each of the scene's colour stops must be like \"0.25 #ff8800\": where on the loop, then the colour";
                return false;
            }
            read.colour.stops.push_back(stop);
        }
    }
    read.colour = tidied(read.colour);
    scene = read;
    return true;
}

bool saveScene(const std::filesystem::path& file, const Scene& scene) {
    std::error_code ec;
    if (file.has_parent_path()) std::filesystem::create_directories(file.parent_path(), ec);
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    const std::string text = toJson(scene).write();
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    return static_cast<bool>(out);
}

bool loadScene(const std::filesystem::path& file, Scene& scene, std::string& error) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        error = "can't open " + pathUtf8(file);
        return false;
    }
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    Json json;
    if (!Json::parse(text, json, error)) {
        error = pathUtf8(file) + ", " + error;
        return false;
    }
    if (!fromJson(json, scene, error)) {
        error = pathUtf8(file) + ": " + error;
        return false;
    }
    return true;
}

}  // namespace uc
