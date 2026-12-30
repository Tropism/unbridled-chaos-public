#include "App.h"
#include "Console.h"
#include "Headless.h"
#include "VideoSaver.h"

#include "core/CommandLine.h"
#include "core/Log.h"
#include "core/Paths.h"
#include "core/Text.h"
#include "core/Version.h"

#include <windows.h>

#include <objbase.h>

#include <filesystem>
#include <string>

namespace {

const char kUsage[] =
    "UnbridledChaos.exe [--scene FILE] [--fullscreen] [--panels auto|always|hidden] [--data FOLDER]\n"
    "                   [--run-seconds S] [--screenshot FILE] [--background] [--time-frames]\n"
    "UnbridledChaos.exe --render SCENE --out FILE [--size WxH] [--samples N] [--thumbnail WxH]\n"
    "UnbridledChaos.exe --video SCENE --out FILE [--size WxH] [--samples N] [--seconds S] [--fps N]\n"
    "UnbridledChaos.exe --compare FILE --with FILE [--tolerance N]\n"
    "any of the first three: [--adapter NAME] [--pretend LIST]\n"
    "\n"
    "--scene FILE       open with this scene file instead of the opening view\n"
    "--fullscreen       start fullscreen instead of in a window (F11 switches)\n"
    "--panels MODE      auto: the panels fade when not in use (the default); always: they stay; hidden: none\n"
    "--data FOLDER      keep bookmarks and saved pictures in this folder instead of \"Unbridled Chaos\" in\n"
    "                   Documents and in Pictures\n"
    "--run-seconds S    quit automatically after S seconds\n"
    "--screenshot FILE  on quitting, save what was on screen (the picture and the panels) as a PNG\n"
    "--background       open behind other windows and leave the keyboard alone (for automated runs)\n"
    "--time-frames      wait for the graphics after every frame, so that the log says how long the heaviest\n"
    "                   one kept them busy (for tools\\sweep.ps1; Windows stops a driver at two seconds)\n"
    "--render SCENE     draw a scene file to a PNG without opening a window, then exit\n"
    "--out FILE         with --render: the PNG to write\n"
    "--size WxH         with --render: the picture's size in pixels (default 1280x720); any size, a poster included\n"
    "--samples N        with --render: smooth the picture, each pixel the average of N x N points (1 to 8, default 1)\n"
    "--thumbnail WxH    with --render: shrink the finished picture to this size before saving it\n"
    "--video SCENE      make a video of a scene file without opening a window, then exit: the journey to its\n"
    "                   view from the opening view, a turn round a thing in space, or its colours going round\n"
    "--out FILE         with --video: the MP4 to write. --size (default 1280x720, both even) and --samples\n"
    "                   (default 2) are as for --render\n"
    "--seconds S        with --video: how long it lasts (default: a length that suits the journey)\n"
    "--fps N            with --video: frames a second (default 30)\n"
    "--compare FILE     compare two PNGs, then exit: 0 if alike, 1 if not, 2 if one cannot be read\n"
    "--with FILE        with --compare: the other PNG\n"
    "--tolerance N      with --compare: the average difference allowed, on a 0 to 255 scale (default 0.5)\n"
    "--adapter NAME     use the graphics adapter with NAME in its name (\"AMD\", say) instead of the fastest,\n"
    "                   or \"software\" for the one Windows works out on the processor: for trying the\n"
    "                   program on another card. (UC_ADAPTER in the environment does the same.)\n"
    "--pretend LIST     make this PC out to be less than it is, to see what the program does on a lesser one:\n"
    "                   any of no-doubles, no-extended-doubles, no-hardware, no-graphics, no-video,\n"
    "                   lost-after=SECONDS (the graphics driver gives out, once) and lost-again-after=SECONDS (every time),\n"
    "                   with commas between. (UC_PRETEND in the environment does the same.)\n"
    "--log FILE         write the log here instead of UnbridledChaos.log next to the program\n";

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    // Real pixels, not scaled. (Asked for by name: the first Windows 10s lack it, and a program
    // that names it outright does not start on them at all.)
    using Aware = BOOL(WINAPI*)(DPI_AWARENESS_CONTEXT);
    if (const auto aware = reinterpret_cast<Aware>(
            reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetProcessDpiAwarenessContext"))))
        aware(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    else
        SetProcessDPIAware();
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

    uc::CommandLine args(uc::programArguments());

    std::filesystem::path logFile = args.value(L"--log").value_or(L"");
    if (logFile.empty()) logFile = uc::programFolder() / L"UnbridledChaos.log";
    // A run started by another whose graphics driver gave out (--recovered and that run's number: the
    // program passes it to itself) waits for that one to go, and carries its log on.
    const auto recovered = args.number(L"--recovered");
    if (recovered) {
        if (HANDLE before = OpenProcess(SYNCHRONIZE, FALSE, static_cast<DWORD>(*recovered))) {
            WaitForSingleObject(before, 5000);
            CloseHandle(before);
        }
    }
    // (A program put where it may not write, under Program Files or on a locked stick, keeps its
    // log with Windows' temporary files: a fault there should not be the one with nothing to send.)
    if (!uc::log::init(logFile, recovered.has_value()) && !args.value(L"--log")) {
        std::error_code ec;
        const std::filesystem::path spare = std::filesystem::temp_directory_path(ec);
        if (!ec) uc::log::init(spare / L"UnbridledChaos.log", recovered.has_value());
    }
    uc::log::info("Unbridled Chaos %s", UC_VERSION);
    if (const auto pretend = args.value(L"--pretend")) SetEnvironmentVariableW(L"UC_PRETEND", pretend->c_str());
    // (Gpu::create goes by the environment, so that the tests can be pointed at a card as well.)
    if (const auto adapter = args.value(L"--adapter")) SetEnvironmentVariableW(L"UC_ADAPTER", adapter->c_str());

    AppOptions app;
    app.fullscreen = args.flag(L"--fullscreen");
    app.background = args.flag(L"--background");
    app.timeFrames = args.flag(L"--time-frames");
    app.recovered = recovered.has_value();
    app.sceneFile = args.value(L"--scene").value_or(L"");
    app.screenshotFile = args.value(L"--screenshot").value_or(L"");
    app.dataFolder = args.value(L"--data").value_or(L"");
    const std::wstring panels = args.value(L"--panels").value_or(L"auto");
    if (panels == L"always")
        app.panels = PanelFade::Mode::Always;
    else if (panels == L"hidden")
        app.panels = PanelFade::Mode::Hidden;
    else if (panels != L"auto")
        args.fail(L"--panels must be auto, always or hidden");
    if (auto seconds = args.number(L"--run-seconds")) {
        // 0 or less would mean "never quit", and a script that asked for a time limit must get one.
        if (*seconds > 0.0)
            app.runSeconds = *seconds;
        else
            args.fail(L"--run-seconds must be above 0");
    }

    const std::filesystem::path renderScene = args.value(L"--render").value_or(L"");
    const std::filesystem::path renderOut = args.value(L"--out").value_or(L"");
    const auto renderSize = args.size(L"--size");
    const auto thumbnailSize = args.size(L"--thumbnail");
    const auto renderSamples = args.number(L"--samples");
    const std::filesystem::path videoScene = args.value(L"--video").value_or(L"");
    const auto videoSeconds = args.number(L"--seconds");
    const auto videoRate = args.number(L"--fps");
    const std::filesystem::path compareA = args.value(L"--compare").value_or(L"");
    const std::filesystem::path compareB = args.value(L"--with").value_or(L"");
    const auto tolerance = args.number(L"--tolerance");

    const bool rendering = !renderScene.empty();
    const bool filming = !videoScene.empty();
    const bool comparing = !compareA.empty();
    const bool windowOnly = app.fullscreen || app.background || app.timeFrames || !app.sceneFile.empty() || !app.screenshotFile.empty() ||
                            app.runSeconds > 0.0 || !app.dataFolder.empty() || panels != L"auto";
    if (rendering && renderOut.empty()) args.fail(L"--render needs --out FILE");
    if (filming && renderOut.empty()) args.fail(L"--video needs --out FILE");
    if (!rendering && !filming && (!renderOut.empty() || renderSize || renderSamples))
        args.fail(L"--out, --size and --samples go with --render or --video");
    if (!rendering && thumbnailSize) args.fail(L"--thumbnail goes with --render");
    if (!filming && (videoSeconds || videoRate)) args.fail(L"--seconds and --fps go with --video");
    if (videoSeconds && (*videoSeconds < kShortestVideo || *videoSeconds > kLongestVideo)) args.fail(L"--seconds must be from 2 to 1800");
    if (videoRate && (*videoRate < 1.0 || *videoRate > 240.0 || *videoRate != static_cast<int>(*videoRate)))
        args.fail(L"--fps must be a whole number from 1 to 240");
    if (rendering && filming) args.fail(L"--render and --video cannot be used together");
    if (renderSamples && (*renderSamples < 1.0 || *renderSamples > 8.0 || *renderSamples != static_cast<int>(*renderSamples)))
        args.fail(L"--samples must be a whole number from 1 to 8");
    if (comparing && compareB.empty()) args.fail(L"--compare needs --with FILE");
    if (!comparing && (!compareB.empty() || tolerance)) args.fail(L"--with and --tolerance go with --compare");
    if (tolerance && *tolerance < 0.0) args.fail(L"--tolerance cannot be below 0");
    if ((rendering || filming) && comparing) args.fail(L"--render, --video and --compare cannot be used together");
    if ((rendering || filming || comparing) && windowOnly)
        args.fail(L"--render, --video and --compare do not open a window, so the window's options do not apply");

    int code = 2;
    if (!args.ok()) {
        // To the log and the terminal, never a dialog: a script that got an argument wrong must not be left waiting.
        say("UnbridledChaos.exe: " + uc::toUtf8(args.problem()) + "\n\n" + kUsage);
    } else if (rendering) {
        const auto size = renderSize.value_or(uc::CommandLine::Size{1280, 720});
        const auto shrunk = thumbnailSize.value_or(uc::CommandLine::Size{0, 0});
        code = renderSceneToFile(renderScene, renderOut, size.width, size.height, shrunk.width, shrunk.height,
                                 static_cast<int>(renderSamples.value_or(1.0)));
    } else if (filming) {
        const auto size = renderSize.value_or(uc::CommandLine::Size{1280, 720});
        code = renderVideoToFile(videoScene, renderOut, size.width, size.height, static_cast<int>(renderSamples.value_or(2.0)),
                                 videoSeconds.value_or(0.0), static_cast<int>(videoRate.value_or(30.0)));
    } else if (comparing) {
        code = comparePictures(compareA, compareB, tolerance.value_or(0.5));
    } else {
        code = runApp(app);
    }
    uc::log::info("exit %d", code);
    uc::log::shutdown();
    if (SUCCEEDED(com)) CoUninitialize();
    return code;
}
