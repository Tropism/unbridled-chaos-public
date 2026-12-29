#include "core/Json.h"
#include "core/Paths.h"
#include "core/Text.h"
#include "kit/Scene.h"

#include "doctest.h"

#include <cmath>
#include <filesystem>
#include <string>

using uc::Json;

namespace {

Json parsed(const std::string& text) {
    Json json;
    std::string error;
    const bool ok = Json::parse(text, json, error);
    CAPTURE(error);
    REQUIRE(ok);
    return json;
}

std::string errorFrom(const std::string& text) {
    Json json;
    std::string error;
    CHECK_FALSE(Json::parse(text, json, error));
    CHECK(json.isNull());
    return error;
}

}  // namespace

TEST_CASE("json: reads every kind of value") {
    const Json json = parsed(R"({ "name": "a \"b\"\n\u00e9", "n": -1.5e3, "yes": true, "no": false, "nothing": null,
                                  "list": [1, 2, [3]], "inner": { "x": 1 } })");
    CHECK(json["name"].asString() == "a \"b\"\n\xC3\xA9");
    CHECK(json["n"].asNumber() == -1500.0);
    CHECK(json["yes"].asBool() == true);
    CHECK(json["no"].asBool(true) == false);
    CHECK(json["nothing"].isNull());
    CHECK(json.has("nothing"));
    CHECK_FALSE(json.has("absent"));
    REQUIRE(json["list"].items().size() == 3);
    CHECK(json["list"].items()[2].items()[0].asNumber() == 3.0);
    CHECK(json["inner"]["x"].asNumber() == 1.0);
}

TEST_CASE("json: asking for something that is not there gives the fallback, never a crash") {
    const Json json = parsed(R"({ "text": "hello" })");
    CHECK(json["absent"].isNull());
    CHECK(json["absent"]["deeper"]["still"].asNumber(7.0) == 7.0);
    CHECK(json["text"].asNumber(3.0) == 3.0);
    CHECK(json["text"]["x"].asString().empty());
    CHECK(json["absent"].items().empty());
}

TEST_CASE("json: numbers come back exactly as they were written") {
    for (double value : {0.0, 1.0, -0.75, 0.1, 1.0 / 3.0, -0.743643887037151, 0.131825904205330, 2.7e-13, 6.02214076e23, 1e-300,
                         123456789012345678.0, 5e-324}) {
        CAPTURE(value);
        Json object = Json::object();
        object.set("v", value);
        const Json back = parsed(object.write());
        CHECK(back["v"].asNumber() == value);  // bit for bit, not approximately
    }
}

TEST_CASE("json: what is written reads back the same, in the same order") {
    Json list = Json::array();
    list.push(1).push("two").push(Json());
    Json object = Json::object();
    object.set("zebra", 1).set("apple", list).set("empty list", Json::array()).set("empty object", Json::object());
    object.set("zebra", 2);  // replaces, keeping its place

    const Json back = parsed(object.write());
    REQUIRE(back.members().size() == 4);
    CHECK(back.members()[0].first == "zebra");
    CHECK(back.members()[1].first == "apple");
    CHECK(back["zebra"].asNumber() == 2.0);
    CHECK(back["apple"].items().size() == 3);
    CHECK(back["apple"].items()[1].asString() == "two");
    CHECK(back["empty list"].isArray());
    CHECK(back["empty object"].isObject());
    CHECK(back.write() == object.write());
}

TEST_CASE("json: broken text is refused, with the line it broke on") {
    CHECK(errorFrom("") == "line 1: unexpected end");
    CHECK(errorFrom("{ \"a\": 1,\n\n  \"b\" 2 }") == "line 3: expected : after a name");
    CHECK(errorFrom("[1, 2") == "line 1: expected , or ] in a list");
    CHECK(errorFrom("{ \"a\": 1 } extra") == "line 1: unexpected text after the end");
    CHECK(errorFrom("\"no end") == "line 1: a string is missing its closing quote");
    CHECK(errorFrom("{ \"a\": 1e999 }") == "line 1: not a number");
    CHECK(errorFrom("{ \"a\": tru }") == "line 1: expected a value");
    CHECK(errorFrom("{ a: 1 }") == "line 1: expected a name in quotes");
    CHECK(errorFrom(std::string(200, '[')) == "line 1: nested too deeply");
}

