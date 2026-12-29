#include "core/Window.h"

#include "core/Log.h"

#include <windowsx.h>

#include <algorithm>

namespace uc {

void Input::endFrame() {
    std::fill(std::begin(pressed), std::end(pressed), false);
    wheel = 0.0;
    mouseMoved = false;
    leftPresses = leftReleases = rightPresses = rightReleases = 0;
}

Window::~Window() {
    if (hwnd_) DestroyWindow(hwnd_);
}

bool Window::create(const WindowOptions& options) {
    HINSTANCE instance = GetModuleHandleW(nullptr);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = &Window::windowProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    if (options.iconResource != 0) {
        // The size each place wants, picked from the sizes the icon holds: the taskbar's and the title bar's.
        const auto sized = [&](int cx, int cy) {
            return static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(options.iconResource), IMAGE_ICON, GetSystemMetrics(cx),
                                                 GetSystemMetrics(cy), LR_DEFAULTCOLOR | LR_SHARED));
        };
        if (HICON large = sized(SM_CXICON, SM_CYICON)) wc.hIcon = large;
        wc.hIconSm = sized(SM_CXSMICON, SM_CYSMICON);
    }
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    wc.lpszClassName = L"UnbridledChaosWindow";
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        log::error("RegisterClassEx failed (%lu)", GetLastError());
        return false;
    }

    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    GetMonitorInfoW(monitor, &info);
    const RECT& work = info.rcWork;

    // Create on the primary monitor, then size the window for that monitor's DPI.
    hwnd_ = CreateWindowExW(0, wc.lpszClassName, options.title.c_str(), WS_OVERLAPPEDWINDOW, work.left + 50, work.top + 50,
                            options.windowedWidth, options.windowedHeight, nullptr, nullptr, instance, this);
    if (!hwnd_) {
        log::error("CreateWindowEx failed (%lu)", GetLastError());
        return false;
    }
    RECT frame{0, 0, options.windowedWidth, options.windowedHeight};
    AdjustWindowRectExForDpi(&frame, WS_OVERLAPPEDWINDOW, FALSE, 0, GetDpiForWindow(hwnd_));
    int w = std::min<int>(frame.right - frame.left, work.right - work.left);
    int h = std::min<int>(frame.bottom - frame.top, work.bottom - work.top);
    int x = work.left + ((work.right - work.left) - w) / 2;
    int y = work.top + ((work.bottom - work.top) - h) / 2;
    SetWindowPos(hwnd_, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);

    background_ = options.background;
    if (options.fullscreen) setFullscreen(true);
    if (background_) {
        // Shown at the back and not made the active window, in the one call.
        SetWindowPos(hwnd_, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    } else {
        ShowWindow(hwnd_, SW_SHOW);
        SetForegroundWindow(hwnd_);
    }

    RECT client;
    GetClientRect(hwnd_, &client);
    width_ = client.right - client.left;
    height_ = client.bottom - client.top;
    log::info("window: %dx%d, %s", width_, height_, fullscreen_ ? "fullscreen" : "windowed");
    return true;
}

bool Window::pumpMessages() {
    MSG msg;
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) {
            closed_ = true;
            break;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return !closed_;
}

void Window::close() {
    if (hwnd_) PostMessageW(hwnd_, WM_CLOSE, 0, 0);
}

bool Window::takeResized() {
    bool r = resized_;
    resized_ = false;
    return r;
}

void Window::fitToMonitor() {
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &info);
    const RECT& r = info.rcMonitor;
    SetWindowPos(hwnd_, background_ ? HWND_BOTTOM : HWND_TOP, r.left, r.top, r.right - r.left, r.bottom - r.top,
                 SWP_FRAMECHANGED | SWP_NOOWNERZORDER | (background_ ? SWP_NOACTIVATE : 0));
}

void Window::setFullscreen(bool on) {
    if (!hwnd_ || on == fullscreen_) return;
    LONG_PTR visible = GetWindowLongPtrW(hwnd_, GWL_STYLE) & WS_VISIBLE;
    if (on) {
        // The placement remembers a maximized window as maximized, which its rectangle alone would not.
        windowedPlacement_.length = sizeof(windowedPlacement_);
        GetWindowPlacement(hwnd_, &windowedPlacement_);
        SetWindowLongPtrW(hwnd_, GWL_STYLE, WS_POPUP | visible);
        fitToMonitor();
    } else {
        SetWindowLongPtrW(hwnd_, GWL_STYLE, WS_OVERLAPPEDWINDOW | visible);
        SetWindowPlacement(hwnd_, &windowedPlacement_);
        SetWindowPos(hwnd_, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    }
    fullscreen_ = on;
}

void Window::setTitle(const std::wstring& title) {
    if (hwnd_) SetWindowTextW(hwnd_, title.c_str());
}

// The mouse stays ours while any button is held, so a drag that leaves the window still ends properly.
void Window::updateCapture() {
    if (input_.leftDown || input_.rightDown || input_.middleDown)
        SetCapture(hwnd_);
    else
        ReleaseCapture();
}

LRESULT CALLBACK Window::windowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        auto* window = static_cast<Window*>(create->lpCreateParams);
        window->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(window));
    }
    auto* self = reinterpret_cast<Window*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self && self->hwnd_ == hwnd) return self->handleMessage(message, wParam, lParam);
    return DefWindowProcW(hwnd, message, wParam, lParam);
}

