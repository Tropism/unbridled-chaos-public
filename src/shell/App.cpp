#include "App.h"

#include "Backdrop.h"
#include "Bookmarks.h"
#include "Console.h"
#include "NotesLibrary.h"
#include "PanelFade.h"
#include "PictureSaver.h"
#include "Ui.h"
#include "Undo.h"
#include "VideoSaver.h"
#include "Wander.h"

#include "core/CommandLine.h"
#include "core/Gpu.h"
#include "core/Image.h"
#include "core/Log.h"
#include "core/Paths.h"
#include "core/Shaders.h"
#include "core/Text.h"
#include "core/Version.h"
#include "core/Window.h"
#include "kit/Export.h"
#include "kit/Journey.h"
#include "kit/Module.h"
#include "kit/View.h"
#include "kit/ViewHistory.h"

#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cwctype>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

// ---- How the controls feel. These are the numbers to tune. ----
// One notch of the wheel: the view becomes this fraction of its height (zooming in).
const double kWheelStep = 0.8;
// Holding + or -: the view's height is multiplied by this every second.
const double kKeyZoomPerSecond = 0.2;
// + or - pressed with the pointer over a thing the wheel would change: the keys are the wheel
// there (for a mouse that has none). One notch at the press, and, held this long, this many a second.
const double kKeyRepeatDelay = 0.35;
const double kKeyNotchesPerSecond = 8.0;
// Dragging with both mouse buttons held: this many pixels up or down are one notch of the wheel.
const double kChordPixelsPerNotch = 24.0;
// Holding an arrow key: the view moves this many of its own heights every second.
const double kKeyPanPerSecond = 0.9;
// [ and ]: the iteration limit is divided or multiplied by this.
const double kIterationStep = 1.5;
// How far out you can zoom, as a multiple of the opening view.
const double kWidestView = 8.0;
// A picture of a thing in space (kit/Orbit.h): how far out and how close in the view may go, as multiples
// of the opening view; how far a drag of one pixel turns it, and how fast the arrow keys do, in degrees.
const double kFurthestOrbit = 4.0;
const double kClosestOrbit = 1.0 / 40.0;
const double kOrbitDegreesAPixel = 0.3;
const double kOrbitKeyDegreesASecond = 70.0;
// A resting view may spend this long per frame sharpening before the window is serviced again.
const double kSharpenSeconds = 0.011;
const size_t kHistoryLength = 500;
// The colours' speed when cycling is first switched on, in loops of the palette a second.
const double kCycleSpeed = 0.08;
// A bookmark's picture.
const int kThumbnailWidth = 320, kThumbnailHeight = 180;
// Bookmarking a view that is still sharpening waits up to this long for a better picture of it.
const double kThumbnailWait = 0.3;
// After the last key or mouse message, frames go on being drawn this long (tooltips, hover effects).
const double kInterfaceLinger = 1.0;
// A passing message ("The bookmark could not be saved...") stays this long.
const double kNoticeSeconds = 6.0;
const double kLongNoticeSeconds = 20.0;  // for one about the whole run, said once at its start
// A graphics driver that gives out again this soon after the program restarted for it is not going to stop.
const double kLostAgainSeconds = 60.0;
// A thing that can be dragged (Module::handles) is taken hold of from this many pixels away.
const double kGrabReach = 14.0;
// A press and release that moved no further than this many pixels is a click, not a drag.
const int kClickSlack = 3;
// The small picture in the corner may spend this long per frame sharpening.
const double kCompanionSeconds = 0.003;
// A picture being saved is worked on for this long each pass of the loop: a little while the user is
// doing something (so flying stays smooth), most of the time when they are not (the window still
// answers about twenty times a second, for the progress bar and Cancel).
const double kSaveSliceBusy = 0.006;
const double kSaveSliceIdle = 0.045;
// The line saying a picture was saved clears itself after this long, unless the pointer is on it.
const double kSavedLineSeconds = 15.0;

// ---- Ambient mode ("Wander"): the program travelling by itself. Its timing is in Wander.cpp. ----
// How fast it travels, in steps of a journey a second (kit/Journey.h). At 0.3 the picture grows by
// half again every second on the way in.
const double kWanderPace = 0.3;
// A journey takes this long to gather speed, and as long to slow down.
const double kWanderRamp = 4.0;
// A journey to or from a view whose pixels are finer than this is not made: the picture fades to
// the place instead. That is about where plain arithmetic gives out and the Mandelbrot set changes
// to its deep method, whose pictures take from a tenth of a second to minutes each: travelled
// through, they are a mosaic of coarse blocks for as long as the journey lasts (tried: three
// minutes of it, on the way out of the 34-digit place).
const double kWanderFinestPixel = 1e-14;
// How long it stays at a place once the picture there is finished: a flat picture, and a thing in
// space (which is circled the while).
const double kWanderRest = 10.0;
const double kWanderOrbitRest = 40.0;
// A thing in space is circled at this many degrees a second, and brought round to another view of
// the same thing over this many seconds.
const double kWanderTurn = 5.0;
const double kWanderOrbitTrip = 12.0;
// A thing in space that is swung, not circled, goes to either side and back in this long.
const double kWanderSwingSeconds = 30.0;
// The colours travel this many loops of the palette a second all the while, unless they are cycling already.
const double kWanderCycle = 0.012;
// The name of a place stays at the foot of the window this long, fading in and out.
const double kCaptionSeconds = 7.0;
// The pointer is put away once it has been still this long.
const double kPointerHides = 2.5;

// Ends a start that cannot go on: the reason goes to the log and the terminal, and, when there is
// somebody at the PC to read it, into a message window. A scripted run (--background, or one
// told when to quit) gets no window: it must never be left waiting for a click.
int stopWith(const AppOptions& options, const std::string& reason, int code) {
    say(reason);
    if (!options.background && options.runSeconds <= 0.0)
        MessageBoxW(nullptr, uc::toWide(reason).c_str(), L"Unbridled Chaos", MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
    return code;
}

// One argument for a command line, in quotes if it needs them.
std::wstring quoted(const std::wstring& argument) {
    if (!argument.empty() && argument.find_first_of(L" \t\"") == std::wstring::npos) return argument;
    std::wstring out = L"\"";
    size_t slashes = 0;
    for (const wchar_t letter : argument) {
        if (letter == L'\\') {
            ++slashes;
        } else {
            if (letter == L'"') out.append(slashes + 1, L'\\');  // (backslashes before a quote are doubled, and the quote escaped)
            slashes = 0;
        }
        out += letter;
    }
    out.append(slashes, L'\\');  // (and so are those before the closing quote)
    return out + L"\"";
}

// Starts the program again to carry on from this run, whose graphics driver has given out: with
// the same options, but opening on the scene saved in `sceneFile`. False if it could not be started.
// `secondsLeft` is what remains of a run that was to end by itself (--run-seconds), or 0.
bool startAgain(const fs::path& sceneFile, double secondsLeft) {
    wchar_t program[MAX_PATH * 4] = {};
    if (!GetModuleFileNameW(nullptr, program, static_cast<DWORD>(std::size(program)))) return false;
    std::wstring line = quoted(program);
    const std::vector<std::wstring> arguments = uc::programArguments();
    for (size_t i = 0; i < arguments.size(); ++i) {
        // (Options this run replaces, each with its value. --pretend goes too: the environment carries it.)
        if (arguments[i] == L"--scene" || arguments[i] == L"--recovered" || arguments[i] == L"--pretend" ||
            arguments[i] == L"--run-seconds") {
            ++i;
            continue;
        }
        line += L" " + quoted(arguments[i]);
    }
    line += L" --scene " + quoted(sceneFile.wstring()) + L" --recovered " + std::to_wstring(GetCurrentProcessId());
    if (secondsLeft > 0.0) line += L" --run-seconds " + std::to_wstring(std::max(secondsLeft, 1.0));
    // A driver made to give out once (--pretend lost-after) does not do it to the next run as well.
    std::wstring pretend(1024, L'\0');
    const DWORD length = GetEnvironmentVariableW(L"UC_PRETEND", pretend.data(), static_cast<DWORD>(pretend.size()));
    pretend.resize(length < pretend.size() ? length : 0);
    std::wstring kept;
    for (size_t at = 0; at <= pretend.size();) {
        const size_t comma = std::min(pretend.find(L',', at), pretend.size());
        const std::wstring one = pretend.substr(at, comma - at);
        std::wstring plain = one;
        for (wchar_t& letter : plain) letter = static_cast<wchar_t>(towlower(letter));
        if (!one.empty() && plain.rfind(L"lost-after=", 0) != 0) kept += (kept.empty() ? L"" : L",") + one;
        at = comma + 1;
    }
    SetEnvironmentVariableW(L"UC_PRETEND", kept.empty() ? nullptr : kept.c_str());

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION started{};
    if (!CreateProcessW(program, line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &started)) return false;
    CloseHandle(started.hThread);
    CloseHandle(started.hProcess);
    return true;
}

double seconds() {
    static LARGE_INTEGER frequency = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return f;
    }();
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return static_cast<double>(t.QuadPart) / static_cast<double>(frequency.QuadPart);
}

bool held(const uc::Input& input, int key) {
    return input.down[key & 0xFF];
}
bool pressed(const uc::Input& input, int key) {
    return input.pressed[key & 0xFF];
}

// "1,250x" up to a million, then "3.2 million x" and so on in words people say.
std::string zoomText(double zoom) {
    char text[64];
    if (zoom < 10.0)
        snprintf(text, sizeof(text), "%.1f", zoom);
    else if (zoom < 1e6)
        snprintf(text, sizeof(text), "%.0f", zoom);
    else if (zoom < 1e9)
        snprintf(text, sizeof(text), "%.1f million ", zoom / 1e6);
    else if (zoom < 1e12)
        snprintf(text, sizeof(text), "%.1f billion ", zoom / 1e9);
    else if (zoom < 1e15)
        snprintf(text, sizeof(text), "%.1f trillion ", zoom / 1e12);
    else {
        // Past the numbers that have everyday names: 3.2 x 10 to the 57th, the power written small and high.
        int power = static_cast<int>(std::floor(std::log10(zoom)));
        double lead = zoom / std::pow(10.0, power);
        if (lead >= 9.95) {  // would be shown as 10.0
            lead = 1.0;
            ++power;
        }
        static const char* const kRaised[10] = {"\xE2\x81\xB0", "\xC2\xB9",     "\xC2\xB2",     "\xC2\xB3",     "\xE2\x81\xB4",
                                                "\xE2\x81\xB5", "\xE2\x81\xB6", "\xE2\x81\xB7", "\xE2\x81\xB8", "\xE2\x81\xB9"};
        snprintf(text, sizeof(text), "%.1f \xC3\x97 10", lead);
        std::string words = text;
        for (const char digit : std::to_string(power)) words += kRaised[digit - '0'];
        return words + " times";
    }
    return std::string(text) + "\xC3\x97";  // the multiplication sign
}

// A whole number with commas between the thousands: 13,753.
std::string grouped(double value) {
    std::string digits = std::to_string(static_cast<long long>(std::llround(value)));
    for (int at = static_cast<int>(digits.size()) - 3; at > (digits[0] == '-' ? 1 : 0); at -= 3)
        digits.insert(static_cast<size_t>(at), ",");
    return digits;
}

double wrapped(double loops) {
    return loops - std::floor(loops);
}

// The size in pixels of the screen a window is on: the size a wallpaper should be.
void screenSize(HWND window, int& width, int& height) {
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTOPRIMARY), &info)) {
        width = info.rcMonitor.right - info.rcMonitor.left;
        height = info.rcMonitor.bottom - info.rcMonitor.top;
    } else {
        width = GetSystemMetrics(SM_CXSCREEN);
        height = GetSystemMetrics(SM_CYSCREEN);
    }
}

// "about 40 seconds left", "about 3 minutes left".
std::string timeLeft(double seconds) {
    char text[64];
    if (seconds < 90.0)
        snprintf(text, sizeof(text), "about %.0f seconds left", std::max(std::ceil(seconds / 5.0) * 5.0, 5.0));
    else if (seconds < 5400.0)
        snprintf(text, sizeof(text), "about %.0f minutes left", std::ceil(seconds / 60.0));
    else
        snprintf(text, sizeof(text), "about %.1f hours left", seconds / 3600.0);
    return text;
}

// A point of the plane in words, "-0.7453 + 0.1127i" (or, as a plain place, "(-0.7453, 0.1127)"), with
// as many digits as the view's depth calls for.
std::string pointText(const uc::Probe& probe, double viewHeight, bool plainPlace) {
    const double depth = viewHeight > 0.0 ? std::log10(1.0 / viewHeight) : 0.0;
    const int digits = static_cast<int>(std::min(std::max(4.0 + depth, 4.0), 16.0));
    char text[96];
    if (plainPlace)
        snprintf(text, sizeof(text), "(%.*f, %.*f)", digits, probe.x, digits, probe.y);
    else
        snprintf(text, sizeof(text), "%.*f %c %.*fi", digits, probe.x, probe.y < 0.0 ? '-' : '+', digits, std::fabs(probe.y));
    return text;
}

}  // namespace