TEST_CASE("scene: a scene survives being saved and loaded, to the last digit") {
    uc::Scene scene;
    scene.module = "mandelbrot";
    scene.view = {-0.743643887037151, 0.131825904205330, 3.1e-12};
    scene.params["iterations"] = 12000.0;
    scene.params["power"] = 2.5;

    const std::filesystem::path file = uc::programFolder() / "test-output" / "scene-round-trip.json";
    REQUIRE(uc::saveScene(file, scene));
    uc::Scene back;
    std::string error;
    const bool loaded = uc::loadScene(file, back, error);
    CAPTURE(error);
    REQUIRE(loaded);
    CHECK(back == scene);
}

TEST_CASE("scene: a file that is not a usable scene is refused with a reason") {
    auto reasonFor = [](const std::string& text) {
        uc::Scene scene;
        scene.module = "untouched";
        std::string error;
        CHECK_FALSE(uc::fromJson(parsed(text), scene, error));
        CHECK(scene.module == "untouched");  // a failed read leaves the scene alone
        return error;
    };
    CHECK(reasonFor("[]") == "a scene must be a JSON object");
    CHECK(reasonFor(R"({ "view": { "x": 0, "y": 0, "height": 1 } })") == "the scene does not say which module it is for (\"module\")");
    CHECK(reasonFor(R"({ "module": "m", "view": { "x": 0, "height": 1 } })") ==
          "the scene's \"view\" needs numbers called x, y and height");
    CHECK(reasonFor(R"({ "module": "m", "view": { "x": 0, "y": 0, "height": 0 } })") == "the scene's view height must be above 0");
    CHECK(reasonFor(R"({ "module": "m", "view": { "x": 0, "y": 0, "height": -2 } })") == "the scene's view height must be above 0");
    CHECK(reasonFor(R"({ "module": "m", "view": { "x": 0, "y": 0, "height": 1 }, "params": { "n": "ten" } })") ==
          "the scene's setting \"n\" is not a number");

    uc::Scene scene;
    std::string error;
    CHECK_FALSE(uc::loadScene(uc::programFolder() / "no-such-scene.json", scene, error));
    CHECK(error.find("can't open") == 0);
}

TEST_CASE("scene: settings are optional, and a missing one gives the fallback") {
    uc::Scene scene;
    std::string error;
    REQUIRE(uc::fromJson(parsed(R"({ "module": "m", "view": { "x": 1, "y": 2, "height": 3 } })"), scene, error));
    CHECK(scene.params.empty());
    CHECK(scene.param("iterations", 42.0) == 42.0);
    CHECK(scene.view == uc::View2D{1.0, 2.0, 3.0});
}

TEST_CASE("json: a file saved with a byte-order mark at its start (as Notepad does) still reads") {
    const Json json = parsed("\xEF\xBB\xBF{ \"a\": 1 }");
    CHECK(json["a"].asNumber() == 1.0);
    CHECK(errorFrom("\xEF\xBB\xBF") == "line 1: unexpected end");
}

