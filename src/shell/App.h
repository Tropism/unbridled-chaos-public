#pragma once
#include "PanelFade.h"

#include <filesystem>

struct AppOptions {
    bool fullscreen = false;
    bool background = false;               // open behind other windows without taking the keyboard
    bool timeFrames = false;               // wait for the graphics after each frame, so that Gpu times it
    double runSeconds = 0.0;               // quit by itself after this long (0 = until closed)
    std::filesystem::path sceneFile;       // open with this scene (empty: the Mandelbrot set's opening view)
    std::filesystem::path screenshotFile;  // on quitting, save the picture on screen here (empty: don't)
    // Where bookmarks are kept. Empty: "Unbridled Chaos" in the user's Documents, or, for a background
    // (scripted) run, a folder beside the program, so that tests never touch the user's own bookmarks.
    std::filesystem::path dataFolder;
    PanelFade::Mode panels = PanelFade::Mode::Automatic;  // whether the panels fade, stay, or are never shown
    // This run was started by an earlier one whose graphics driver gave out, to carry on from it.
    bool recovered = false;
};

// Opens the window and runs until it is closed. Returns the program's exit code.
int runApp(const AppOptions& options);