int runApp(const AppOptions& options) {
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    uc::log::info("modules: %zu", registry.modules().size());
    if (registry.modules().empty())
        return stopWith(options, "This copy of the program has nothing in it to show: it was built without any of its fractals.", 1);

    // The scene to open with.
    uc::Scene scene;
    uc::Module* module = nullptr;
    if (!options.sceneFile.empty()) {
        std::string error;
        if (!uc::loadScene(options.sceneFile, scene, error)) return stopWith(options, "scene: " + error, 2);
        module = registry.find(scene.module);
        if (!module)
            return stopWith(
                options,
                "scene: " + uc::pathUtf8(options.sceneFile) + " is for a module this program does not have: \"" + scene.module + "\"", 2);
    } else {
        module = registry.find("mandelbrot");
        if (!module) module = registry.modules().front().get();
        scene = module->defaultScene();
    }
    module->tidy(scene);
    uc::Scene home = module->defaultScene();

    // Where the user's own things are kept. A run started by a script keeps its things beside the
    // program, so that testing never touches the user's bookmarks.
    fs::path dataFolder = options.dataFolder;
    if (dataFolder.empty()) {
        const fs::path documents = uc::documentsFolder();
        dataFolder = options.background || documents.empty() ? uc::programFolder() / L"test-data" : documents / L"Unbridled Chaos";
    }
    BookmarkStore mine(dataFolder / L"Bookmarks", BookmarkStore::Order::NewestFirst, false);
    mine.reload();
    uc::log::info("bookmarks: %zu in %s", mine.all().size(), uc::pathUtf8(mine.folder()).c_str());
    // The palettes the user has saved from the gradient editor, beside their bookmarks.
    PaletteShelf shelf(dataFolder / L"Palettes");
    shelf.reload();
    uc::log::info("palettes: %zu built in, %zu saved", uc::palettes().size(), shelf.all().size() - uc::palettes().size());
    // Saved pictures go to the user's Pictures; a script's go with the rest of its things.
    fs::path picturesFolder = dataFolder / L"Pictures";
    if (options.dataFolder.empty() && !options.background) {
        const fs::path pictures = uc::picturesFolder();
        if (!pictures.empty()) picturesFolder = pictures / L"Unbridled Chaos";
    }
    // ...and videos to their Videos.
    fs::path videosFolder = dataFolder / L"Videos";
    if (options.dataFolder.empty() && !options.background) {
        const fs::path videos = uc::videosFolder();
        if (!videos.empty()) videosFolder = videos / L"Unbridled Chaos";
    }
    // A save cut short by the PC shutting down, or a crash, leaves its part-made file: clear those away.
    if (const int leftovers = removeLeftovers(picturesFolder) + removeLeftovers(videosFolder))
        uc::log::info("saving: removed %d part-made file%s from an earlier run", leftovers, leftovers == 1 ? "" : "s");

    uc::WindowOptions windowOptions;
    windowOptions.fullscreen = options.fullscreen;
    windowOptions.background = options.background;
    windowOptions.title = uc::toWide(std::string("Unbridled Chaos ") + UC_VERSION);
    windowOptions.iconResource = UC_ICON_RESOURCE;
    uc::Window window;
    if (!window.create(windowOptions)) return stopWith(options, "The program's window could not be opened. Its log says more.", 1);

    uc::Gpu gpu;
#ifdef UC_DEBUG
    const bool debugLayer = true;
#else
    const bool debugLayer = false;
#endif
    if (!gpu.create(window.hwnd(), debugLayer)) return stopWith(options, gpu.failure(), 1);
    const fs::path root = uc::shaderRoot();
    if (root.empty())
        return stopWith(options,
                        "The program's shader files are missing. They belong in a folder called \"shaders\" beside UnbridledChaos.exe "
                        "(or in the project's src folder above it). If the program came in a zip, unzip the whole of it first "
                        "(right-click the zip, \"Extract All\") and start the program from there; if it was copied here, copy that "
                        "folder with it.",
                        1);
    uc::ShaderLibrary shaders;
    shaders.init(gpu.device(), root, gpu.doubles(), gpu.extendedDoubles());
    uc::RenderContext context{gpu, shaders};
    // What this PC cannot draw, and why. Such a module stays in the list, marked; the rest are untouched.
    std::map<std::string, std::string> unable;
    std::set<std::string> warnedSlow;  // modules whose picture the user has been told the processor is working out
    for (const auto& each : registry.modules()) {
        const std::string why = each->cannotDraw(context);
        if (why.empty()) continue;
        unable[each->info().id] = why;
        uc::log::warn("%s: %s", each->info().id.c_str(), why.c_str());
    }

    Ui ui;
    if (!ui.create(window, gpu, options.background))
        return stopWith(options, "The program's panels could not be made, so it cannot start. The log says why.", 1);
    Backdrop backdrop;
    PanelFade fade;
    fade.setMode(options.panels);
    NotesLibrary notes;  // the pages about the pictures, the shell's own and each module's
    notes.load(root);

    // The module's own places to visit live in its folder, beside its shader.
    std::unique_ptr<BookmarkStore> places;
    auto loadPlaces = [&] {
        places = std::make_unique<BookmarkStore>(root / L"modules" / fs::u8path(module->info().id) / L"places",
                                                 BookmarkStore::Order::ByFileName, true);
        places->reload();
    };
    loadPlaces();

    uc::ViewAnimator animator;
    // (`holding`: a handle has just reshaped the picture. The limits are brought up to date,
    // but never so as to move the view from under the hand: they hold whatever is in sight.)
    auto applyLimits = [&](bool holding = false) {
        const double opening = module->openingView(scene).height;
        if (module->viewKind(scene) == uc::ViewKind::Orbit) {
            // (As close as the module says the view may come; or, if it does not say, as close as
            // the shell lets anything in space come.)
            const double closest = module->shortestView(context, scene, std::max(gpu.height(), 1));
            animator.setLimits(closest > 0.0 ? closest : opening * kClosestOrbit, opening * kFurthestOrbit);
        } else {
            double shortest = std::max(module->shortestView(context, scene, std::max(gpu.height(), 1)), 1e-300);
            double tallest = opening * kWidestView;
            if (holding) {
                for (const double height : {animator.view().height, animator.target().height}) {
                    if (!(height > 0.0) || !std::isfinite(height)) continue;
                    shortest = std::min(shortest, height);
                    tallest = std::max(tallest, height);
                }
            }
            animator.setLimits(shortest, tallest);
        }
    };
    // Glides to a view of the picture on screen. A thing in space is turned the short way round to it,
    // however many times it has been round already.
    auto glideTo = [&](const uc::View2D& view) {
        animator.glideTo(module->viewKind(scene) == uc::ViewKind::Orbit ? uc::nearestTurn(animator.view(), uc::tidiedOrbit(view)) : view);
    };
    // Turns a thing in space by this many degrees round and up, at once. It cannot be tipped past upright.
    auto turnBy = [&](double round, double tilt) {
        const double highest = std::max(animator.view().y, animator.target().y), lowest = std::min(animator.view().y, animator.target().y);
        tilt = std::min(std::max(tilt, -uc::kSteepestTilt - lowest), uc::kSteepestTilt - highest);
        animator.panBy(round, tilt);
    };
    applyLimits();
    animator.jumpTo(scene.view);

    // Earlier views, for Backspace.
    uc::ViewHistory history(kHistoryLength);
    history.start(animator.view());
    // Things done to the scene with the mouse, for Ctrl+Z.
    Undo undo;
    // A roll of the wheel over a handle is one step until the wheel has been still this long.
    const double kRollPause = 0.6;
    double rollingUntil = 0.0;
    // The handle a roll of the wheel began on, how many handles there were, and where the pointer
    // then was. The wheel stays that handle's while the pointer keeps still, though the handle
    // may have gone from under it: a branch rolled longer takes its tip away with it.
    int rolled = -1;
    size_t rolledAmong = 0;
    int rolledX = 0, rolledY = 0;
    // + or - went down over a handle the wheel would change: the keys are that handle's until
    // both are let go. How long they have been held since, and what part of a notch is owed.
    bool keysOnHandle = false;
    double keyHeldFor = 0.0, keyNotches = 0.0;
    // A right-click on the picture waits for its button to come up, in case the left one
    // follows it down (which is a zoom with both, and no click).
    bool rightWaiting = false;
    // A drag with both mouse buttons held zooms, about the place it began at.
    bool chording = false;
    int chordX = 0, chordY = 0, chordLastY = 0;
    // The scene is another one: nothing done to the last can be taken back in this.
    auto forgetUndo = [&]() {
        undo.clear();
        rolled = -1;
    };
    // Something that is no step has changed the scene (the panel, a button that kept the picture,
    // a click on the picture). The steps hold good unless it changed, behind the panel's back, a
    // setting that one of them holds: a thing made by hand has then been made over (the chaos
    // game's "Make it my own", pressed again), and the steps are about what is no longer there.
    // (A setting the panel shows may be changed freely: a step puts back only its own.)
    auto unrecorded = [&](const std::map<std::string, double>& before) {
        if (undo.steps() + undo.undone() == 0) return;
        const auto changedUnseen = [&](const std::string& id) {
            if (!undo.holds(id)) return false;
            for (const uc::ParamSpec& spec : module->params())
                if (spec.id == id) return spec.hidden;
            return true;  // (no control at all)
        };
        bool stale = false;
        for (const auto& [id, value] : before) {
            const auto found = scene.params.find(id);
            if ((found == scene.params.end() || found->second != value) && changedUnseen(id)) stale = true;
        }
        for (const auto& [id, value] : scene.params)
            if (before.find(id) == before.end() && changedUnseen(id)) stale = true;
        if (stale) {
            forgetUndo();
            uc::log::info("steps forgotten: what they hold was changed");
        }
    };

    // Ambient mode's swinging of a thing in space: how long this place has been swung for, and how
    // far to one side it is now. Both start again with every place, so each is swung about where
    // it was found.
    double swingClock = 0.0, swingAt = 0.0;
    bool unfinished = true;    // the picture on screen is not fully sharp yet
    bool failed = false;       // the last attempt to draw it did not work (a broken shader, say)
    bool redraw = true;        // something other than the view changed
    double colourPhase = 0.0;  // how far the colours have cycled, in loops of the palette
    // The speed the colours cycle at when cycling is switched on.
    double cycleSpeed = scene.colour.cycle != 0.0 ? scene.colour.cycle : kCycleSpeed;
    std::string wordsDrawn;  // the status line's words in the frame last drawn
    std::string notice;      // a passing message for the status line
    double noticeUntil = 0.0;
    int exitCode = 0;
    bool dragging = false;   // a press that began on the picture is being held
    bool dragMoved = false;  // ...and has moved far enough to be a drag, not a click
    // One of the module's handles is held by the mouse (-1: none), how far from its middle it was
    // taken hold of, and whether it has been moved yet.
    int grabbed = -1;
    double grabOffX = 0.0, grabOffY = 0.0;
    bool grabMoved = false;
    bool steered = false;  // the user has moved the view since it was last noted as resting
    int dragX = 0, dragY = 0, pressX = 0, pressY = 0;

    // The point tools: one point of the picture, followed or held, and what is shown for it.
    uc::Probe probe{uc::centreOf(scene.view).x, uc::centreOf(scene.view).y, false};
    bool pointerSeen = false;  // the pointer has been somewhere over the picture
    // A picture being drawn on (Module::brush): a stroke in hand, which button it is, and where
    // it had got to.
    bool stroking = false, strokeRubs = false, strokeBegins = false;
    double strokeX = 0.0, strokeY = 0.0;
    bool followPending = false;  // the probe should be put under the pointer when next it can be
    bool showCompanion = true;   // the small picture in the corner
    bool showPath = false;       // the path the point takes
    uc::Companion companion;     // what the small picture shows, as of the last frame
    bool haveCompanion = false;
    uc::Scene companionDrawn;  // the scene the small picture was last drawn for
    bool companionUnfinished = false;
    uc::Texture companionPicture;
    int companionWidth = 0, companionHeight = 0;
    // Ambient mode. A script's run takes the same road every time.
    Wander wander(options.background ? 1u : static_cast<unsigned>(GetTickCount64()));
    uc::Journey wanderJourney;                // the journey under way, for a flat picture...
    uc::View2D wanderFromView, wanderToView;  // ...and for a thing in space, the two views it is turning between
    uc::ColourSettings wanderFromColour;      // the colours it set out with
    uc::Scene wanderTo;                       // the place it is heading for
    std::string wanderName;                   // ...and what that is called
    std::string caption;                      // the words at the foot of the window
    double captionSince = -1e9;
    bool keysSwallowed = false;  // the key that ended ambient mode is still held: it does nothing more
    double lastPointerMove = seconds();
    PictureSaver saver;            // a wallpaper or poster on its way to a file
    VideoSaver filmer;             // ...or a video. Only one of the two is ever at work.
    double saveEnded = 0.0;        // when the last one finished or failed
    bool saverWorking = false;     // as of the last pass, to notice it ending
    double slowestBusySave = 0.0;  // the longest a save held up a frame while the user was doing something
    bool lastShown = true;         // Windows showed the last frame presented
    double nextShowTry = 0.0;      // when it did not: when to try presenting again
    const double started = seconds();
    double last = started, nextShaderCheck = 0.0, lastInput = started;
    unsigned seenEvents = window.input().events;
    long long frames = 0, movingFrames = 0;
    double movingSeconds = 0.0, slowestMoving = 0.0, movingDrawSeconds = 0.0, slowestMovingDraw = 0.0;

    auto tell = [&](const std::string& message, double now, double lasting = kNoticeSeconds) {
        notice = message;
        noticeUntil = now + lasting;
        uc::log::warn("%s", message.c_str());
    };
    if (options.recovered)
        tell(
            "The graphics driver stopped, so the program started itself again and has picked up where it was. A picture "
            "or video that was being saved at the time will need saving again.",
            started, kLongNoticeSeconds);
    else if (gpu.fellBack())
        tell(
            "This PC's graphics cannot run the program (it needs DirectX 11), so Windows is drawing it on the processor "
            "instead. Everything works, but expect the program to be slow.",
            started, kLongNoticeSeconds);

    // Starts another module (or the same one afresh) at a scene.
    // Shows a different picture from the one before (another formula, a Julia set, another module's):
    // the view goes straight there, and the views before it are forgotten, since they were of something else.
    auto startPicture = [&](const uc::View2D& view) {
        applyLimits();
        animator.jumpTo(module->viewKind(scene) == uc::ViewKind::Orbit ? uc::tidiedOrbit(view) : view);
        scene.view = animator.view();
        history.start(animator.view());
        probe.held = false;
        followPending = true;
        redraw = true;
    };

    // Starts another module (or the same one afresh) at a scene.
    auto useModule = [&](uc::Module* next, const uc::Scene& start) {
        module = next;
        home = module->defaultScene();
        scene = start;
        module->tidy(scene);
        forgetUndo();
        startPicture(scene.view);
        colourPhase = 0.0;
        loadPlaces();
        uc::log::info("module: %s", module->info().id.c_str());
    };

    // Ambient mode begins: the cards are put away, and the screen is kept from going to sleep.
    auto startWander = [&](double now) {
        forgetUndo();
        ui.setHelpOpen(false);
        ui.setPosterOpen(false);
        ui.setVideoOpen(false);
        ui.setEditorOpen(false);
        ui.closeReader();
        animator.jumpTo(animator.view());  // a glide under way stops where it is
        wander.start(now);
        caption = "Wandering. Any key or click stops it.";
        captionSince = now;
        // (Not for a script's run: the user's screen is theirs to let sleep.)
        if (!options.background) SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED);
        redraw = true;
        uc::log::info("wander: begun");
    };
    // ...and ends, where it is.
    auto stopWander = [&] {
        if (!wander.on()) return;
        // Half way between two places the colours are half way between two palettes: they become
        // the palette it was heading for.
        if (wander.phase() == Wander::Phase::Travelling) scene.colour = wanderTo.colour;
        wander.stop();
        // Colours that drifted stay where they have got to.
        if (scene.colour.cycle == 0.0) {
            scene.colour.offset = wrapped(scene.colour.offset + colourPhase);
            colourPhase = 0.0;
        }
        caption.clear();
        followPending = true;  // the point under the pointer is wherever the pointer is now
        if (!options.background) SetThreadExecutionState(ES_CONTINUOUS);
        redraw = true;
        uc::log::info("wander: ended");
    };

    // Draws the picture, and the panels over it, into `target` (which must be the window's size).
    auto drawAll = [&](ID3D11RenderTargetView* target, bool frosted, bool moving, double budget) {
        if (haveCompanion && companionPicture) {
            // The small picture, with the module's second set of working space so that it and the
            // main picture do not make each other start again.
            uc::Frame inset;
            inset.target = companionPicture.target.Get();
            inset.width = companionWidth;
            inset.height = companionHeight;
            inset.surface = 1;
            // A new one: a rough picture now beats a sharp one late. (New means the picture or its view
            // changed, not something that leaves it as it was, like where the map behind it has moved to.)
            inset.moving = !(companion.scene.view == companionDrawn.view && module->samePicture(companion.scene, companionDrawn));
            inset.budgetSeconds = budget > 0.0 ? kCompanionSeconds : 0.0;
            inset.colourPhase = colourPhase;
            companionUnfinished = module->render(context, companion.scene, inset) == uc::Drawn::Unfinished;
            companionDrawn = companion.scene;
        }
        uc::Frame frame;
        frame.width = gpu.width();
        frame.height = gpu.height();
        frame.moving = moving;
        frame.unhurried = wander.on();
        frame.underTraces = !wander.on();
        frame.budgetSeconds = budget;
        frame.colourPhase = colourPhase;
        const float background[4] = {0.05f, 0.05f, 0.06f, 1.0f};
        uc::Drawn result;
        if (frosted) {
            // Panels are showing: the picture goes into a texture of its own first, so that a blurred
            // copy can be made to show through them.
            frame.target = backdrop.picture().target.Get();
            gpu.context()->ClearRenderTargetView(frame.target, background);
            result = module->render(context, scene, frame);
            backdrop.blur(context);
            backdrop.show(context, target);
        } else {
            frame.target = target;
            gpu.context()->ClearRenderTargetView(target, background);
            result = module->render(context, scene, frame);
        }
        ui.draw(target);
        return result;
    };

    // The picture as it is now, as pixels (empty if it cannot be had). A picture still sharpening is
    // given up to `patience` seconds to get better first.
    auto pictureNow = [&](double patience) {
        uc::Image image;
        uc::Texture shot = gpu.createTexture(gpu.width(), gpu.height(), DXGI_FORMAT_R8G8B8A8_UNORM);
        if (!shot) return image;
        uc::Frame frame;
        frame.target = shot.target.Get();
        frame.width = gpu.width();
        frame.height = gpu.height();
        frame.budgetSeconds = 0.02;
        frame.colourPhase = colourPhase;
        const double start = seconds();
        uc::Drawn drawn = module->render(context, scene, frame);
        while (drawn == uc::Drawn::Unfinished && seconds() - start < patience) drawn = module->render(context, scene, frame);
        if (drawn == uc::Drawn::Failed || !gpu.read(shot, image.rgba)) return uc::Image{};
        image.width = frame.width;
        image.height = frame.height;
        return image;
    };

    while (window.pumpMessages()) {
        uc::Input& input = window.input();
        const double now = seconds();
        const double dt = std::min(now - last, 0.1);
        last = now;

        if (options.runSeconds > 0.0 && now - started >= options.runSeconds) {
            window.close();
            input.endFrame();
            continue;
        }
        if (window.minimized()) {
            stopWander();  // nobody is watching, and the screen should be free to sleep
            input.endFrame();
            // A picture or video being saved carries on while the window is out of sight.
            if (saver.working())
                saver.step(context, 0.05);
            else if (filmer.working())
                filmer.step(context, 0.05);
            else
                Sleep(50);
            continue;
        }
        if (window.takeResized()) {
            if (!gpu.resize(window.width(), window.height())) {
                say("the window's picture could not be resized (see the log); closing");
                exitCode = 1;
                break;
            }
            applyLimits();  // a taller picture runs out of digits sooner: this may ease the view back out
            redraw = true;
        }
        const int width = gpu.width(), height = gpu.height();
        if (width <= 0 || height <= 0 || !gpu.backBuffer()) {
            input.endFrame();
            Sleep(50);
            continue;
        }
        // The small picture's own texture, made before the panels are built: they keep hold of it until
        // the frame is drawn.
        {
            int wide = 0, tall = 0;
            ui.companionSize(width, height, wide, tall);
            if (!companionPicture || wide != companionWidth || tall != companionHeight) {
                companionPicture = gpu.createTexture(wide, tall, DXGI_FORMAT_R8G8B8A8_UNORM);
                companionWidth = wide;
                companionHeight = tall;
                companionDrawn = uc::Scene{};
            }
        }
        if (input.events != seenEvents) {
            seenEvents = input.events;
            lastInput = now;
        }

        // Ambient mode ends at any key, click or turn of the wheel, and that key or click does nothing
        // else. (F11 does not end it: full screen is where it looks best. Nor does moving the mouse.)
        if (input.mouseMoved) lastPointerMove = now;
        if (wander.on()) {
            bool ends = input.leftPresses > 0 || input.rightPresses > 0 || input.wheel != 0.0 || input.middleDown;
            for (int key = 0; key < 256; ++key)
                if (input.pressed[key] && key != VK_F11) ends = true;
            if (ends) {
                stopWander();
                for (bool& key : input.pressed) key = false;
                input.leftPresses = input.leftReleases = input.rightPresses = 0;
                input.wheel = 0.0;
                keysSwallowed = true;
            }
            dragging = false;  // a button held since before it began does not drag the picture
        }
        if (keysSwallowed) {
            // Still held: an arrow key must not start sliding the picture. (Windows is asked too, in
            // case the key was let go where this window never heard of it, as when the PC is locked;
            // a script's keys are not real ones, so there the window's own word is taken.)
            keysSwallowed = false;
            for (int key = 0; key < 256; ++key)
                if (input.down[key] && (options.background || (GetAsyncKeyState(key) & 0x8000) != 0)) keysSwallowed = true;
        }

        ui.beginFrame();
        const std::string paletteBefore = uc::paletteFor(scene.colour).name;
        // Keys are shortcuts unless a name is being typed; the mouse is the picture's unless it is on a panel.
        // (In ambient mode a key held since before it began does nothing either.)
        const bool typing = ui.wantsText() || keysSwallowed || wander.on();
        bool wantWander = false;
        const bool onPanel = (fade.takesMouse() || ui.helpOpen() || ui.posterOpen() || ui.videoOpen() || ui.editorOpen() ||
                              ui.readerOpen() || ui.overCompanion() || ui.overSaving()) &&
                             ui.wantsMouse();
        bool wantWallpaper = false;
        bool shortcut = false;  // a key that works the panels was pressed: they should show what it did
        const std::map<std::string, double> paramsBefore = scene.params;

        // ---- Keys that are not about the view ----
        if (!typing) {
            if (pressed(input, VK_F11)) window.setFullscreen(!window.fullscreen());
            if (pressed(input, VK_ESCAPE)) {
                if (ui.listOpen())
                    ui.closeLists();  // Esc is the open list's first, and goes no further
                else if (ui.helpOpen())
                    ui.setHelpOpen(false);
                else if (ui.posterOpen())
                    ui.setPosterOpen(false);
                else if (ui.videoOpen())
                    ui.setVideoOpen(false);
                else if (ui.editorOpen())
                    ui.setEditorOpen(false);
                else if (ui.readerOpen())
                    ui.closeReader();
                else if (window.fullscreen())
                    window.setFullscreen(false);
            }
            if (pressed(input, VK_TAB)) fade.setHiddenByUser(!fade.hiddenByUser());
            if (held(input, VK_CONTROL) && pressed(input, 'S')) {  // Ctrl+S: a wallpaper. With Shift: the poster card.
                if (held(input, VK_SHIFT))
                    ui.setPosterOpen(!ui.posterOpen());
                else
                    wantWallpaper = true;
                shortcut = true;
            }
            if (pressed(input, VK_F1)) {
                ui.setHelpOpen(!ui.helpOpen());
                shortcut = true;
            }
            // Ctrl+Z: the last thing done with the mouse is taken back. Ctrl+Y, or Ctrl+Shift+Z:
            // it is done again. (Not in the middle of a drag.)
            if (held(input, VK_CONTROL) && (pressed(input, 'Z') || pressed(input, 'Y')) && grabbed < 0) {
                // (A roll of the wheel that has only just stopped is a step already.)
                if (undo.making()) undo.finish(scene.params);
                rollingUntil = 0.0;
                const bool again = pressed(input, 'Y') || held(input, VK_SHIFT);
                if (const std::optional<Undo::Change> change = again ? undo.again() : undo.back()) {
                    for (const auto& [id, value] : change->settings) {
                        if (value)
                            scene.params[id] = *value;
                        else
                            scene.params.erase(id);
                    }
                    module->tidy(scene);
                    if (change->movesView)
                        startPicture(change->view);
                    else
                        applyLimits();
                    redraw = true;
                    uc::log::info(again ? "done again (%d left)" : "taken back (%d left)",
                                  static_cast<int>(again ? undo.undone() : undo.steps()));
                } else {
                    tell(again ? "Nothing to do again." : "Nothing to take back.", now);
                }
            }
            if (pressed(input, 'W') && !held(input, VK_CONTROL)) wantWander = true;  // W: ambient mode
            if (pressed(input, 'V') && !held(input, VK_CONTROL)) {                   // V: the card for saving a video
                ui.setVideoOpen(!ui.videoOpen());
                shortcut = true;
            }
            if (pressed(input, 'E') && !held(input, VK_CONTROL)) {  // E: the card for editing the colours
                ui.setEditorOpen(!ui.editorOpen());
                shortcut = true;
            }
            if (pressed(input, 'N') && !held(input, VK_CONTROL)) {  // N: the short note. With Shift: the whole page.
                if (!held(input, VK_SHIFT)) {
                    // (Not while the page is open: the note is out of sight then, and would change unseen.)
                    if (!ui.readerOpen()) ui.setNoteShown(!ui.noteShown());
                } else if (ui.readerOpen())
                    ui.closeReader();
                else
                    ui.openReader(module->note(scene));
                shortcut = true;
            }
            // "iterations" is a setting every escape-time module is expected to have, 0 meaning automatic.
            const bool iterates = scene.params.count("iterations") != 0;
            if (iterates && (pressed(input, VK_OEM_6) || pressed(input, VK_OEM_4))) {  // ] and [
                double iterations = module->effective(scene, "iterations");            // if it was automatic, start from what that gave
                iterations = pressed(input, VK_OEM_6) ? iterations * kIterationStep : iterations / kIterationStep;
                scene.params["iterations"] = std::round(std::min(std::max(iterations, 16.0), 1000000.0));
                redraw = shortcut = true;
            }
            if (iterates && pressed(input, 'A')) {  // back to automatic iterations
                scene.params["iterations"] = 0.0;
                redraw = shortcut = true;
            }
            if (pressed(input, 'P')) {  // the next palette, or with Shift the one before
                // (Colours of the user's own that are not saved have a place on the shelf too, so
                // stepping past them does not lose them.)
                shelf.notice(scene.colour);
                shelf.choose(std::max(shelf.indexOf(scene.colour), 0) + (held(input, VK_SHIFT) ? -1 : 1), scene.colour);
                redraw = shortcut = true;
            }
        }

        // ---- Moving the view ----
        bool moved = false;       // the view changed this frame
        bool navigating = false;  // ...because the user is steering it by hand
        const uc::View2D viewBeforeInput = animator.view(), targetBeforeInput = animator.target();
        const double pixel = animator.view().pixelSize(height);
        const bool orbit = module->viewKind(scene) == uc::ViewKind::Orbit;
        // The module's handles: things in a flat picture that can be dragged about. Which one, if
        // any, is within reach of a pixel.
        bool reshaping = false;  // a handle changed the picture this frame
        std::vector<uc::Handle> handlePlaces;
        if (!orbit && !wander.on()) handlePlaces = module->handles(scene);
        const auto handleAt = [&](double px, double py) {
            int found = -1;
            double nearest = kGrabReach * ui.scale();
            for (size_t i = 0; i < handlePlaces.size(); ++i) {
                const uc::Point2D at = uc::pixelFromPlane(scene.view, width, height, handlePlaces[i].x, handlePlaces[i].y);
                const double away = std::hypot(at.x - px, at.y - py);
                if (away <= nearest) {
                    nearest = away;
                    found = static_cast<int>(i);
                }
            }
            return found;
        };
        if (grabbed >= static_cast<int>(handlePlaces.size())) grabbed = -1;
        // (The wheel lets go of the handle it was rolling when the pointer moves off, a button
        // goes down, or the handles are not the ones there were.)
        if (rolled >= 0 && (std::abs(input.mouseX - rolledX) > kClickSlack || std::abs(input.mouseY - rolledY) > kClickSlack ||
                            input.leftDown || input.rightDown || input.middleDown || handlePlaces.size() != rolledAmong))
            rolled = -1;
        bool rolledNow = false;
        // + and - pressed with the pointer over such a thing do what the wheel does there: a
        // notch at the press, and more for as long as the key is held. Which of the two the keys
        // are for, that thing or the view (further down), is settled when the key goes down, by
        // asking the module whether a notch would change anything, and holds until they are let go.
        const bool plusHeld = !typing && (held(input, VK_OEM_PLUS) || held(input, VK_ADD));
        const bool minusHeld = !typing && (held(input, VK_OEM_MINUS) || held(input, VK_SUBTRACT));
        const bool plusDown = !typing && (pressed(input, VK_OEM_PLUS) || pressed(input, VK_ADD));
        const bool minusDown = !typing && (pressed(input, VK_OEM_MINUS) || pressed(input, VK_SUBTRACT));
        double keyRoll = 0.0;
        if (plusDown != minusDown) {
            keysOnHandle = false;
            const int at =
                onPanel || !pointerSeen || grabbed >= 0 ? -1 : (rolled >= 0 ? rolled : handleAt(input.mouseX + 0.5, input.mouseY + 0.5));
            if (at >= 0) {
                uc::Scene trial = scene;
                keysOnHandle = module->handleRolled(trial, at, plusDown ? 1.0 : -1.0, false);
            }
            if (keysOnHandle) {
                keyRoll = plusDown ? 1.0 : -1.0;
                keyHeldFor = keyNotches = 0.0;
            }
        } else if (keysOnHandle && plusHeld != minusHeld) {
            keyHeldFor += dt;
            if (keyHeldFor > kKeyRepeatDelay) {
                keyNotches += (plusHeld ? 1.0 : -1.0) * kKeyNotchesPerSecond * dt;
                keyRoll = std::trunc(keyNotches);
                keyNotches -= keyRoll;
            }
        }
        const bool keysRolled = keysOnHandle;  // the keys are a handle's this frame, and not the view's
        if (!plusHeld && !minusHeld) keysOnHandle = false;
        const double roll = input.wheel != 0.0 ? input.wheel : keyRoll;
        const bool byKeys = input.wheel == 0.0;
        if (roll != 0.0 && !onPanel) {
            // Rolled over a thing that can be taken hold of, the wheel is that thing's, if its
            // module makes anything of it (a triangle made larger, or with Shift turned). A roll,
            // however many notches, is one step to take back: it is over when the wheel has been
            // still for a moment, or something else is done.
            const int over = grabbed >= 0 ? -1 : (rolled >= 0 ? rolled : handleAt(input.mouseX + 0.5, input.mouseY + 0.5));
            const std::map<std::string, double> asItWas = scene.params;
            // (Shift turns a thing with the wheel. Not with the keys: Shift is how + is typed.)
            if (over >= 0 && module->handleRolled(scene, over, roll, !byKeys && held(input, VK_SHIFT))) {
                if (rolled < 0) {
                    rolled = over;
                    rolledAmong = handlePlaces.size();
                    rolledX = input.mouseX;
                    rolledY = input.mouseY;
                }
                rolledNow = true;
                module->tidy(scene);
                // (A thing rolled against the end of where it may go can come back different in
                // its last digits: that is no change, and no step to take back.)
                if (Undo::asGoodAsSame(asItWas, scene.params)) scene.params = asItWas;
                if (scene.params != asItWas) {
                    redraw = true;
                    // (As for a drag: a thing that is no part of the picture leaves it sharpening.)
                    uc::Scene sceneWas = scene;
                    sceneWas.params = asItWas;
                    if (!module->samePicture(sceneWas, scene)) reshaping = true;
                    undo.during(asItWas, scene.params);
                    rollingUntil = now + kRollPause;
                    uc::log::info("handle rolled: %d by %.2f%s", over, roll, byKeys ? " (keys)" : "");
                }
            } else if (!byKeys) {
                history.userMoves(animator.target());
                // A flat picture zooms at the pointer; a thing in space comes closer or goes
                // further off. (Measured as the view itself is, so that the point stays put
                // however deep the picture.)
                const uc::Point2D under = orbit
                                              ? uc::Point2D{animator.view().x, animator.view().y}
                                              : uc::offsetFromPixel(animator.view(), width, height, input.mouseX + 0.5, input.mouseY + 0.5);
                animator.zoomAbout(under.x, under.y, std::pow(kWheelStep, input.wheel));
                navigating = true;
            }
        }
        // L held over a picture that can be lit: the pointer carries the light. It comes from where
        // the pointer is, as seen from the picture's middle, and stands lower the further out the
        // pointer goes (overhead at the middle, raking across from the edge).
        // (Not before the pointer has been over the picture: there is nowhere to carry it from.)
        if (!typing && !onPanel && pointerSeen && held(input, 'L') && !held(input, VK_CONTROL) && module->canBeLit() && width > 0 &&
            height > 0) {
            const double across = input.mouseX + 0.5 - width * 0.5, up = height * 0.5 - (input.mouseY + 0.5);
            const double out = std::min(std::hypot(across, up) / (height * 0.5), 1.0);
            uc::ColourSettings lit = scene.colour;
            if (!(lit.relief > 0.0)) lit.relief = uc::ColourSettings::kOrdinaryRelief;
            // (At the very middle there is no side to come from: the light keeps the one it had.)
            if (out > 0.03) lit.light = std::atan2(up, across) * 180.0 / 3.14159265358979323846;
            lit.lightHeight =
                uc::ColourSettings::kHighestLight - (uc::ColourSettings::kHighestLight - uc::ColourSettings::kLowestLight) * out;
            lit = uc::tidied(lit);
            if (lit != scene.colour) {
                scene.colour = lit;
                redraw = true;
            }
        }
        // A picture that is drawn on: how broad its brush is. (0: dragging moves the view.)
        const double brush = !orbit && !wander.on() && width > 0 && height > 0 ? module->brush(scene) : 0.0;
        // Presses and releases are counted as they arrive, so a click over within one frame still counts.
        bool clicked = false;  // the picture was clicked (at pressX, pressY)
        if (input.leftPresses > 0) {
            // (A press ends a roll of the wheel: what it begins is another step to take back.)
            if (undo.making()) {
                undo.finish(scene.params);
                rollingUntil = 0.0;
            }
            dragging = !onPanel;  // a press that lands on a panel belongs to the panel, wherever it goes next
            dragMoved = false;
            pressX = dragX = input.leftPressX;
            pressY = dragY = input.leftPressY;
            // A press on a handle takes hold of it, and is no drag of the picture.
            grabbed = onPanel ? -1 : handleAt(pressX + 0.5, pressY + 0.5);
            if (grabbed >= 0) {
                const uc::Point2D at = uc::pixelFromPlane(scene.view, width, height, handlePlaces[static_cast<size_t>(grabbed)].x,
                                                          handlePlaces[static_cast<size_t>(grabbed)].y);
                grabOffX = at.x - (pressX + 0.5);
                grabOffY = at.y - (pressY + 0.5);
                grabMoved = false;
                dragging = false;
            } else if (brush > 0.0 && !onPanel) {
                // A press on a picture that is drawn on begins a stroke, and is no drag of the view.
                stroking = strokeBegins = true;
                strokeRubs = false;
                const uc::Point2D at = uc::planeFromPixel(scene.view, width, height, pressX + 0.5, pressY + 0.5);
                strokeX = at.x;
                strokeY = at.y;
                dragging = false;
            }
        }
        if (grabbed >= 0) {
            // Once it has gone a little way (a click's wobble is no drag), the thing is kept under
            // the pointer: every frame, since the picture may be moving under the pointer too (the
            // wheel, the arrow keys), and in the frame the button comes up, for the last of the way.
            if (std::abs(input.mouseX - pressX) > kClickSlack || std::abs(input.mouseY - pressY) > kClickSlack) grabMoved = true;
            if (grabMoved) {
                const uc::Point2D to =
                    uc::planeFromPixel(scene.view, width, height, input.mouseX + 0.5 + grabOffX, input.mouseY + 0.5 + grabOffY);
                const uc::Scene sceneWas = scene;
                const std::map<std::string, double>& asItWas = sceneWas.params;
                module->handleMoved(scene, grabbed, to.x, to.y);
                module->tidy(scene);
                // (A thing held against the edge of where it may go changes nothing, and nothing is drawn again.)
                if (scene.params != asItWas) {
                    redraw = true;
                    // (A thing that is no part of the picture, the double pendulum held ready,
                    // leaves the picture to go on sharpening while it is dragged.)
                    if (!module->samePicture(sceneWas, scene)) reshaping = true;
                    // The whole drag is one step to take back: of what the handle changed, frame by
                    // frame, and not of what else went on meanwhile (the picture's own clock).
                    undo.during(asItWas, scene.params);
                }
            }
            if (!input.leftDown) {
                // Let go. A handle that was never moved was clicked. (A click that changed the
                // picture is a step; one that only chose which thing the panel is about is not.)
                const uc::Scene asItWas = scene;
                if (input.leftReleases > 0 && !grabMoved && module->handleClicked(scene, grabbed)) {
                    module->tidy(scene);
                    if (!module->samePicture(asItWas, scene)) undo.did(asItWas.params, scene.params);
                    uc::log::info("handle clicked: %d", grabbed);
                    reshaping = redraw = true;
                } else if (grabMoved) {
                    uc::log::info("handle moved: %d", grabbed);
                }
                grabbed = -1;
            }
        }
        // A drag that is over (let go, or the handle gone from under it) is a step to take back.
        // (So is a roll of the wheel over one, once the wheel has been still a moment.)
        if (grabbed < 0 && undo.making() && now >= rollingUntil) {
            undo.finish(scene.params);
            rollingUntil = 0.0;
        }
        if (dragging && input.leftDown) {
            // Not a drag until it has gone a little way: a click's wobble must not shift the picture.
            // Once it is one, the picture catches up with the whole distance.
            if (std::abs(input.mouseX - pressX) > kClickSlack || std::abs(input.mouseY - pressY) > kClickSlack) dragMoved = true;
            if (dragMoved && (input.mouseX != dragX || input.mouseY != dragY)) {
                history.userMoves(animator.target());
                // A flat picture slides with the pointer. A thing in space turns with it: its near side
                // follows the pointer, so the camera goes the other way round, and up as the pointer goes down.
                if (orbit)
                    turnBy(-(input.mouseX - dragX) * kOrbitDegreesAPixel, (input.mouseY - dragY) * kOrbitDegreesAPixel);
                else
                    animator.panBy(-(input.mouseX - dragX) * pixel, (input.mouseY - dragY) * pixel);
                moved = navigating = true;
                dragX = input.mouseX;
                dragY = input.mouseY;
            }
        } else if (dragging) {
            // Let go. Only a real release is a click: a button "let go" because the window lost the
            // keyboard mid-press is not.
            clicked = input.leftReleases > 0 && !dragMoved;
            dragging = false;
        }
        // Both buttons held, on the picture itself: dragging up zooms in and down zooms out, about
        // the place the two were first held at, a wheel's notch every so many pixels. It begins
        // when the second button goes down during what would have been a drag of the picture, so
        // never with a handle held, on a panel, or on a picture that is being drawn on.
        if (!chording && dragging && input.leftDown && input.rightDown && (input.rightPresses > 0 || input.leftPresses > 0)) {
            chording = true;
            dragging = false;  // (no drag of the picture, and no click when the buttons come up)
            chordX = input.mouseX;
            chordY = chordLastY = input.mouseY;
            uc::log::info("zoom by both buttons begun at %d, %d", chordX, chordY);
        }
        const bool chordBegan = chording && (input.rightPresses > 0 || input.leftPresses > 0);
        if (chording && !(input.leftDown && input.rightDown)) chording = false;
        if (chording && input.mouseY != chordLastY) {
            history.userMoves(animator.target());
            const uc::Point2D about = orbit ? uc::Point2D{animator.view().x, animator.view().y}
                                            : uc::offsetFromPixel(animator.view(), width, height, chordX + 0.5, chordY + 0.5);
            animator.zoomAbout(about.x, about.y, std::pow(kWheelStep, (chordLastY - input.mouseY) / kChordPixelsPerNotch));
            chordLastY = input.mouseY;
            navigating = true;
        }
        // (How far out the view may go can depend on what was dragged.)
        if (reshaping) applyLimits(true);
        // A right-click on the picture. On a picture that is drawn on it counts as the button
        // goes down (it begins a stroke); anywhere else as the button comes up, so that a press
        // the left button then joins is the zoom with both, and no click.
        bool rightPressed = input.rightPresses > 0 && !onPanel;
        if (grabbed >= 0 || stroking || chording || chordBegan)
            rightPressed = rightWaiting = false;  // (with something held, it means nothing)
        bool letGo = false;
        if (rightPressed && (brush > 0.0 || input.rightReleases > 0))
            letGo = true;
        else if (rightPressed)
            rightWaiting = true;
        else if (rightWaiting && input.rightReleases > 0)
            letGo = true;
        // (A button "let go" because the window lost the keyboard is no click.)
        if (!input.rightDown) rightWaiting = false;
        // ...which, on a handle, takes the thing away.
        if (letGo) {
            const int which = handleAt(input.mouseX + 0.5, input.mouseY + 0.5);
            if (which >= 0) {
                letGo = false;
                const std::map<std::string, double> asItWas = scene.params;
                if (module->handleRemoved(scene, which)) {
                    module->tidy(scene);
                    undo.did(asItWas, scene.params);
                    uc::log::info("handle removed: %d", which);
                    reshaping = redraw = true;
                    applyLimits(true);
                }
            }
        }
        // ...and on a picture that is drawn on, anywhere else, begins a stroke that rubs out.
        if (letGo && brush > 0.0) {
            letGo = false;
            stroking = strokeBegins = strokeRubs = true;
            const uc::Point2D at = uc::planeFromPixel(scene.view, width, height, input.mouseX + 0.5, input.mouseY + 0.5);
            strokeX = at.x;
            strokeY = at.y;
        }
        if (stroking) {
            // The stroke goes on to where the pointer is now, for as long as its button is down.
            // (A press and release within one frame is still a touch of the brush.)
            const uc::Point2D to = strokeBegins ? uc::Point2D{strokeX, strokeY}
                                                : uc::planeFromPixel(scene.view, width, height, input.mouseX + 0.5, input.mouseY + 0.5);
            if (brush > 0.0 && (strokeBegins || to.x != strokeX || to.y != strokeY)) {
                uc::Stroke stroke;
                stroke.fromX = strokeX;
                stroke.fromY = strokeY;
                stroke.toX = to.x;
                stroke.toY = to.y;
                stroke.rubbing = strokeRubs;
                stroke.begins = strokeBegins;
                module->stroke(scene, stroke);
                if (strokeBegins) uc::log::info("stroke begun: %s", strokeRubs ? "rubbing out" : "drawing");
                redraw = true;
            }
            strokeX = to.x;
            strokeY = to.y;
            strokeBegins = false;
            if (brush <= 0.0 || !(strokeRubs ? input.rightDown : input.leftDown)) stroking = false;
        }
        if (!typing) {
            const double panX = (held(input, VK_RIGHT) ? 1.0 : 0.0) - (held(input, VK_LEFT) ? 1.0 : 0.0);
            const double panY = (held(input, VK_UP) ? 1.0 : 0.0) - (held(input, VK_DOWN) ? 1.0 : 0.0);
            if (panX != 0.0 || panY != 0.0) {
                const double step = kKeyPanPerSecond * dt * animator.view().height;
                history.userMoves(animator.target());
                if (orbit)
                    turnBy(panX * kOrbitKeyDegreesASecond * dt, panY * kOrbitKeyDegreesASecond * dt);
                else
                    animator.panBy(panX * step, panY * step);
                moved = navigating = true;
            }
            const bool zoomIn = held(input, VK_OEM_PLUS) || held(input, VK_ADD);
            const bool zoomOut = held(input, VK_OEM_MINUS) || held(input, VK_SUBTRACT);
            if (zoomIn != zoomOut && !keysRolled) {
                const uc::View2D& v = animator.view();
                history.userMoves(animator.target());
                animator.zoomAbout(v.x, v.y, std::pow(kKeyZoomPerSecond, zoomIn ? dt : -dt));
                navigating = true;
            }
            if (pressed(input, VK_BACK)) {
                if (const auto earlier = history.back(animator.view(), animator.moving(), animator.target())) glideTo(*earlier);
            }
        }

        // ---- The panels ----
        const bool frosted = !wander.on() && (fade.alpha() > 0.02f || ui.helpOpen() || ui.readerOpen() || ui.editorOpen()) &&
                             backdrop.prepare(context, width, height);
        UiModel model;
        model.width = width;
        model.height = height;
        model.registry = &registry;
        model.unable = &unable;
        model.module = module;
        model.scene = &scene;
        model.status = "Zoom " + zoomText(module->openingView(scene).height / scene.view.height);
        if (scene.params.count("iterations"))
            model.status += "  \xC2\xB7  " + grouped(module->effective(scene, "iterations")) + " iterations";
        const double shortest = module->shortestView(context, scene, height);
        if (unfinished && !failed)
            model.activity = "sharpening";
        else if (shortest > 0.0 && scene.view.height <= shortest * 1.0001)
            model.activity = "as deep as this version goes";
        const bool cannot = unable.count(module->info().id) != 0;
        if (cannot) model.blank = unable[module->info().id];
        if (!shaders.lastError().empty())
            model.problem = "A shader did not compile, so the picture may be out of date. The log says where.";
        else if (failed && !cannot)
            model.problem = "The picture could not be drawn. The log says why.";
        else if (now < noticeUntil)
            model.problem = notice;
        model.mine = &mine;
        // (Not while wandering: colours part of the way between two places' are nobody's palette.)
        if (!wander.on()) shelf.notice(scene.colour);
        model.shelf = &shelf;
        model.wandering = wander.on();
        if (wander.on()) {
            model.veil = static_cast<float>(wander.veil(now));
            const double shown = now - captionSince;
            model.caption = caption;
            model.captionAlpha = static_cast<float>(std::min(std::max(shown / 0.6, 0.0), 1.0) *
                                                    std::min(std::max((kCaptionSeconds - shown) / 1.5, 0.0), 1.0));
            model.hidePointer = now - lastPointerMove > kPointerHides;
        }
        model.places = places.get();
        model.notes = &notes;
        model.noteId = module->note(scene);
        model.alpha = fade.alpha();
        model.takesMouse = fade.takesMouse();
        model.backdrop = frosted ? backdrop.blurred() : nullptr;
        model.readout = module->readout(scene);
        // The processor is doing what the graphics cannot. The panel says so for as long as it is
        // so, and the first time each kind of picture goes that way it is said where it cannot be
        // missed, panels or no panels.
        // (Not over another notice, which would be lost, nor in ambient mode, where it would
        // not be seen: it waits its turn.)
        const bool free = now >= noticeUntil && !wander.on();
        if (module->onProcessor(0) || (haveCompanion && companionPicture && module->onProcessor(1))) {
            model.readout.lines.push_back(
                "Worked out on the processor, because this PC's graphics cannot do these sums. "
                "Expect it to be slower.");
            if (free && warnedSlow.insert(module->info().id).second)
                tell(
                    "This PC's graphics cannot do the sums this picture needs, so the processor is doing them instead. The "
                    "picture is the same, but expect it to come more slowly.",
                    now, kLongNoticeSeconds);
        } else if ((saver.working() || filmer.working()) && module->onProcessor(uc::Frame::kExportSurface) && free &&
                   warnedSlow.insert(module->info().id + ", saved").second) {
            // (A picture saved larger or sharper than the window's can need sums the window's does not.)
            tell(
                "This PC's graphics cannot do the sums the picture being saved needs, so the processor is doing them instead. "
                "It is the same picture, but expect it to take longer.",
                now, kLongNoticeSeconds);
        }
        if (gpu.fellBack())
            model.readout.lines.push_back(
                "This PC's graphics could not be used, so Windows is drawing everything on the "
                "processor. Expect the program to be slow.");
        model.smoothingOffered = !module->smoothsItself();
        model.smoothnessOffered = module->coloursInBands();
        model.reliefOffered = module->canBeLit();
        // (A scene written by hand may ask for a light on a picture that cannot be lit.)
        if (!model.reliefOffered && scene.colour.relief > 0.0) scene.colour.relief = 0.0;
        const uc::ProbeTools tools = module->probeTools(scene);
        model.companionLabel = tools.companion;
        model.pathLabel = tools.overlay;
        model.showCompanion = showCompanion;
        model.showPath = showPath || tools.overlayNow;
        model.pathLocked = tools.overlayNow;
        if ((showCompanion && !tools.companion.empty()) || ((showPath || tools.overlayNow) && !tools.overlay.empty()))
            model.probeText = probe.held
                                  ? "Holding " + pointText(probe, scene.view.height, tools.plainPlaces) + ". Right-click to release it."
                                  : "Click the picture to hold a point where it is.";
        if (haveCompanion && companionPicture) {
            model.companion = companionPicture.resource.Get();
            model.companionWidth = companionWidth;
            model.companionHeight = companionHeight;
            model.companionTitle = companion.title;
            if (companion.hasProbe) {
                const uc::Point2D mark =
                    uc::pixelFromPlane(companion.scene.view, companionWidth, companionHeight, companion.probe.x, companion.probe.y);
                model.companionMarked = true;
                model.companionMarkX = static_cast<float>(std::min(std::max(mark.x, -1e6), 1e6));
                model.companionMarkY = static_cast<float>(std::min(std::max(mark.y, -1e6), 1e6));
            }
        }
        screenSize(window.hwnd(), model.screenWidth, model.screenHeight);
        if (ui.videoOpen()) model.film = filmOf(*module, scene);
        const auto took = [](double spent) {
            char text[48];
            snprintf(text, sizeof(text), spent < 90.0 ? "in %.1f seconds" : "in %.0f minutes", spent < 90.0 ? spent : spent / 60.0);
            return std::string(text);
        };
        switch (filmer.state()) {
        case VideoSaver::State::Working:
            model.saving = true;
            model.saveProgress = static_cast<float>(filmer.progress());
            model.saveLine = "Saving the video, " + std::to_string(filmer.width()) + " \xC3\x97 " + std::to_string(filmer.height()) +
                             ": frame " + std::to_string(std::min(filmer.frame() + 1, filmer.frames())) + " of " +
                             std::to_string(filmer.frames());
            if (filmer.remaining() >= 0.0) model.saveDetail = timeLeft(filmer.remaining());
            break;
        case VideoSaver::State::Done:
            model.saved = true;
            model.saveLine = "Saved " + uc::pathUtf8(filmer.file().filename());
            model.saveDetail = took(filmer.elapsed());
            break;
        case VideoSaver::State::Failed:
            model.saveFailed = true;
            model.saveLine = "The video was not saved: " + filmer.error() + ".";
            break;
        case VideoSaver::State::Idle:
            break;
        }
        // (A picture's line only when there is no video's: starting either clears the other's.)
        switch (filmer.state() == VideoSaver::State::Idle ? saver.state() : PictureSaver::State::Idle) {
        case PictureSaver::State::Working:
            model.saving = true;
            model.saveProgress = static_cast<float>(saver.progress());
            model.saveLine =
                "Saving the " + saver.what() + ", " + std::to_string(saver.width()) + " \xC3\x97 " + std::to_string(saver.height());
            if (saver.remaining() >= 0.0) model.saveDetail = timeLeft(saver.remaining());
            break;
        case PictureSaver::State::Done: {
            model.saved = true;
            model.saveLine = "Saved " + uc::pathUtf8(saver.file().filename());
            model.saveDetail = took(saver.elapsed());
            break;
        }
        case PictureSaver::State::Failed:
            model.saveFailed = true;
            model.saveLine = "The " + saver.what() + " was not saved: " + saver.error() + ".";
            break;
        case PictureSaver::State::Idle:
            break;
        }
        const uc::Scene beforePanels = scene;
        const UiActions actions = ui.build(model);
        if (wantWander || actions.wander) startWander(now);

        // ---- What the panels and the remaining keys asked for ----
        if (!actions.pressed.empty()) {
            const uc::Scene before = scene;
            module->pressedAt(scene, actions.pressed, probe);
            module->tidy(scene);
            uc::log::info("pressed: %s", actions.pressed.c_str());
            // A button that makes a different picture of it starts that picture at its opening
            // view, and is a step that can be taken back (the view with it).
            if (!module->samePicture(before, scene)) {
                startPicture(module->firstView(scene));
                if (!wander.on()) undo.did(before.params, scene.params, before.view, scene.view);
            } else {
                unrecorded(before.params);
                // One that turns the scene to being about what is drawn over it (a game played
                // slowly) shows the whole picture, where that can be followed.
                if (module->probeTools(scene).overlayNow && !module->probeTools(before).overlayNow) glideTo(module->openingView(scene));
                // One that only says where the same picture should be seen from (the Mandelbulb's
                // "Circle the whole bulb", pressed while the view already circles its middle) is
                // taken there.
                else if (module->firstView(scene) != module->firstView(before))
                    glideTo(module->firstView(scene));
            }
            redraw = true;
        }
        // A click on the picture itself, for a module to which that means something (the Mandelbulb:
        // "turn about this place"). It is treated as a button is.
        if (clicked && !wander.on() && width > 0 && height > 0) {
            const uc::Scene before = scene;
            const uc::Click click{(pressX + 0.5) / width * 2.0 - 1.0, 1.0 - (pressY + 0.5) / height * 2.0,
                                  static_cast<double>(width) / height};
            if (module->clicked(scene, click)) {
                module->tidy(scene);
                uc::log::info("clicked: x %.4f, y %.4f", click.x, click.y);
                if (!module->samePicture(before, scene)) {
                    startPicture(module->firstView(scene));
                    forgetUndo();  // another picture, and no step: nothing before it applies
                } else {
                    unrecorded(before.params);
                }
                redraw = true;
            }
        }
        if (actions.sceneChanged) {
            // A setting that picks a different picture (the formula) starts that picture at its opening view.
            bool another = false;
            for (const uc::ParamSpec& spec : module->params()) {
                const auto before = paramsBefore.find(spec.id);
                if (spec.resetsView && scene.param(spec.id, spec.start) != (before != paramsBefore.end() ? before->second : spec.start))
                    another = true;
            }
            // What was remembered about views of the old picture (where a Julia set's map was) goes with it.
            if (another)
                for (const uc::ParamSpec& spec : module->params())
                    if (spec.aboutView) scene.params[spec.id] = spec.start;
            module->tidy(scene);
            // Another picture altogether, or the same thing shown another way: no step made before
            // applies to it. Otherwise the steps stand unless what they hold was changed unseen.
            if (another || module->viewKind(scene) != module->viewKind(beforePanels))
                forgetUndo();
            else
                unrecorded(beforePanels.params);
            if (another) {
                startPicture(module->firstView(scene));
                uc::log::info("picture changed: %s", module->info().id.c_str());
            } else {
                applyLimits();  // how far out the view may go can depend on the settings
            }
            redraw = true;
        }
        if (!typing && pressed(input, 'J') && !tools.companion.empty()) shortcut = true;
        if (actions.toggleCompanion || (!typing && pressed(input, 'J') && !tools.companion.empty())) {
            showCompanion = !showCompanion;
            redraw = true;
        }
        if ((actions.togglePath || (!typing && pressed(input, 'O') && !tools.overlay.empty())) && !tools.overlayNow) {
            showPath = !showPath;
            redraw = shortcut = true;
        }
        if ((actions.swap || (!typing && pressed(input, VK_SPACE))) && haveCompanion) {
            // The two pictures change places. `companion` is as it was shown, so what was seen is what is got.
            const uc::Companion next = companion;
            scene.params = next.scene.params;
            module->tidy(scene);
            forgetUndo();
            startPicture(next.scene.view);
            if (next.hasProbe) {
                probe = next.probe;
                followPending = false;
            }
            haveCompanion = false;
            clicked = false;  // the press that swapped them was the small picture's, not a click on the new one
            uc::log::info("swapped: now %s", next.title.c_str());
        }
        if (actions.toggleCycle || (!typing && pressed(input, 'C'))) {
            if (scene.colour.cycle != 0.0) {
                // Stopped where they are: what had cycled becomes part of the scene's own offset.
                cycleSpeed = scene.colour.cycle;
                scene.colour.offset = wrapped(scene.colour.offset + colourPhase);
                colourPhase = 0.0;
                scene.colour.cycle = 0.0;
            } else {
                scene.colour.cycle = cycleSpeed;
            }
            uc::log::info("colour cycling: %s", scene.colour.cycle != 0.0 ? "on" : "off");
            redraw = shortcut = true;
        }
        if (scene.colour.cycle != 0.0) cycleSpeed = scene.colour.cycle;
        if (actions.resetColours) {
            scene.colour = home.colour;
            colourPhase = 0.0;
            redraw = true;
        }
        if (actions.openingView || (!typing && pressed(input, VK_HOME))) {
            history.userMoves(animator.target());
            glideTo(module->openingView(scene));
            // Settings the program can choose for itself go back to being chosen; the rest say which
            // picture this is, and stay.
            for (const uc::ParamSpec& spec : module->params()) {
                if (spec.automatic && scene.param(spec.id, 0.0) != 0.0) {
                    scene.params[spec.id] = 0.0;
                    redraw = true;
                }
            }
        }
        // A copy, taken before anything else is carried out: the stores it points into may change.
        std::optional<Bookmark> toOpen;
        if (actions.open) toOpen = *actions.open;
        if (!actions.moduleId.empty()) {
            if (uc::Module* next = registry.find(actions.moduleId)) useModule(next, next->defaultScene());
        }
        if (!actions.show.empty()) {
            // A "Show me" link in a note: a place of some module's, or a module as it opens.
            uc::Scene shown;
            bool asItOpens = false;
            std::string error;
            const bool found = notes.sceneFor(actions.show, shown, asItOpens, error);
            uc::Module* its = found ? registry.find(shown.module) : nullptr;
            if (!its) {
                tell("That cannot be shown: " + (error.empty() ? "this version has no \"" + shown.module + "\"" : error) + ".", now);
            } else if (asItOpens && its != module) {
                useModule(its, its->defaultScene());
            } else {
                // (The module already on screen is shown as it opens the way a place is: Backspace
                // goes back to where the reader was.)
                if (asItOpens) shown = its->defaultScene();
                Bookmark place;
                place.name = actions.show;
                place.scene = shown;
                toOpen = place;
            }
            uc::log::info("note: show %s", actions.show.c_str());
        }
        if (!actions.openUrl.empty()) {
            // Only ever an https address out of one of the program's own notes pages (kit/Notes.h).
            // A script's run must not open a window over the user's work: it only says what it would do.
            if (options.background)
                uc::log::info("would open %s", actions.openUrl.c_str());
            else {
                std::string address;
                const bool web = uc::noteLinkKind(actions.openUrl, address) == uc::NoteLinkKind::Web;
                const INT_PTR opened = web ? reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", uc::toWide(address).c_str(), nullptr,
                                                                                     nullptr, SW_SHOWNORMAL))
                                           : 0;
                if (opened <= 32) tell("Windows could not open that page in a web browser.", now);
                uc::log::info("opened %s: %s", actions.openUrl.c_str(), opened > 32 ? "yes" : "no");
            }
        }
        if (toOpen) {
            const Bookmark& bookmark = *toOpen;
            uc::Module* its = registry.find(bookmark.scene.module);
            if (!its) {
                tell("\"" + bookmark.name + "\" is for a kind of fractal this version does not have.", now);
            } else if (its != module) {
                useModule(its, bookmark.scene);
            } else {
                uc::Scene next = bookmark.scene;
                module->tidy(next);
                const bool same = module->samePicture(scene, next);
                scene.params = next.params;
                scene.colour = next.colour;
                forgetUndo();
                if (same) {
                    history.userMoves(animator.target());
                    glideTo(next.view);  // the same picture: fly there
                } else {
                    startPicture(next.view);  // a different one: there is nothing to fly across
                }
                colourPhase = 0.0;
                redraw = true;
            }
            uc::log::info("bookmark opened: %s", bookmark.name.c_str());
        }
        if (actions.addBookmark || (!typing && pressed(input, 'B'))) {
            uc::Scene saved = scene;
            saved.colour.offset = wrapped(saved.colour.offset + colourPhase);  // the colours as they look this moment
            // A view that has been turning for an hour is thousands of degrees round: kept as the same
            // view within half a turn of nought.
            if (module->viewKind(scene) == uc::ViewKind::Orbit) saved.view = uc::nearestTurn(uc::View2D{}, saved.view);
            std::string error;
            const uc::Image picture = uc::thumbnail(pictureNow(kThumbnailWait), kThumbnailWidth, kThumbnailHeight);
            if (const Bookmark* made = mine.add("", saved, picture, error))
                uc::log::info("bookmark added: %s (%s)", made->name.c_str(), made->id.c_str());
            else
                tell("The bookmark could not be saved: " + error + ".", now);
            redraw = shortcut = true;
        }
        if (!actions.renameId.empty()) {
            std::string error;
            if (mine.rename(actions.renameId, actions.renameTo, error))
                uc::log::info("bookmark renamed: %s", actions.renameTo.c_str());
            else
                tell("The bookmark could not be renamed: " + error + ".", now);
            redraw = true;
        }
        if (actions.coloursEdited) shelf.notice(scene.colour, true);
        if (!actions.savePalette.empty()) {
            std::string error;
            if (shelf.save(actions.savePalette, scene.colour.stops, error)) {
                scene.colour.palette = PaletteShelf::tidyName(actions.savePalette);  // the colours on screen are that palette now
                uc::log::info("palette saved: %s (%zu colours)", scene.colour.palette.c_str(), scene.colour.stops.size());
            } else {
                tell("The palette could not be saved: " + error + ".", now);
            }
            redraw = true;
        }
        if (!actions.removePalette.empty()) {
            std::string error;
            // A script's palettes are test files: deleted outright, not sent to the user's Recycle Bin.
            if (shelf.remove(actions.removePalette, !options.background, error))
                uc::log::info("palette removed: %s", actions.removePalette.c_str());
            else
                tell("The palette could not be deleted: " + error + ".", now);
            redraw = true;
        }
        if (!actions.removeId.empty()) {
            std::string error;
            // A script's bookmarks are test files: deleted outright, not sent to the user's Recycle Bin.
            if (mine.remove(actions.removeId, !options.background, error))
                uc::log::info("bookmark deleted: %s", actions.removeId.c_str());
            else
                tell("The bookmark could not be deleted: " + error + ".", now);
            redraw = true;
        }
        if (uc::paletteFor(scene.colour).name != paletteBefore) uc::log::info("palette: %s", uc::paletteFor(scene.colour).name.c_str());

        // ---- Saving the picture ----
        // The deepest a picture this many pixels tall can be drawn, with smoothing: deep enough, its
        // points are closer together than the arithmetic can tell apart, and smoothing, which packs
        // them closer still, is given up first. Says so if it had to be.
        const auto smoothingFor = [&](const uc::Scene& picture, int tall, int asked) {
            const auto tooFine = [&](int samples) {
                const double shortest = module->shortestView(context, picture, tall * samples);
                return shortest > 0.0 && picture.view.height < shortest;
            };
            int samples = asked;
            while (samples > 1 && tooFine(samples)) --samples;
            if (tooFine(samples))
                tell("This deep, a picture that size has more pixels than there is detail to fill them: it will look coarse.", now);
            else if (samples < asked)
                tell(samples > 1 ? "This deep, the picture can only be smoothed " + std::to_string(samples) + " \xC3\x97 " +
                                       std::to_string(samples) + "."
                                 : "This deep, the picture cannot be smoothed: it is saved without.",
                     now);
            return samples;
        };
        if (actions.saveVideo) {
            const Film film = filmOf(*module, scene);
            if (saver.working() || filmer.working()) {
                tell("Something is still being saved. Wait for it, or cancel it first.", now);
            } else if (film.kind != FilmKind::None) {
                VideoSaver::Request request;
                request.kind = film.kind;
                request.width = actions.videoWidth;
                request.height = actions.videoHeight;
                request.framesASecond = actions.videoRate;
                request.seconds = actions.videoSeconds;
                // The picture as it is on screen this moment, as for a wallpaper; and for a journey,
                // the opening view in the same shape.
                request.scene = scene;
                request.scene.view = viewForPicture(scene.view, width, height, request.width, request.height);
                request.from = viewForPicture(module->openingView(scene), width, height, request.width, request.height);
                if (module->viewKind(scene) == uc::ViewKind::Orbit) request.scene.view = uc::nearestTurn(uc::View2D{}, request.scene.view);
                request.colourPhase = colourPhase;
                request.folder = videosFolder;
                request.samples = smoothingFor(uc::withChoicesFixed(*module, request.scene), request.height,
                                               module->smoothsItself() ? 1 : actions.videoSamples);
                saver.dismiss();
                if (!filmer.start(*module, request)) saveEnded = now;
                ui.setVideoOpen(false);
                redraw = true;
            }
        }
        if (actions.saveWallpaper || wantWallpaper || actions.savePoster) {
            if (saver.working() || filmer.working()) {
                tell("Something is still being saved. Wait for it, or cancel it first.", now);
            } else {
                filmer.dismiss();
                PictureSaver::Request request;
                request.what = actions.savePoster ? "poster" : "wallpaper";
                if (actions.savePoster) {
                    request.width = actions.posterWidth;
                    request.height = actions.posterHeight;
                } else {
                    request.width = model.screenWidth;
                    request.height = model.screenHeight;
                }
                // What is on screen this moment: this view (and whatever more the picture's shape has
                // room for) in these colours, wherever cycling has carried them. What the module chooses
                // from the view (an automatic iteration limit) is settled first, from the view on screen:
                // a taller picture must not be drawn with a lower limit than the window has.
                request.scene = uc::withChoicesFixed(*module, scene);
                request.scene.view = viewForPicture(scene.view, width, height, request.width, request.height);
                if (module->viewKind(scene) == uc::ViewKind::Orbit) request.scene.view = uc::nearestTurn(uc::View2D{}, request.scene.view);
                request.scene.colour.offset = wrapped(scene.colour.offset + colourPhase);
                request.scene.colour.cycle = 0.0;  // the scene saved beside the picture is that picture, standing still
                request.folder = picturesFolder;
                // (A big picture's points are closer together than the window's.)
                request.samples = smoothingFor(request.scene, request.height, module->smoothsItself() ? 1 : ui.smoothing());
                if (!saver.start(*module, request)) saveEnded = now;
                redraw = true;
            }
        }
        if (actions.cancelSave) {
            saver.cancel();
            filmer.cancel();
            redraw = true;
        }
        if (actions.dismissSave) {
            saver.dismiss();
            filmer.dismiss();
            redraw = true;
        }
        const bool pictureSaved = saver.state() == PictureSaver::State::Done, videoSaved = filmer.state() == VideoSaver::State::Done;
        if (actions.showSaved && (pictureSaved || videoSaved)) {
            const fs::path file = videoSaved ? filmer.file() : saver.file();
            // A script's run must not open a window over the user's work: it only says what it would do.
            if (options.background) {
                uc::log::info("would show %s in its folder", uc::pathUtf8(file).c_str());
            } else {
                const std::wstring pick = L"/select,\"" + file.wstring() + L"\"";
                ShellExecuteW(nullptr, L"open", L"explorer.exe", pick.c_str(), nullptr, SW_SHOWNORMAL);
            }
        }
        // "Report a problem" opens the public repository's forms in the user's browser, and "Show
        // the log file" the folder the log is in, for attaching to a report. The program sends nothing.
        if (actions.reportProblem) {
            if (options.background) {
                uc::log::info("would open %s", UC_REPORT_URL);
            } else {
                const INT_PTR opened = reinterpret_cast<INT_PTR>(
                    ShellExecuteW(nullptr, L"open", uc::toWide(UC_REPORT_URL).c_str(), nullptr, nullptr, SW_SHOWNORMAL));
                if (opened <= 32) tell(std::string("Windows could not open a web browser. The address is ") + UC_REPORT_URL, now);
                uc::log::info("opened %s: %s", UC_REPORT_URL, opened > 32 ? "yes" : "no");
            }
        }
        if (actions.showLog) {
            std::error_code ec;
            const fs::path file = uc::log::file().empty() ? fs::path() : fs::absolute(uc::log::file(), ec);
            if (file.empty()) {
                tell("There is no log file: the program could not write one where it is, nor with Windows' temporary files.", now);
            } else if (options.background) {
                uc::log::info("would show %s in its folder", uc::pathUtf8(file).c_str());
            } else {
                const std::wstring pick = L"/select,\"" + file.wstring() + L"\"";
                ShellExecuteW(nullptr, L"open", L"explorer.exe", pick.c_str(), nullptr, SW_SHOWNORMAL);
            }
        }
        if (saver.working() || filmer.working()) {
            // (Ambient mode counts as busy: its motion should stay smooth.)
            const bool busy = now - lastInput < kInterfaceLinger || animator.moving() || wander.on();
            const double stepStart = seconds();
            if (saver.working())
                saver.step(context, busy ? kSaveSliceBusy : kSaveSliceIdle);
            else
                filmer.step(context, busy ? kSaveSliceBusy : kSaveSliceIdle);
            if (busy) slowestBusySave = std::max(slowestBusySave, seconds() - stepStart);
        }
        const bool savingNow = saver.working() || filmer.working();
        if (saverWorking && !savingNow) {
            saveEnded = seconds();
            redraw = true;
        }
        saverWorking = savingNow;
        // A finished picture's line clears itself in time; one about a failure waits to be read.
        // (In ambient mode the line is not on screen: its time starts when the panels are back.)
        if (wander.on() && !savingNow) saveEnded = now;
        if ((pictureSaved || videoSaved) && !savingNow && now - saveEnded > kSavedLineSeconds && !ui.overSaving()) {
            saver.dismiss();
            filmer.dismiss();
            redraw = true;
        }

        // ---- Ambient mode: where the view goes by itself ----
        if (wander.on()) {
            // What there is to visit: the places of the kind of fractal on screen, and the user's own
            // bookmarks of it.
            // (Not those with nothing in them until somebody draws: nobody will, here.)
            std::vector<const Bookmark*> stops;
            const auto worthAStop = [&](const Bookmark& stop) {
                uc::Scene there = stop.scene;
                module->tidy(there);
                return module->showsByItself(there);
            };
            if (places)
                for (const Bookmark& place : places->all())
                    if (worthAStop(place)) stops.push_back(&place);
            for (const Bookmark& bookmark : mine.all())
                if (registry.find(bookmark.scene.module) == module && worthAStop(bookmark)) stops.push_back(&bookmark);
            // A place's settings, for the picture on screen to take when the place is the same picture
            // somewhere else: all but what the picture keeps about itself as it stands (a Julia set's
            // map; the age of an attractor's points, which would all start again if it were put back).
            const auto settingsOf = [&](const uc::Scene& place) {
                auto params = place.params;
                for (const uc::ParamSpec& spec : module->params()) {
                    if (!spec.aboutView) continue;
                    const auto kept = scene.params.find(spec.id);
                    if (kept != scene.params.end())
                        params[spec.id] = kept->second;
                    else
                        params.erase(spec.id);
                }
                return params;
            };
            const Wander::Action action =
                wander.update(now, !unfinished && !failed, orbit ? kWanderOrbitRest : kWanderRest, !stops.empty());
            if (action == Wander::Action::Leave) {
                bool going = false;
                for (size_t tries = 0; tries < stops.size() && !going; ++tries) {
                    const Bookmark& stop = *stops[static_cast<size_t>(wander.next(static_cast<int>(stops.size())))];
                    uc::Scene next = stop.scene;
                    module->tidy(next);
                    if (!module->samePicture(scene, next)) {
                        // A different picture: there is nothing to travel across. This one dims, and
                        // that one comes up in its place.
                        wander.cut(now);
                    } else if (orbit) {
                        // Another view of the same thing: round to it, the short way.
                        wanderFromView = animator.view();
                        wanderToView = uc::nearestTurn(wanderFromView, uc::tidiedOrbit(next.view));
                        if (std::fabs(wanderToView.x - wanderFromView.x) < 1.0 && std::fabs(wanderToView.y - wanderFromView.y) < 1.0 &&
                            std::fabs(std::log(wanderToView.height / wanderFromView.height)) < 0.02)
                            continue;  // it is there already
                        wander.travel(now, kWanderOrbitTrip);
                    } else {
                        // The same picture somewhere else: a journey there, no deeper or further out
                        // than the view is allowed to go.
                        const double tallest = module->openingView(next).height * kWidestView;
                        uc::View2D to = next.view;
                        to.height = std::min(std::max(to.height, std::max(module->shortestView(context, next, height), 1e-300)), tallest);
                        const uc::Journey journey(animator.view(), to, tallest);
                        if (journey.length() < 0.05) continue;  // it is there already
                        if (std::min(animator.view().height, to.height) < kWanderFinestPixel * height) {
                            // Too deep to be drawn as fast as it would go by: this one dims and that
                            // one comes up, as for another picture.
                            wander.cut(now);
                        } else {
                            wanderJourney = journey;
                            wander.travel(now, uc::journeySeconds(journey.length(), kWanderPace, kWanderRamp));
                        }
                    }
                    wanderTo = next;
                    wanderName = stop.name;
                    going = true;
                    if (wander.phase() == Wander::Phase::Travelling) {
                        wanderFromColour = scene.colour;
                        // What says which picture this is, is the same already. What the program can
                        // choose for itself (the count of iterations) it chooses on the way: a place's
                        // own count is for that place, and is too many or too few for the views between.
                        scene.params = settingsOf(next);
                        for (const uc::ParamSpec& spec : module->params())
                            if (spec.automatic) scene.params[spec.id] = 0.0;
                        module->tidy(scene);
                        applyLimits();
                        caption = wanderName;
                        captionSince = now;
                        uc::log::info("wander: to %s, %.0f seconds", wanderName.c_str(), wander.journeySeconds());
                    } else {
                        uc::log::info("wander: on to %s", wanderName.c_str());
                    }
                }
                if (!going) wander.stay(now);
            } else if (action == Wander::Action::Switch) {
                if (module->samePicture(scene, wanderTo)) {
                    // The same picture somewhere too deep to travel to: the view goes there, and the
                    // way back (Backspace) is kept, as after a journey.
                    scene.params = settingsOf(wanderTo);
                    scene.colour = wanderTo.colour;
                    module->tidy(scene);
                    applyLimits();
                    animator.jumpTo(wanderTo.view);
                    moved = redraw = true;
                } else {
                    scene.params = wanderTo.params;
                    scene.colour = wanderTo.colour;
                    module->tidy(scene);
                    startPicture(wanderTo.view);
                }
                caption = wanderName;
                captionSince = now;
            } else if (action == Wander::Action::Arrived) {
                scene.params = arrivalSettings(*module, scene, wanderTo, settingsOf(wanderTo));
                scene.colour = wanderTo.colour;
                module->tidy(scene);
                applyLimits();
                animator.jumpTo(orbit ? wanderToView : wanderJourney.to());
                moved = redraw = true;
                uc::log::info("wander: at %s", wanderName.c_str());
            }
            if (wander.phase() == Wander::Phase::Travelling) {
                const double all = wander.journeySeconds(), gone = wander.travelled(now);
                double part = 0.0;
                if (orbit) {
                    part = uc::journeyAlong(1.0, all, all * 0.5, gone);
                    uc::View2D view = wanderFromView;
                    view.x += (wanderToView.x - wanderFromView.x) * part;
                    view.y += (wanderToView.y - wanderFromView.y) * part;
                    view.height *= std::pow(wanderToView.height / wanderFromView.height, part);
                    animator.jumpTo(view);
                } else {
                    const double along = uc::journeyAlong(wanderJourney.length(), all, kWanderRamp, gone);
                    animator.jumpTo(wanderJourney.at(along));
                    part = along / wanderJourney.length();
                }
                // The colours change over on the way, a little at a time.
                scene.colour = uc::blended(wanderFromColour, wanderTo.colour, part);
                moved = true;
            }
        }

        // Whether anything so far this frame really moved the view or sent it somewhere. A click, or a
        // push against a limit, did not.
        const bool sent = animator.view() != viewBeforeInput || animator.target() != targetBeforeInput;
        // (The wheel lets go of the handle it was rolling when the view is sent anywhere: the
        // handle is no longer where the pointer is.)
        if (sent && !rolledNow) rolled = -1;
        if (animator.update(dt)) moved = true;
        scene.view = animator.view();
        // A picture that moves by itself moves now: its points go on, and it may turn its own view.
        const uc::View2D viewBefore = scene.view;
        const bool animated = module->animate(scene, dt);
        // A thing in space that is not turning by itself is circled slowly in ambient mode; or, if
        // it is not to be taken all the way round (Module::ambientSwing), swung gently to and fro.
        bool swinging = false;
        if (wander.on() && orbit && wander.phase() != Wander::Phase::Travelling && scene.view == viewBefore) {
            const double swing = module->ambientSwing(scene);
            if (swing > 0.0) {
                swingClock += dt;
                const double to = swing * std::sin(2.0 * 3.14159265358979 / kWanderSwingSeconds * swingClock);
                scene.view.x += to - swingAt;
                swingAt = to;
                swinging = true;
            } else {
                scene.view.x += kWanderTurn * dt;
            }
        }
        if (!swinging) swingClock = swingAt = 0.0;
        const bool turned = scene.view != viewBefore;
        if (turned) {
            animator.panBy(scene.view.x - viewBefore.x, scene.view.y - viewBefore.y);
            scene.view = animator.view();
        }
        // Where the view comes to rest is noted for Backspace. A view that is turning by itself is at
        // rest all the same: it is noted when the user lets go of it, and after that only followed.
        if (sent || animator.moving()) steered = true;
        if (!animator.moving() && !dragging && !moved) {
            if (steered || !turned)
                history.rests(animator.view());
            else
                history.drifts(animator.view());
            steered = false;
        }

        // ---- The point tools, now that this frame's view is settled ----
        const uc::ProbeTools toolsNow = module->probeTools(scene);
        // (In ambient mode the picture has the window to itself.)
        const bool wantCompanion = showCompanion && !toolsNow.companion.empty() && !wander.on();
        const bool wantPath = (showPath || toolsNow.overlayNow) && !toolsNow.overlay.empty() && !wander.on();
        const uc::Probe probeBefore = probe;
        if (input.mouseMoved) pointerSeen = true;
        if (wantCompanion || wantPath) {
            if (clicked) {
                const uc::Point2D at = uc::planeFromPixel(scene.view, width, height, pressX + 0.5, pressY + 0.5);
                probe = {at.x, at.y, true};
                followPending = false;
                uc::log::info("point held: x %.17g, y %.17g", probe.x, probe.y);
            } else if (letGo && probe.held) {
                probe.held = false;
                followPending = true;
                uc::log::info("point let go");
            }
            // A point that is not held follows the pointer: when the pointer moves, and when the picture
            // moves under it.
            if (!probe.held && pointerSeen && !onPanel && (input.mouseMoved || moved || followPending)) {
                const uc::Point2D at = uc::planeFromPixel(scene.view, width, height, input.mouseX + 0.5, input.mouseY + 0.5);
                probe.x = at.x;
                probe.y = at.y;
                followPending = false;
            }
        }
        if (probe.x != probeBefore.x || probe.y != probeBefore.y || probe.held != probeBefore.held) redraw = true;
        const bool hadCompanion = haveCompanion;
        haveCompanion = wantCompanion && module->companion(scene, probe, companion);
        if (haveCompanion != hadCompanion) redraw = true;

        UiOverlay lines;
        if (wantPath && (probe.held || pointerSeen || toolsNow.overlayNow)) {
            uc::Overlay over;
            module->overlay(scene, probe, over);
            lines.held = probe.held;
            const auto pixelOf = [&](const uc::Point2D& p) { return uc::pixelFromPlane(scene.view, width, height, p.x, p.y); };
            const auto onScreen = [&](const uc::Point2D& p) { return p.x >= 0.0 && p.y >= 0.0 && p.x <= width && p.y <= height; };
            const size_t count = over.path.size();
            for (size_t i = 0; i < count; ++i) {
                const uc::Point2D here = pixelOf(over.path[i]);
                if (onScreen(here) && !over.curve)
                    lines.dots.push_back(
                        {static_cast<float>(here.x), static_cast<float>(here.y), static_cast<float>(i) / static_cast<float>(count)});
                if (i == 0) continue;
                // A path's points can be astronomically far off the picture: only the part near it is drawn.
                uc::Point2D a = pixelOf(over.path[i - 1]), b = here;
                if (uc::clipSegment(a, b, -width * 0.5, -height * 0.5, width * 1.5, height * 1.5))
                    lines.path.push_back({static_cast<float>(a.x), static_cast<float>(a.y), static_cast<float>(b.x),
                                          static_cast<float>(b.y), static_cast<float>(i) / static_cast<float>(count)});
            }
            for (const uc::Point2D& dot : over.dots) {
                const uc::Point2D at = pixelOf(dot);
                if (onScreen(at)) lines.dots.push_back({static_cast<float>(at.x), static_cast<float>(at.y), 0.3f});
            }
            for (const uc::Point2D& mark : over.marks) {
                const uc::Point2D at = pixelOf(mark);
                if (onScreen(at)) lines.marks.push_back({static_cast<float>(at.x), static_cast<float>(at.y)});
            }
        }
        // Things the module has moving over the picture. A line is cut where it leaves the picture
        // (its points can be far outside), and each piece that shows is drawn by itself.
        if (!orbit && !wander.on() && width > 0 && height > 0) {
            uc::Traces traces;
            module->traces(scene, traces);
            for (const uc::Spot& spot : traces.spots) {
                const uc::Point2D at = uc::pixelFromPlane(scene.view, width, height, spot.x, spot.y);
                if (at.x >= -8.0 && at.y >= -8.0 && at.x <= width + 8.0 && at.y <= height + 8.0)
                    lines.spots.push_back(
                        {static_cast<float>(at.x), static_cast<float>(at.y), spot.red, spot.green, spot.blue, spot.hollow});
            }
            for (const uc::Trace& trace : traces.lines) {
                const size_t count = trace.points.size();
                if (count == 0) continue;
                const auto begin = [&]() {
                    UiTrail piece;
                    piece.red = trace.red;
                    piece.green = trace.green;
                    piece.blue = trace.blue;
                    piece.strength = trace.strength;
                    piece.fades = trace.fades;
                    return piece;
                };
                const auto ageOf = [&](size_t i) {
                    return count > 1 ? 1.0f - static_cast<float>(i) / static_cast<float>(count - 1) : 0.0f;
                };
                UiTrail piece = begin();
                uc::Point2D before = uc::pixelFromPlane(scene.view, width, height, trace.points[0].x, trace.points[0].y);
                for (size_t i = 1; i < count; ++i) {
                    const uc::Point2D here = uc::pixelFromPlane(scene.view, width, height, trace.points[i].x, trace.points[i].y);
                    uc::Point2D a = before, b = here;
                    const bool shows = uc::clipSegment(a, b, -width * 0.5, -height * 0.5, width * 1.5, height * 1.5);
                    if (shows) {
                        if (piece.points.empty() || std::fabs(a.x - before.x) > 1e-3 || std::fabs(a.y - before.y) > 1e-3) {
                            if (piece.points.size() > 1) lines.trails.push_back(std::move(piece));
                            piece = begin();
                            piece.points.push_back({static_cast<float>(a.x), static_cast<float>(a.y), ageOf(i - 1)});
                        }
                        piece.points.push_back({static_cast<float>(b.x), static_cast<float>(b.y), ageOf(i)});
                    }
                    // (Cut short at the far end, by more than rounding: the piece ends here.)
                    if (!shows || std::fabs(b.x - here.x) > 1e-3 || std::fabs(b.y - here.y) > 1e-3) {
                        if (piece.points.size() > 1) lines.trails.push_back(std::move(piece));
                        piece = begin();
                    }
                    before = here;
                }
                // The thing itself, at the line's new end, if that is in the picture.
                const uc::Point2D newest =
                    uc::pixelFromPlane(scene.view, width, height, trace.points[count - 1].x, trace.points[count - 1].y);
                const bool lastShows = newest.x >= -8.0 && newest.y >= -8.0 && newest.x <= width + 8.0 && newest.y <= height + 8.0;
                if (trace.head && lastShows) {
                    if (piece.points.empty()) piece.points.push_back({static_cast<float>(newest.x), static_cast<float>(newest.y), 0.0f});
                    piece.head = true;
                    lines.trails.push_back(std::move(piece));
                } else if (piece.points.size() > 1) {
                    lines.trails.push_back(std::move(piece));
                }
            }
        }
        // The brush, as a ring round the pointer, on a picture that is drawn on.
        if (brush > 0.0 && pointerSeen && !onPanel && grabbed < 0) {
            const double reach = brush / scene.view.height * height;  // in pixels
            if (reach >= 1.5 && reach < 4.0 * (width + height)) {
                UiTrail ring;
                ring.fades = false;
                ring.strength = stroking ? 1.0f : 0.7f;
                const int corners = 48;
                for (int i = 0; i <= corners; ++i) {
                    const double turn = 6.283185307179586 * i / corners;
                    ring.points.push_back({static_cast<float>(input.mouseX + 0.5 + reach * std::cos(turn)),
                                           static_cast<float>(input.mouseY + 0.5 + reach * std::sin(turn)), 0.0f});
                }
                lines.trails.push_back(std::move(ring));
            }
        }
        // The handles, where they are now (one may just have been moved or taken away).
        if (!orbit && !wander.on()) {
            handlePlaces = module->handles(scene);
            for (const uc::Handle& place : handlePlaces) {
                const uc::Point2D at = uc::pixelFromPlane(scene.view, width, height, place.x, place.y);
                lines.handles.push_back({static_cast<float>(at.x), static_cast<float>(at.y), 0.0f});
                lines.otherHandles.push_back(place.other);
                lines.minorHandles.push_back(place.minor);
                lines.handleSizes.push_back(place.size);
            }
            lines.hotHandle =
                grabbed >= 0 ? grabbed
                             : (rolled >= 0 ? rolled : (onPanel || !pointerSeen ? -1 : handleAt(input.mouseX + 0.5, input.mouseY + 0.5)));
            if (lines.hotHandle >= static_cast<int>(handlePlaces.size())) lines.hotHandle = -1;
        }
        ui.overlay(lines);
        ui.endFrame();

        PanelFade::Frame fading;
        fading.dt = dt;
        fading.pointerMoved = input.mouseMoved;
        fading.navigating = navigating;
        fading.engaged = actions.engaged;
        fading.keyPressed = shortcut;
        fade.update(fading);

        // In ambient mode the colours drift a little all the while, if they are not cycling already.
        const bool cycling = scene.colour.cycle != 0.0 || (wander.on() && module->coloursDrift(scene));
        if (cycling) colourPhase = wrapped(colourPhase + (scene.colour.cycle != 0.0 ? scene.colour.cycle : kWanderCycle) * dt);

        // ---- Shaders edited on disk reload by themselves ----
        if (now >= nextShaderCheck) {
            nextShaderCheck = now + 0.5;
            if (shaders.reloadChanged() > 0) redraw = true;
        }

        // ---- Draw, if the picture or the panels have anything new to show ----
        // The words in the status line count as something new too: "sharpening" must go when the picture is
        // finished, and a message when its time is up, though nothing else has changed.
        const std::string words = model.status + '\n' + model.activity + '\n' + model.problem;
        const bool interfaceLive = fade.busy() || now - lastInput < kInterfaceLinger || typing || words != wordsDrawn;
        // While Windows is not showing the window (the PC is locked, the screen is asleep), a picture
        // being saved does not wait on a screen that will not come: it works on, and looks now and then
        // to see whether the window is showing again.
        const bool savingUnseen = savingNow && !lastShown && now < nextShowTry;
        if (savingUnseen) {
            // Nothing to draw or wait for: the save has its turn at the top of the next pass.
        } else if (moved || redraw || unfinished || cycling || animated || interfaceLive || savingNow || wander.on() ||
                   (haveCompanion && companionPicture && companionUnfinished)) {
            wordsDrawn = words;
            if (lastShown) gpu.waitForFrame();
            const double frameStart = seconds();
            const uc::Drawn result = drawAll(gpu.backBuffer(), frosted, moved || reshaping, kSharpenSeconds);
            unfinished = result == uc::Drawn::Unfinished;
            failed = result == uc::Drawn::Failed;  // tried again when a shader is reloaded or anything else changes
            // (Asked to, the graphics are waited for, so that how long this frame's drawing kept
            // them busy is timed: Gpu's log lines say the longest. A frame is otherwise sent and
            // left, and a module that drew too much in one would show only by stopping the driver.)
            if (options.timeFrames) gpu.finish();
            const double drawn = seconds() - frameStart;
            const bool shown = gpu.present();
            redraw = !shown;  // a frame Windows did not show (the PC is locked, say) is owed again
            lastShown = shown;
            if (!shown) nextShowTry = now + 0.5;
            ++frames;
            gpu.drainDebugMessages();
            if (moved || reshaping) {
                const double spent = seconds() - frameStart;
                ++movingFrames;
                movingSeconds += spent;
                slowestMoving = std::max(slowestMoving, spent);
                movingDrawSeconds += drawn;
                slowestMovingDraw = std::max(slowestMovingDraw, drawn);
            }
            if (gpu.lost()) {
                // The graphics driver has given out (it was updated, or crashed and was restarted),
                // and everything kept on the card went with it. The sure way back is a fresh start
                // on the same picture: the scene is saved and the program starts itself again.
                const fs::path kept = dataFolder / L"recovered.json";
                std::error_code ignored;
                fs::create_directories(dataFolder, ignored);
                const bool again = options.recovered && seconds() - started < kLostAgainSeconds;
                exitCode = 1;
                if (again) {
                    stopWith(options,
                             "The graphics driver has stopped twice in a row, so the program is closing. A newer graphics driver, "
                             "or restarting the PC, is the likeliest cure.",
                             1);
                } else if (uc::saveScene(kept, scene) &&
                           startAgain(kept, options.runSeconds > 0.0 ? options.runSeconds - (seconds() - started) : 0.0)) {
                    say("the graphics driver stopped; starting again from " + uc::pathUtf8(kept));
                    exitCode = 0;
                } else {
                    stopWith(options,
                             "The graphics driver stopped, and the program could not start itself again. Please start it again by hand.",
                             1);
                }
                break;
            }
            if (!shown && !savingNow) Sleep(50);  // nothing is being shown: nothing to hurry for
        } else {
            // (A driver that has given out is found when something is drawn: so draw.)
            if (gpu.lost()) redraw = true;
            // Nothing to draw. Wake for the next message, or soon enough to notice the panels' time is up.
            MsgWaitForMultipleObjects(0, nullptr, FALSE, 30, QS_ALLINPUT);
        }

        input.endFrame();
    }

    saver.cancel();  // closing the window abandons a picture that was still being saved
    filmer.cancel();
    if (slowestBusySave > 0.0) uc::log::info("saving: its longest turn while the user was busy took %.1f ms", slowestBusySave * 1000.0);

    // "Drawing" is our own work; "with the wait" adds the wait for the screen's next refresh.
    const double count = movingFrames ? static_cast<double>(movingFrames) : 1.0;
    uc::log::info(
        "frames: %lld drawn; %lld while moving: drawing took %.2f ms on average, %.2f ms at most; with the wait, %.2f and %.2f ms", frames,
        movingFrames, movingDrawSeconds / count * 1000.0, slowestMovingDraw * 1000.0, movingSeconds / count * 1000.0,
        slowestMoving * 1000.0);
    const uc::Point2D lastCentre = uc::centreOf(scene.view);
    uc::log::info("last view: x %.17g, y %.17g, height %.17g, %.0f iterations", lastCentre.x, lastCentre.y, scene.view.height,
                  module->effective(scene, "iterations"));
    if (!scene.view.origin.isZero()) {
        const uc::BigPoint exact = uc::exactCentre(scene.view);
        // As many digits as it takes to say where a view this small is, and a few more.
        const int digits = std::min(static_cast<int>(std::max(-std::log10(scene.view.height), 0.0)) + 12, 330);
        uc::log::info("last view, to more digits: x %s, y %s", exact.x.decimal(digits).c_str(), exact.y.decimal(digits).c_str());
    }
    std::string settings;
    for (const auto& setting : scene.params) {
        char text[64];
        std::snprintf(text, sizeof text, "%s%s %.17g", settings.empty() ? "" : ", ", setting.first.c_str(), setting.second);
        settings += text;
    }
    uc::log::info("last picture: %s: %s; point %s at %.17g %.17g; small picture %s, path %s", scene.module.c_str(), settings.c_str(),
                  probe.held ? "held" : "following", probe.x, probe.y, haveCompanion ? "on" : "off", showPath ? "on" : "off");
    uc::log::info("last colours: palette %s, offset %.4f, stretch %.4f, smoothness %.4f, cycle %.4f; panels %.2f; bookmarks %zu",
                  uc::paletteFor(scene.colour).name.c_str(), wrapped(scene.colour.offset + colourPhase), scene.colour.stretch,
                  scene.colour.smoothness, scene.colour.cycle, static_cast<double>(fade.alpha()), mine.all().size());

    if (!options.screenshotFile.empty() && !gpu.lost() && gpu.width() > 0 && gpu.height() > 0) {
        // What was on screen: the picture (its field is still there, so this only colours it again) with
        // the panels as they were last built.
        uc::Texture shot = gpu.createTexture(gpu.width(), gpu.height(), DXGI_FORMAT_R8G8B8A8_UNORM);
        uc::Image image;
        image.width = gpu.width();
        image.height = gpu.height();
        const bool frosted = fade.alpha() > 0.02f && backdrop.prepare(context, gpu.width(), gpu.height());
        // (A module this PC cannot draw shows its reason over an empty picture, and that is what was on screen.)
        const bool drawn =
            shot && (drawAll(shot.target.Get(), frosted, false, 0.0) != uc::Drawn::Failed || unable.count(module->info().id));
        if (!drawn || !gpu.read(shot, image.rgba) || !uc::savePng(options.screenshotFile, image)) {
            say("screenshot: " + uc::pathUtf8(options.screenshotFile) + " could not be written");
            if (exitCode == 0) exitCode = 1;
        }
    }
    return exitCode;
}