TEST_CASE("scene: colours are part of a scene; a file without them gets the ordinary ones") {
    uc::Scene scene;
    std::string error;
    REQUIRE(uc::fromJson(parsed(R"({ "module": "m", "view": { "x": 1, "y": 2, "height": 3 } })"), scene, error));
    CHECK(scene.colour == uc::ColourSettings{});
    CHECK(uc::findPalette(scene.colour.palette).name == uc::defaultPalette().name);

    REQUIRE(uc::fromJson(parsed(R"({ "module": "m", "view": { "x": 1, "y": 2, "height": 3 },
                                     "colour": { "palette": "Ember", "offset": 0.25, "stretch": 4, "smoothness": 0.5, "cycle": -0.5 } })"),
                         scene, error));
    CHECK(scene.colour.palette == "Ember");
    CHECK(scene.colour.offset == 0.25);
    CHECK(scene.colour.stretch == 4.0);
    CHECK(scene.colour.smoothness == 0.5);
    CHECK(scene.colour.cycle == -0.5);

    // Written out and read back, nothing changes.
    uc::Scene back;
    REQUIRE(uc::fromJson(parsed(uc::toJson(scene).write()), back, error));
    CHECK(back == scene);
    // A picture that is not lit says nothing of a light; one that is lit says where it stands.
    CHECK(uc::toJson(scene).write().find("relief") == std::string::npos);
    scene.colour.relief = 0.7;
    scene.colour.light = 200.0;
    scene.colour.lightHeight = 25.0;
    CHECK(uc::toJson(scene).write().find("lightHeight") != std::string::npos);
    REQUIRE(uc::fromJson(parsed(uc::toJson(scene).write()), back, error));
    CHECK(back == scene);
    CHECK(back.colour.relief == 0.7);
    CHECK(back.colour.light == 200.0);
    CHECK(back.colour.lightHeight == 25.0);
    CHECK_FALSE(
        uc::fromJson(parsed(R"({ "module": "m", "view": { "x": 1, "y": 2, "height": 3 }, "colour": { "relief": "high" } })"), back, error));
    // A light moved and then put out is found where it was left.
    scene.colour.relief = 0.0;
    CHECK(uc::toJson(scene).write().find("relief") == std::string::npos);
    REQUIRE(uc::fromJson(parsed(uc::toJson(scene).write()), back, error));
    CHECK(back == scene);
    CHECK(back.colour.light == 200.0);
    CHECK(back.colour.lightHeight == 25.0);

    // Part of it may be given; numbers out of range are brought in; a palette this version lacks falls
    // back to the first when used, but its name is kept in the scene.
    REQUIRE(uc::fromJson(parsed(R"({ "module": "m", "view": { "x": 1, "y": 2, "height": 3 },
                                     "colour": { "palette": "From the future", "offset": 3.75, "stretch": 1e9, "smoothness": -2 } })"),
                         scene, error));
    CHECK(scene.colour.palette == "From the future");
    CHECK(&uc::findPalette(scene.colour.palette) == &uc::defaultPalette());
    CHECK(scene.colour.offset == 0.75);
    CHECK(scene.colour.stretch == uc::ColourSettings::kWidest);
    CHECK(scene.colour.smoothness == 0.0);
    CHECK(scene.colour.cycle == 0.0);

    CHECK_FALSE(uc::fromJson(parsed(R"({ "module": "m", "view": { "x": 1, "y": 2, "height": 3 }, "colour": 7 })"), scene, error));
    CHECK(error == "the scene's \"colour\" must be an object");

    // Colours of the user's own making travel with the scene, exactly.
    uc::Scene own;
    own.module = "m";
    own.view = {1.0, 2.0, 3.0};
    own.colour.palette = "Sunset over water";
    own.colour.stops = {{0.0, 10, 20, 30}, {1.0 / 3.0, 255, 128, 0}, {0.75, 0, 0, 0}};
    REQUIRE(uc::fromJson(parsed(uc::toJson(own).write()), back, error));
    CHECK(back == own);
    CHECK(back.colour.stops.size() == 3);
    CHECK(back.colour.stops[1].at == 1.0 / 3.0);
    // Stops in any order and out of range are put right; stops that are not stops are refused.
    REQUIRE(uc::fromJson(parsed(R"({ "module": "m", "view": { "x": 1, "y": 2, "height": 3 },
                                     "colour": { "palette": "Mine", "stops": ["1.5 #FF0000", "0.25 #00ff00"] } })"),
                         scene, error));
    REQUIRE(scene.colour.stops.size() == 2);
    CHECK(scene.colour.stops[0].at == 0.25);
    CHECK(scene.colour.stops[0].green == 255);
    CHECK(scene.colour.stops[1].at == 0.5);
    CHECK(scene.colour.stops[1].red == 255);
    CHECK_FALSE(
        uc::fromJson(parsed(R"({ "module": "m", "view": { "x": 1, "y": 2, "height": 3 }, "colour": { "stops": "red" } })"), scene, error));
    CHECK_FALSE(uc::fromJson(parsed(R"({ "module": "m", "view": { "x": 1, "y": 2, "height": 3 }, "colour": { "stops": ["0.5 red"] } })"),
                             scene, error));
    CHECK_FALSE(
        uc::fromJson(parsed(R"({ "module": "m", "view": { "x": 1, "y": 2, "height": 3 }, "colour": { "stops": [0.5] } })"), scene, error));
    CHECK_FALSE(uc::fromJson(parsed(R"({ "module": "m", "view": { "x": 1, "y": 2, "height": 3 }, "colour": { "stretch": "wide" } })"),
                             scene, error));
    CHECK(error == "the scene's colour setting \"stretch\" is not a number");
    CHECK_FALSE(
        uc::fromJson(parsed(R"({ "module": "m", "view": { "x": 1, "y": 2, "height": 3 }, "colour": { "palette": 3 } })"), scene, error));
    CHECK(error == "the scene's colour setting \"palette\" is not a name in quotes");
}

