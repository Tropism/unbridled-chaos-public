#pragma once
#include <windows.h>

#include <functional>
#include <string>
#include <utility>

namespace uc {

// What the keyboard and mouse did, gathered by the window between frames.
struct Input {
    bool down[256] = {};     // held now, by virtual-key code
    bool pressed[256] = {};  // went down since the last frame (auto-repeat ignored)
    int mouseX = 0;          // client pixels
    int mouseY = 0;
    bool mouseMoved = false;
    bool leftDown = false, rightDown = false, middleDown = false;  // held now
    // Presses and releases since the last frame, counted, so that a click quicker than a frame (a tap on
    // a touchpad, or any click while a frame is slow) is not missed. A button let go because the window
    // lost the keyboard is not a release.
    int leftPresses = 0, leftReleases = 0, rightPresses = 0, rightReleases = 0;
    int leftPressX = 0, leftPressY = 0;  // where the last left press was, in client pixels
    double wheel = 0.0;                  // wheel notches since the last frame (+ away from you)
    // Goes up with every key and mouse message, and is never reset: compare it with an earlier value to
    // tell whether the user has done anything since.
    unsigned events = 0;

    void endFrame();
};

struct WindowOptions {
    bool fullscreen = false;
    // Open behind every other window and leave the keyboard where it is. For automated runs, so a test
    // starting the app does not interrupt whoever is using the PC.
    bool background = false;
    int windowedWidth = 1600;  // client size in pixels
    int windowedHeight = 900;
    std::wstring title = L"Unbridled Chaos";
    // The number of an icon among the program's resources, for the title bar and the taskbar.
    // 0: Windows' plain one (the tests' windows, which have no resources).
    int iconResource = 0;
};

// The app's one window. It always opens on the primary monitor.
class Window {
public:
    Window() = default;
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;
    ~Window();

    bool create(const WindowOptions& options);
    // Handles pending messages. Returns false once the window has been closed.
    bool pumpMessages();
    void close();

    HWND hwnd() const { return hwnd_; }
    int width() const { return width_; }
    int height() const { return height_; }
    bool minimized() const { return minimized_; }
    bool takeResized();  // true once after the client size changes

    bool fullscreen() const { return fullscreen_; }
    void setFullscreen(bool on);
    void setTitle(const std::wstring& title);

    Input& input() { return input_; }

    // Lets someone else (the interface layer) see every message first. If the hook returns true the
    // message is finished with and `result` is what the window answers; otherwise the window handles it
    // as usual.
    using MessageHook = std::function<bool(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam, LRESULT& result)>;
    void setMessageHook(MessageHook hook) { hook_ = std::move(hook); }

private:
    static LRESULT CALLBACK windowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT handleMessage(UINT message, WPARAM wParam, LPARAM lParam);
    void fitToMonitor();
    void updateCapture();

    HWND hwnd_ = nullptr;
    int width_ = 0;
    int height_ = 0;
    bool minimized_ = false;
    bool resized_ = false;
    bool fullscreen_ = false;
    bool background_ = false;
    bool closed_ = false;
    WINDOWPLACEMENT windowedPlacement_{};  // where the window was before it went fullscreen
    Input input_;
    MessageHook hook_;
};

}  // namespace uc