LRESULT Window::handleMessage(UINT message, WPARAM wParam, LPARAM lParam) {
    if (hook_) {
        LRESULT result = 0;
        if (hook_(hwnd_, message, wParam, lParam, result)) return result;
    }
    if ((message >= WM_KEYFIRST && message <= WM_KEYLAST) || (message >= WM_MOUSEFIRST && message <= WM_MOUSELAST)) ++input_.events;
    switch (message) {
    case WM_CLOSE:
        DestroyWindow(hwnd_);
        return 0;
    case WM_DESTROY:
        closed_ = true;
        hwnd_ = nullptr;
        PostQuitMessage(0);
        return 0;
    case WM_SIZE:
        minimized_ = wParam == SIZE_MINIMIZED;
        if (!minimized_) {
            int w = LOWORD(lParam);
            int h = HIWORD(lParam);
            if (w != width_ || h != height_) {
                width_ = w;
                height_ = h;
                resized_ = true;
            }
        }
        return 0;
    case WM_DISPLAYCHANGE:
        // The screen's resolution (or the monitor arrangement) changed: fill the monitor again.
        if (fullscreen_) fitToMonitor();
        return 0;
    case WM_DPICHANGED:
        if (!fullscreen_) {
            const RECT* r = reinterpret_cast<const RECT*>(lParam);
            SetWindowPos(hwnd_, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        }
        return 0;
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN: {
        UINT vk = static_cast<UINT>(wParam) & 0xFF;
        bool repeat = (lParam & (1 << 30)) != 0;
        if (!repeat) input_.pressed[vk] = true;
        input_.down[vk] = true;
        if (message == WM_SYSKEYDOWN) {
            if (vk == VK_F10) return 0;  // don't activate the (nonexistent) menu
            break;                       // Alt+F4 etc. go to DefWindowProc
        }
        return 0;
    }
    case WM_KEYUP:
    case WM_SYSKEYUP:
        input_.down[static_cast<UINT>(wParam) & 0xFF] = false;
        if (message == WM_SYSKEYUP) break;
        return 0;
    case WM_MENUCHAR:
        return MAKELRESULT(0, MNC_CLOSE);  // no beep on Alt+key
    case WM_SYSCOMMAND:
        // Tapping Alt would otherwise start the window-menu's own message loop, which swallows the next
        // key and stalls ours. Alt+Space (the window menu itself) is left alone.
        if ((wParam & 0xFFF0) == SC_KEYMENU && lParam != L' ') return 0;
        break;
    case WM_KILLFOCUS:
        std::fill(std::begin(input_.down), std::end(input_.down), false);
        input_.leftDown = input_.rightDown = input_.middleDown = false;
        break;
    case WM_MOUSEMOVE:
        input_.mouseX = GET_X_LPARAM(lParam);
        input_.mouseY = GET_Y_LPARAM(lParam);
        input_.mouseMoved = true;
        return 0;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
        input_.leftDown = message == WM_LBUTTONDOWN;
        if (input_.leftDown) {
            ++input_.leftPresses;
            input_.leftPressX = GET_X_LPARAM(lParam);
            input_.leftPressY = GET_Y_LPARAM(lParam);
        } else {
            ++input_.leftReleases;
        }
        updateCapture();
        return 0;
    case WM_RBUTTONDOWN:
    case WM_RBUTTONUP:
        input_.rightDown = message == WM_RBUTTONDOWN;
        if (input_.rightDown)
            ++input_.rightPresses;
        else
            ++input_.rightReleases;
        updateCapture();
        return 0;
    case WM_MBUTTONDOWN:
    case WM_MBUTTONUP:
        input_.middleDown = message == WM_MBUTTONDOWN;
        updateCapture();
        return 0;
    case WM_MOUSEWHEEL:
        // Kept as a fraction: smooth-scrolling mice and touchpads send less than a whole notch at a time.
        input_.wheel += static_cast<double>(GET_WHEEL_DELTA_WPARAM(wParam)) / WHEEL_DELTA;
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd_, message, wParam, lParam);
}

}  // namespace uc