TEST_CASE("text: removing the last character takes all of its bytes") {
    auto without = [](std::string text) {
        uc::removeLastCharacter(text);
        return text;
    };
    CHECK(without("abc") == "ab");
    CHECK(without("a") == "");
    CHECK(without("") == "");
    CHECK(without("caf\xC3\xA9") == "caf");      // two bytes
    CHECK(without("a\xE2\x80\xA6") == "a");      // three: an ellipsis
    CHECK(without("a\xF0\x9F\x8C\x80") == "a");  // four: an emoji
    CHECK(without("\xF0\x9F\x8C\x80\xC3\xA9") == "\xF0\x9F\x8C\x80");
    CHECK(without("\x80\x80") == "");  // broken text does not loop or crash
}

TEST_CASE("colour settings: an offset a hair below nought wraps to nought, never to one") {
    uc::ColourSettings colour;
    colour.offset = -1e-17;
    CHECK(uc::tidied(colour).offset == 0.0);
    colour.offset = -0.25;
    CHECK(uc::tidied(colour).offset == 0.75);
    colour.offset = 1.0;
    CHECK(uc::tidied(colour).offset == 0.0);
}

TEST_CASE("scene: a deep view's place is written out in digits and read back to far below a pixel") {
    uc::Scene scene;
    scene.module = "mandelbrot";
    scene.view = {3e-203, -2e-203, 1e-200};
    scene.view.origin = {uc::BigFixed(-0.7436438870371587) + uc::BigFixed(1.2345e-150),
                         uc::BigFixed(0.1318259042053119) + uc::BigFixed(-9e-199)};
    const std::string text = uc::toJson(scene).write();
    CHECK(text.find("\"deep\"") != std::string::npos);

    uc::Json json;
    std::string error;
    REQUIRE(uc::Json::parse(text, json, error));
    uc::Scene read;
    REQUIRE(uc::fromJson(json, read, error));
    CHECK(read.view.height == 1e-200);
    const uc::BigPoint before = uc::exactCentre(scene.view), after = uc::exactCentre(read.view);
    CHECK(std::fabs((after.x - before.x).toDouble()) < 1e-220);
    CHECK(std::fabs((after.y - before.y).toDouble()) < 1e-220);
    // The plain x and y are still there, for anything that reads only those.
    CHECK(json["view"]["x"].asNumber() == doctest::Approx(-0.7436438870371587));
    // A file that is opened and saved again is the same file, to the last digit, however often.
    const std::string second = uc::toJson(read).write();
    CHECK(second == text);
    REQUIRE(uc::Json::parse(second, json, error));
    uc::Scene readAgain;
    REQUIRE(uc::fromJson(json, readAgain, error));
    CHECK(uc::toJson(readAgain).write() == text);
    CHECK(readAgain.view == read.view);

    // A shallow view has no such thing, and reads exactly as it always did.
    scene.view = {-0.75, 0.25, 2.7};
    const uc::Json plain = uc::toJson(scene);
    CHECK(plain["view"]["deep"].isNull());
    REQUIRE(uc::fromJson(plain, read, error));
    CHECK(read.view == scene.view);
    CHECK(read.view.origin.isZero());

    // A deep place that is not digits is refused.
    for (const char* bad : {R"({"module":"m","view":{"x":0,"y":0,"height":1e-50,"deep":{"x":"0.5","y":7}}})",
                            R"({"module":"m","view":{"x":0,"y":0,"height":1e-50,"deep":{"x":"half","y":"0"}}})",
                            R"({"module":"m","view":{"x":0,"y":0,"height":1e-50,"deep":"0.5"}})"}) {
        CAPTURE(bad);
        REQUIRE(uc::Json::parse(bad, json, error));
        CHECK_FALSE(uc::fromJson(json, read, error));
        CHECK(error.find("deep") != std::string::npos);
    }
}
