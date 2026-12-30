#include "Ui.h"

#include "PictureSaver.h"

#include "core/Image.h"
#include "core/Log.h"
#include "core/Text.h"
#include "core/Version.h"

#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"
#include "imgui_internal.h"  // ClosePopupToLevel, for closeLists

#include <windowsx.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>

// Dear ImGui's Win32 backend leaves this for the app to declare.
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);

namespace {

// ---- The look. Sizes are in pixels at 100% scaling; the monitor's scaling is applied on top. ----
const float kMargin = 16.0f;       // between the panels and the window's edge
const float kPanelWidth = 304.0f;  // both side panels
const float kThumbGap = 12.0f;     // between the two columns of bookmark pictures
const float kBodySize = 16.0f;
const float kTitleSize = 22.0f;
const float kHeadingSize = 12.5f;
// The small picture in the corner: this share of the window's width, between these limits.
const float kCompanionShare = 0.2f;
const float kCompanionNarrowest = 220.0f;
const float kCompanionWidest = 520.0f;
const float kSaveLineWidest = 560.0f;  // the words about a picture being saved fold beyond this
// The notes: the short note's card at the top, the page reader down the right-hand side.
const float kNoteWidth = 560.0f;
const float kNoteNarrowest = 300.0f;  // with less room than this between the side panels, the card is left out
const float kReaderWidth = 470.0f;
const float kReaderShare = 0.46f;  // and never more than this share of the window's width
const float kNoteLeading = 1.34f;  // a line of a note is this many times the height of its letters
const float kNoteHeadingSize = 18.0f;
const char* const kContentsPage = "contents";

const ImVec4 kText{0.93f, 0.94f, 0.97f, 1.0f};
const ImVec4 kDim{0.93f, 0.94f, 0.97f, 0.56f};
const ImVec4 kAccent{1.0f, 0.69f, 0.18f, 1.0f};  // amber, after the opening palette
const ImVec4 kProblem{1.0f, 0.45f, 0.38f, 1.0f};
const ImVec4 kGlass{0.045f, 0.05f, 0.075f, 1.0f};  // the tint laid over the blurred picture
const float kGlassOverBlur = 0.62f;                // how much of that tint, when there is a blur behind
const float kGlassAlone = 0.88f;                   // and when there is not
const int kStripColumns = 96;
const uintmax_t kLargestThumbnailFile = 8u * 1024u * 1024u;

ImVec4 faded(const ImVec4& colour, float alpha) {
    return ImVec4(colour.x, colour.y, colour.z, colour.w * alpha);
}

const int kPanelFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoFocusOnAppearing |
                        ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoBringToFrontOnFocus;

ImTextureRef textureRef(ID3D11ShaderResourceView* view) {
    return ImTextureRef(static_cast<ImTextureID>(reinterpret_cast<uintptr_t>(view)));
}

// The text cut to fit a width, ending in "..." if anything was cut.
std::string fitted(const std::string& text, float width) {
    if (ImGui::CalcTextSize(text.c_str()).x <= width) return text;
    std::string cut = text;
    while (!cut.empty()) {
        uc::removeLastCharacter(cut);
        while (!cut.empty() && cut.back() == ' ') cut.pop_back();
        const std::string candidate = cut + "\xE2\x80\xA6";
        if (ImGui::CalcTextSize(candidate.c_str()).x <= width) return candidate;
    }
    return {};
}

}  // namespace

Ui::~Ui() {
    if (!created_) return;
    if (window_) window_->setMessageHook(nullptr);
    thumbnails_.clear();
    strips_.clear();
    disownUnmadeTextures();
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
}

bool Ui::create(uc::Window& window, uc::Gpu& gpu, bool automated) {
    gpu_ = &gpu;
    window_ = &window;
    automated_ = automated;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;  // the panels are where the program puts them: nothing to remember
    io.LogFilename = nullptr;
    if (!ImGui_ImplWin32_Init(window.hwnd()) || !ImGui_ImplDX11_Init(gpu.device(), gpu.context())) {
        uc::log::error("interface: Dear ImGui could not start");
        ImGui::DestroyContext();
        return false;
    }
    created_ = true;
    scale_ = ImGui_ImplWin32_GetDpiScaleForHwnd(window.hwnd());
    if (!(scale_ >= 0.5f && scale_ <= 6.0f)) scale_ = 1.0f;
    loadFonts();
    applyTheme(scale_);

    window.setMessageHook([this](HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam, LRESULT& result) {
        ImGuiIO& io = ImGui::GetIO();
        switch (message) {
        case WM_MOUSELEAVE:
        case WM_NCMOUSELEAVE:
            // A script's mouse is made of messages, and the real pointer is somewhere else, so Windows
            // reports it as having left straight away. Believing that would undo every faked move.
            if (automated_) return false;
            break;
        case WM_LBUTTONDOWN:
        case WM_LBUTTONUP:
        case WM_RBUTTONDOWN:
        case WM_RBUTTONUP:
        case WM_MBUTTONDOWN:
        case WM_MBUTTONUP:
            // The click's own position, in case no move was seen first.
            io.AddMousePosEvent(static_cast<float>(GET_X_LPARAM(lParam)), static_cast<float>(GET_Y_LPARAM(lParam)));
            break;
        default:
            break;
        }
        if (ImGui_ImplWin32_WndProcHandler(hwnd, message, wParam, lParam)) {
            result = 1;
            return true;
        }
        return false;
    });
    return true;
}

void Ui::loadFonts() {
    // Segoe UI is Windows' own interface font and is on every PC this runs on. If it ever is not, Dear
    // ImGui's built-in font stands in.
    ImGuiIO& io = ImGui::GetIO();
    wchar_t windows[MAX_PATH] = {};
    GetWindowsDirectoryW(windows, MAX_PATH);
    const std::filesystem::path fonts = std::filesystem::path(windows) / L"Fonts";
    std::error_code ec;
    auto load = [&](const wchar_t* file) -> ImFont* {
        const std::filesystem::path path = fonts / file;
        if (!std::filesystem::exists(path, ec)) return nullptr;
        return io.Fonts->AddFontFromFileTTF(uc::pathUtf8(path).c_str());
    };
    body_ = load(L"segoeui.ttf");
    if (!body_) {
        uc::log::warn("interface: Segoe UI was not found; using the built-in font");
        body_ = io.Fonts->AddFontDefault();
    }
    strong_ = load(L"seguisb.ttf");  // Segoe UI Semibold
    if (!strong_) strong_ = body_;
    emphasis_ = load(L"segoeuii.ttf");  // Segoe UI Italic
    if (!emphasis_) emphasis_ = body_;
    io.FontDefault = body_;
}

void Ui::applyTheme(float scale) {
    ImGuiStyle& style = ImGui::GetStyle();
    style = ImGuiStyle();
    style.WindowPadding = ImVec2(16.0f, 14.0f);
    style.WindowRounding = 12.0f;
    style.WindowBorderSize = 0.0f;
    style.ChildRounding = 8.0f;
    style.PopupRounding = 10.0f;
    style.PopupBorderSize = 1.0f;
    style.FramePadding = ImVec2(10.0f, 5.0f);
    style.FrameRounding = 7.0f;
    style.ItemSpacing = ImVec2(10.0f, 8.0f);
    style.ItemInnerSpacing = ImVec2(8.0f, 6.0f);
    style.GrabMinSize = 9.0f;
    style.GrabRounding = 6.0f;
    style.ScrollbarSize = 10.0f;
    style.ScrollbarRounding = 6.0f;
    style.WindowMinSize = ImVec2(20.0f, 20.0f);
    style.ScaleAllSizes(scale);
    style.FontSizeBase = kBodySize;
    style.FontScaleDpi = scale;

    ImVec4* c = style.Colors;
    const ImVec4 none{0.0f, 0.0f, 0.0f, 0.0f};
    auto white = [](float alpha) { return ImVec4(1.0f, 1.0f, 1.0f, alpha); };
    c[ImGuiCol_Text] = kText;
    c[ImGuiCol_TextDisabled] = kDim;
    c[ImGuiCol_WindowBg] = none;
    c[ImGuiCol_ChildBg] = none;
    c[ImGuiCol_PopupBg] = ImVec4(0.07f, 0.08f, 0.11f, 0.97f);
    c[ImGuiCol_Border] = white(0.12f);
    c[ImGuiCol_BorderShadow] = none;
    c[ImGuiCol_FrameBg] = white(0.08f);
    c[ImGuiCol_FrameBgHovered] = white(0.13f);
    c[ImGuiCol_FrameBgActive] = white(0.17f);
    c[ImGuiCol_ScrollbarBg] = none;
    c[ImGuiCol_ScrollbarGrab] = white(0.18f);
    c[ImGuiCol_ScrollbarGrabHovered] = white(0.28f);
    c[ImGuiCol_ScrollbarGrabActive] = white(0.36f);
    c[ImGuiCol_CheckMark] = kAccent;
    c[ImGuiCol_SliderGrab] = faded(kAccent, 0.85f);
    c[ImGuiCol_SliderGrabActive] = kAccent;
    c[ImGuiCol_Button] = white(0.09f);
    c[ImGuiCol_ButtonHovered] = white(0.16f);
    c[ImGuiCol_ButtonActive] = white(0.24f);
    c[ImGuiCol_Header] = white(0.10f);
    c[ImGuiCol_HeaderHovered] = white(0.14f);
    c[ImGuiCol_HeaderActive] = white(0.20f);
    c[ImGuiCol_Separator] = white(0.10f);
    c[ImGuiCol_TextSelectedBg] = faded(kAccent, 0.35f);
    c[ImGuiCol_NavCursor] = none;
}

void Ui::beginFrame() {
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    layered_ = false;
}

void Ui::endFrame() {
    if (layered_) ImGui::GetBackgroundDrawList()->ChannelsMerge();
    layered_ = false;
    ImGui::Render();
}

void Ui::companionSize(int width, int height, int& companionWidth, int& companionHeight) const {
    // A fifth of the window's width, in the shape of a television screen, and never most of the window.
    float wide = std::min(std::max(width * kCompanionShare, kCompanionNarrowest * scale_), kCompanionWidest * scale_);
    wide = std::min(wide, height * 0.45f * 4.0f / 3.0f);
    companionWidth = std::max(16, static_cast<int>(std::lround(wide)));
    companionHeight = std::max(12, static_cast<int>(std::lround(wide * 0.75f)));
}

// The module's lines and marks. They go on the layer behind every window, under the panels' glass.
void Ui::overlay(const UiOverlay& overlay) {
    if (!layered_) return;
    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    draw->ChannelsSetCurrent(0);
    // Each stretch is drawn twice, dark and wide and then light and narrow, so it shows on any colours.
    for (const UiSegment& s : overlay.path)
        draw->AddLine(ImVec2(s.ax, s.ay), ImVec2(s.bx, s.by), ImGui::GetColorU32(ImVec4(0.0f, 0.0f, 0.0f, 0.42f - 0.25f * s.age)),
                      3.4f * scale_);
    for (const UiSegment& s : overlay.path)
        draw->AddLine(ImVec2(s.ax, s.ay), ImVec2(s.bx, s.by), ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 0.95f - 0.55f * s.age)),
                      1.4f * scale_);
    for (const UiPoint& p : overlay.dots) {
        draw->AddCircleFilled(ImVec2(p.x, p.y), 3.2f * scale_, ImGui::GetColorU32(ImVec4(0.0f, 0.0f, 0.0f, 0.4f - 0.25f * p.age)));
        draw->AddCircleFilled(ImVec2(p.x, p.y), 2.0f * scale_, ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 0.92f - 0.5f * p.age)));
    }
    for (const UiPoint& p : overlay.marks) {
        draw->AddCircle(ImVec2(p.x, p.y), 7.0f * scale_, ImGui::GetColorU32(ImVec4(0.0f, 0.0f, 0.0f, 0.55f)), 0, 4.5f * scale_);
        draw->AddCircle(ImVec2(p.x, p.y), 7.0f * scale_, ImGui::GetColorU32(kAccent), 0, 2.0f * scale_);
        if (overlay.held) draw->AddCircleFilled(ImVec2(p.x, p.y), 2.6f * scale_, ImGui::GetColorU32(kAccent));
    }
    // Things that move over the picture. Dots first, then each line: dark and wide, then in its
    // own colour and narrow, a stretch of a few dozen points at a time so that the old end can be
    // fainter than the new.
    for (const UiSpot& s : overlay.spots) {
        const ImU32 colour = ImGui::GetColorU32(ImVec4(s.red, s.green, s.blue, 1.0f));
        if (s.hollow) {
            draw->AddCircle(ImVec2(s.x, s.y), 3.4f * scale_, ImGui::GetColorU32(ImVec4(0.0f, 0.0f, 0.0f, 0.5f)), 0, 2.6f * scale_);
            draw->AddCircle(ImVec2(s.x, s.y), 3.4f * scale_, colour, 0, 1.2f * scale_);
        } else {
            draw->AddCircleFilled(ImVec2(s.x, s.y), 4.4f * scale_, ImGui::GetColorU32(ImVec4(0.0f, 0.0f, 0.0f, 0.55f)));
            draw->AddCircleFilled(ImVec2(s.x, s.y), 3.2f * scale_, colour);
        }
    }
    const size_t kStretch = 48;
    std::vector<ImVec2> stretch;
    for (int coat = 0; coat < 2; ++coat)
        for (const UiTrail& t : overlay.trails) {
            for (size_t from = 0; from + 1 < t.points.size(); from += kStretch) {
                const size_t to = std::min(from + kStretch + 1, t.points.size());
                stretch.clear();
                for (size_t i = from; i < to; ++i) stretch.push_back(ImVec2(t.points[i].x, t.points[i].y));
                const float age = t.fades ? t.points[(from + to - 1) / 2].age : 0.0f;
                const float alpha = t.strength * (1.0f - 0.72f * age);
                if (coat == 0)
                    draw->AddPolyline(stretch.data(), static_cast<int>(stretch.size()),
                                      ImGui::GetColorU32(ImVec4(0.0f, 0.0f, 0.0f, 0.4f * alpha)), ImDrawFlags_None, 3.4f * scale_);
                else
                    draw->AddPolyline(stretch.data(), static_cast<int>(stretch.size()),
                                      ImGui::GetColorU32(ImVec4(t.red, t.green, t.blue, alpha)), ImDrawFlags_None, 1.5f * scale_);
            }
            if (coat == 1 && t.head && !t.points.empty()) {
                const UiPoint& p = t.points.back();
                draw->AddCircleFilled(ImVec2(p.x, p.y), 6.0f * scale_, ImGui::GetColorU32(ImVec4(0.0f, 0.0f, 0.0f, 0.5f * t.strength)));
                draw->AddCircleFilled(ImVec2(p.x, p.y), 4.6f * scale_, ImGui::GetColorU32(ImVec4(t.red, t.green, t.blue, t.strength)));
                draw->AddCircle(ImVec2(p.x, p.y), 4.6f * scale_, ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 0.85f * t.strength)), 0,
                                1.2f * scale_);
            }
        }
    // Things to take hold of: a dark disc with a light rim, larger and in the accent colour under
    // the pointer.
    for (size_t i = 0; i < overlay.handles.size(); ++i) {
        const UiPoint& p = overlay.handles[i];
        const bool hot = static_cast<int>(i) == overlay.hotHandle;
        const bool minor = i < overlay.minorHandles.size() && overlay.minorHandles[i];
        const float size = i < overlay.handleSizes.size() ? std::min(std::max(overlay.handleSizes[i], 0.5f), 2.0f) : 1.0f;
        const float radius = (minor ? (hot ? 7.5f : 5.0f) : (hot ? 9.5f : 7.0f)) * size * scale_;
        draw->AddCircleFilled(ImVec2(p.x, p.y), radius, ImGui::GetColorU32(ImVec4(0.04f, 0.05f, 0.07f, hot ? 0.85f : 0.6f)));
        const ImU32 rim = hot ? ImGui::GetColorU32(kAccent) : ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 0.8f));
        draw->AddCircle(ImVec2(p.x, p.y), radius, rim, 0, (hot ? 2.4f : 1.6f) * scale_);
        // One of the second sort (a magnet that pushes) has a bar across it.
        if (i < overlay.otherHandles.size() && overlay.otherHandles[i])
            draw->AddLine(ImVec2(p.x - radius * 0.55f, p.y), ImVec2(p.x + radius * 0.55f, p.y), rim, 1.8f * scale_);
    }
    draw->ChannelsSetCurrent(1);
}

void Ui::draw(ID3D11RenderTargetView* target) {
    ImDrawData* built = ImGui::GetDrawData();  // null until a first frame has been built
    if (!target || !built) return;
    // A driver that has given out makes nothing it is asked for, and the library does not look.
    // (The program is about to start itself again, or to close.)
    if (unmade_ || gpu_->lost() || FAILED(gpu_->device()->GetDeviceRemovedReason())) return;
    gpu_->context()->OMSetRenderTargets(1, &target, nullptr);
    ImGui_ImplDX11_RenderDrawData(built);
    gpu_->context()->OMSetRenderTargets(0, nullptr, nullptr);
    // (It can still give out between that look and the drawing.)
    if (disownUnmadeTextures() > 0) {
        unmade_ = true;
        uc::log::warn("panels: the graphics did not make a texture the panels need; they are not drawn again");
    }
}

int Ui::disownUnmadeTextures() {
    int found = 0;
    for (ImTextureData* texture : ImGui::GetPlatformIO().Textures) {
        if (!texture->BackendUserData || texture->TexID != ImTextureID_Invalid) continue;
        texture->BackendUserData = nullptr;
        ++found;
    }
    return found;
}

void Ui::closeLists() {
    ImGui::ClosePopupToLevel(0, true);
    listOpen_ = false;
}

bool Ui::wantsMouse() const {
    return ImGui::GetIO().WantCaptureMouse;
}

bool Ui::wantsText() const {
    return ImGui::GetIO().WantTextInput;
}

// ---- Pieces every panel shares ------------------------------------------------------------------------

// The panel's own background: the blurred picture, a dark tint over it, and a hairline edge.
//
// It goes on the layer behind every window, not in the panel's own list: Dear ImGui has already drawn
// the panel's scrollbar there by now, and the glass would cover it. Only the card that sits on top of
// the other panels (the list of keys) draws its glass in its own list, to cover what is under it; it
// is never long enough to scroll.
void Ui::panelBackground(const UiModel& model, bool onTop) {
    ImDrawList* draw = onTop ? ImGui::GetWindowDrawList() : ImGui::GetBackgroundDrawList();
    const ImVec2 from = ImGui::GetWindowPos();
    const ImVec2 to(from.x + ImGui::GetWindowSize().x, from.y + ImGui::GetWindowSize().y);
    const float rounding = ImGui::GetStyle().WindowRounding;
    draw->PushClipRectFullScreen();
    if (model.backdrop && model.width > 0 && model.height > 0) {
        const ImVec2 uvFrom(from.x / model.width, from.y / model.height), uvTo(to.x / model.width, to.y / model.height);
        draw->AddImageRounded(textureRef(model.backdrop), from, to, uvFrom, uvTo, ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 1.0f)),
                              rounding);
    }
    draw->AddRectFilled(from, to, ImGui::GetColorU32(faded(kGlass, model.backdrop ? kGlassOverBlur : kGlassAlone)), rounding);
    draw->AddRect(from, to, ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 0.10f)), rounding, 0, 1.0f);
    draw->PopClipRect();
}

bool Ui::beginPanel(const char* name, const UiModel& model, int extraFlags, bool onTop) {
    const int flags = kPanelFlags | extraFlags | (model.takesMouse ? 0 : ImGuiWindowFlags_NoInputs);
    const bool open = ImGui::Begin(name, nullptr, flags);
    if (open) panelBackground(model, onTop);
    return open;
}

// A small heading in capitals over a group of controls.
void Ui::heading(const char* text) {
    ImGui::Dummy(ImVec2(0.0f, 2.0f * scale_));
    ImGui::PushFont(strong_, kHeadingSize);
    ImGui::PushStyleColor(ImGuiCol_Text, kDim);
    ImGui::TextUnformatted(text);
    ImGui::PopStyleColor();
    ImGui::PopFont();
}

// A sentence or two that appears when the pointer rests on the control just made.
void Ui::explain(const std::string& text) {
    if (text.empty() || !ImGui::BeginItemTooltip()) return;
    ImGui::PushTextWrapPos(300.0f * scale_);
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}

// ---- The left panel: the fractal, its settings, its colours -------------------------------------------

void Ui::explorePanel(const UiModel& model, UiActions& actions, float top, float bottom) {
    const float width = kPanelWidth * scale_;
    ImGui::SetNextWindowPos(ImVec2(kMargin * scale_, top));
    ImGui::SetNextWindowSize(ImVec2(width, 0.0f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(width, 0.0f), ImVec2(width, std::max(bottom - top, 60.0f * scale_)));
    if (beginPanel("##explore", model)) {
        const uc::ModuleInfo& info = model.module->info();
        ImGui::PushFont(strong_, kTitleSize);
        ImGui::TextUnformatted(info.title.c_str());
        ImGui::PopFont();
        ImGui::PushStyleColor(ImGuiCol_Text, kDim);
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(info.summary.c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();

        // The picker only earns its place once there is more than one fractal to pick.
        const auto& modules = model.registry->modules();
        if (modules.size() > 1) {
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::BeginCombo("##module", info.title.c_str())) {
                for (const auto& other : modules) {
                    const bool current = other.get() == model.module;
                    // (One this PC cannot draw stays in the list, marked, and says why.)
                    const std::string* why = nullptr;
                    if (model.unable) {
                        const auto found = model.unable->find(other->info().id);
                        if (found != model.unable->end()) why = &found->second;
                    }
                    const std::string title = other->info().title + (why ? "  (not on this PC)" : "");
                    if (ImGui::Selectable(title.c_str(), current) && !current) actions.moduleId = other->info().id;
                    explain(why ? *why : other->info().summary);
                }
                ImGui::EndCombo();
            }
        }

        settings(model, actions);
        readout(model);
        pointTools(model, actions);
        colours(model, actions);

        ImGui::Dummy(ImVec2(0.0f, 4.0f * scale_));
        const float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
        const float third = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x * 2.0f) / 3.0f;
        if (ImGui::Button("Opening view", ImVec2(half, 0.0f))) actions.openingView = true;
        explain("Back to where this picture starts, with the iterations chosen automatically. (Home)");
        ImGui::SameLine();
        if (ImGui::Button("Reset colours", ImVec2(half, 0.0f))) actions.resetColours = true;
        explain("The first palette, laid out as a new picture has it.");

        heading("SAVE THE PICTURE");
        ImGui::BeginDisabled(model.saving);
        if (ImGui::Button("Wallpaper", ImVec2(third, 0.0f))) actions.saveWallpaper = true;
        ImGui::EndDisabled();
        char tip[200];
        snprintf(tip, sizeof(tip),
                 "Save this picture at the size of the screen (%d \xC3\x97 %d), in Pictures, in the folder Unbridled Chaos. (Ctrl+S)",
                 model.screenWidth, model.screenHeight);
        explain(tip);
        ImGui::SameLine();
        if (ImGui::Button(posterOpen_ ? "Poster  \xE2\x80\xB9" : "Poster  \xE2\x80\xBA", ImVec2(third, 0.0f))) setPosterOpen(!posterOpen_);
        explain("Save it at any size, for printing. (Ctrl+Shift+S)");
        ImGui::SameLine();
        if (ImGui::Button(videoOpen_ ? "Video  \xE2\x80\xB9" : "Video  \xE2\x80\xBA", ImVec2(third, 0.0f))) setVideoOpen(!videoOpen_);
        explain("Save a video: the journey into this view, a turn round a thing in space, or the colours going round. (V)");
    }
    ImGui::End();
}

// One control for each setting the module declared.
void Ui::settings(const UiModel& model, UiActions& actions) {
    const std::vector<uc::ParamSpec>& specs = model.module->params();
    uc::Scene& scene = *model.scene;
    // Some settings have no control of their own, and some only show while another has a certain value.
    auto shown = [&scene](const uc::ParamSpec& spec) {
        return !spec.hidden && (spec.showWith.empty() || (scene.param(spec.showWith, 0.0) == spec.showWithValue) != spec.showWithout) &&
               (spec.showAlso.empty() || scene.param(spec.showAlso, 0.0) == spec.showAlsoValue);
    };
    bool any = false;
    for (const uc::ParamSpec& spec : specs) any = any || shown(spec);
    if (!any) return;
    heading("SETTINGS");
    // The controls start where the longest label shown ends, within limits. (Measured, as
    // SameLine measures, from the panel's edge.)
    float labelWidth = 92.0f * scale_;
    for (const uc::ParamSpec& spec : specs)
        if (shown(spec) && spec.kind != uc::ParamSpec::Kind::Button && spec.kind != uc::ParamSpec::Kind::Toggle)
            labelWidth =
                std::max(labelWidth, ImGui::GetStyle().WindowPadding.x + ImGui::CalcTextSize(spec.label.c_str()).x + 10.0f * scale_);
    labelWidth = std::min(labelWidth, 132.0f * scale_);
    for (const uc::ParamSpec& spec : specs) {
        if (!shown(spec)) continue;
        ImGui::PushID(spec.id.c_str());
        const double value = scene.param(spec.id, spec.start);
        if (spec.kind == uc::ParamSpec::Kind::Choice && !spec.choices.empty()) {
            const int index = static_cast<int>(uc::clamped(spec, value));
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(spec.label.c_str());
            ImGui::SameLine(labelWidth);
            ImGui::SetNextItemWidth(-FLT_MIN);
            const bool open = ImGui::BeginCombo("##choice", spec.choices[static_cast<size_t>(index)].c_str());
            if (!open) explain(spec.help);
            if (open) {
                for (int i = 0; i < static_cast<int>(spec.choices.size()); ++i) {
                    if (ImGui::Selectable(spec.choices[static_cast<size_t>(i)].c_str(), i == index) && i != index) {
                        scene.params[spec.id] = i;
                        actions.sceneChanged = true;
                    }
                }
                ImGui::EndCombo();
            }
            ImGui::PopID();
            continue;
        }
        if (spec.kind == uc::ParamSpec::Kind::Button) {
            if (ImGui::Button(spec.label.c_str(), ImVec2(-FLT_MIN, 0.0f))) actions.pressed = spec.id;
            explain(spec.help);
            ImGui::PopID();
            continue;
        }
        if (spec.kind == uc::ParamSpec::Kind::Toggle) {
            bool on = value >= 0.5;
            if (ImGui::Checkbox(spec.label.c_str(), &on)) {
                scene.params[spec.id] = on ? 1.0 : 0.0;
                actions.sceneChanged = true;
            }
            explain(spec.help);
            ImGui::PopID();
            continue;
        }

        bool automatic = spec.automatic && value <= 0.0;
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(spec.label.c_str());
        if (spec.automatic) {
            const float boxWidth = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x + ImGui::CalcTextSize("Automatic").x;
            ImGui::SameLine();
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, ImGui::GetContentRegionAvail().x - boxWidth));
            if (ImGui::Checkbox("Automatic", &automatic)) {
                // Turning it off starts from whatever "automatic" had chosen, so nothing jumps.
                scene.params[spec.id] = automatic ? 0.0 : uc::clamped(spec, model.module->effective(scene, spec.id));
                actions.sceneChanged = true;
            }
            explain("Let the program choose. Moving the slider takes over.");
        }

        // A setting with no "automatic" box has room for its slider beside its name.
        if (!spec.automatic) ImGui::SameLine(labelWidth);

        // The slider shows the value in use, which under "automatic" is the one chosen for this view.
        double inUse = automatic ? model.module->effective(scene, spec.id) : value;
        inUse = std::min(std::max(inUse, spec.lowest), spec.highest);
        const bool whole = spec.kind == uc::ParamSpec::Kind::Whole;
        int flags = ImGuiSliderFlags_AlwaysClamp;
        if (spec.logarithmic) flags |= ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_NoRoundToFormat;
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (automatic) ImGui::PushStyleColor(ImGuiCol_Text, kDim);
        const bool moved =
            ImGui::SliderScalar("##value", ImGuiDataType_Double, &inUse, &spec.lowest, &spec.highest, whole ? "%.0f" : "%.4g", flags);
        if (automatic) ImGui::PopStyleColor();
        if (moved) {
            scene.params[spec.id] = uc::clamped(spec, inUse);
            actions.sceneChanged = true;
        }
        explain(spec.help);
        ImGui::PopID();
    }
}

// What the module has to say about the picture as it stands: a few lines, and perhaps a small graph.
void Ui::readout(const UiModel& model) {
    const uc::Readout& readout = model.readout;
    if (readout.lines.empty() && readout.graph.empty()) return;
    ImGui::Dummy(ImVec2(0.0f, 4.0f * scale_));
    ImGui::PushTextWrapPos(0.0f);
    for (const std::string& line : readout.lines) ImGui::TextUnformatted(line.c_str());
    ImGui::PopTextWrapPos();
    if (readout.graph.size() >= 2) {
        float lowest = readout.graph[0], highest = readout.graph[0];
        for (float value : readout.graph) {
            lowest = std::min(lowest, value);
            highest = std::max(highest, value);
        }
        if (highest - lowest < 1.0f) highest = lowest + 1.0f;  // a flat line is drawn flat, not as noise blown up
        ImGui::PushStyleColor(ImGuiCol_PlotLines, kAccent);
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.0f, 0.0f, 0.0f, 0.25f));
        ImGui::PlotLines("##graph", readout.graph.data(), static_cast<int>(readout.graph.size()), 0, nullptr, lowest,
                         highest + (highest - lowest) * 0.05f, ImVec2(-FLT_MIN, 70.0f * scale_));
        ImGui::PopStyleColor(2);
    }
    if (!readout.graphCaption.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, kDim);
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(readout.graphCaption.c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
    }
}

// The tools that work on one point of the picture: the one under the pointer, or one held by a click.
void Ui::pointTools(const UiModel& model, UiActions& actions) {
    if (model.companionLabel.empty() && model.pathLabel.empty()) return;
    heading("THE POINT UNDER THE POINTER");
    if (!model.companionLabel.empty()) {
        bool on = model.showCompanion;
        if (ImGui::Checkbox(model.companionLabel.c_str(), &on)) actions.toggleCompanion = true;
        explain("Shown small in the corner. Click it there, or press Space, and the two pictures change places. (J)");
    }
    if (!model.pathLabel.empty()) {
        bool on = model.showPath;
        ImGui::BeginDisabled(model.pathLocked);
        if (ImGui::Checkbox(model.pathLabel.c_str(), &on)) actions.togglePath = true;
        ImGui::EndDisabled();
        explain("Draws where the point goes, step by step. (O)");
    }
    if (!model.probeText.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, kDim);
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(model.probeText.c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
    }
}

// The small picture in the bottom right corner. It does not fade with the panels: it is part of what
// is being looked at.
void Ui::companionPanel(const UiModel& model, UiActions& actions) {
    const ImVec2 size(static_cast<float>(model.companionWidth), static_cast<float>(model.companionHeight));
    ImGui::SetNextWindowPos(ImVec2(model.width - kMargin * scale_, model.height - kMargin * scale_), ImGuiCond_Always, ImVec2(1.0f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f * scale_, 8.0f * scale_));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f * scale_, 5.0f * scale_));
    UiModel own = model;
    own.takesMouse = true;
    if (beginPanel("##companion", own, ImGuiWindowFlags_AlwaysAutoResize)) {
        const float rounding = 7.0f * scale_;
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const ImVec2 corner(at.x + size.x, at.y + size.y);
        if (ImGui::InvisibleButton("##swap", size)) actions.swap = true;
        const bool hovered = ImGui::IsItemHovered();
        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->AddImageRounded(textureRef(model.companion), at, corner, ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f),
                              ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 1.0f)), rounding);
        if (model.companionMarked && model.companionMarkX >= 0.0f && model.companionMarkY >= 0.0f && model.companionMarkX <= size.x &&
            model.companionMarkY <= size.y) {
            const ImVec2 mark(at.x + model.companionMarkX, at.y + model.companionMarkY);
            draw->PushClipRect(at, corner, true);
            draw->AddCircle(mark, 6.0f * scale_, ImGui::GetColorU32(ImVec4(0.0f, 0.0f, 0.0f, 0.55f)), 0, 4.0f * scale_);
            draw->AddCircle(mark, 6.0f * scale_, ImGui::GetColorU32(kAccent), 0, 2.0f * scale_);
            draw->AddCircleFilled(mark, 2.2f * scale_, ImGui::GetColorU32(kAccent));
            draw->PopClipRect();
        }
        draw->AddRect(at, corner, ImGui::GetColorU32(hovered ? kAccent : ImVec4(1.0f, 1.0f, 1.0f, 0.12f)), rounding, 0,
                      (hovered ? 2.0f : 1.0f) * scale_);
        explain("Click to make this the main picture. (Space)");
        ImGui::PushStyleColor(ImGuiCol_Text, kDim);
        ImGui::TextUnformatted(fitted(model.companionTitle, size.x).c_str());
        ImGui::PopStyleColor();
        companionTop_ = ImGui::GetWindowPos().y;
        overCompanion_ = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
}

// The palettes to choose from when the app has given none: the built-in ones.
static const PaletteShelf& builtInShelf() {
    static const PaletteShelf shelf{std::filesystem::path()};
    return shelf;
}

// A palette drawn as a strip of its colours.
void Ui::paletteStrip(const uc::Palette& palette, float x, float y, float width, float height) {
    // Kept by its colours, not its name: a palette of the user's changes while its name stays.
    uc::ColourSettings asSettings;
    asSettings.stops = palette.stops;
    uc::Texture& strip = strips_[uc::paletteKey(asSettings)];
    if (!strip) strip = gpu_->createTexture(kStripColumns, 1, palette.row(kStripColumns));
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 from(x, y), to(x + width, y + height);
    const float rounding = std::min(height * 0.5f, 6.0f * scale_);
    // Half a column is left off each end, so the strip's ends are the palette's ends and not a blend of the two.
    const float inset = 0.5f / kStripColumns;
    if (strip)
        draw->AddImageRounded(textureRef(strip.resource.Get()), from, to, ImVec2(inset, 0.0f), ImVec2(1.0f - inset, 1.0f),
                              ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 1.0f)), rounding);
    else
        draw->AddRectFilled(from, to, ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 0.07f)), rounding);
}

void Ui::colours(const UiModel& model, UiActions& actions) {
    heading("COLOUR");
    uc::ColourSettings& colour = model.scene->colour;
    const PaletteShelf& shelf = model.shelf ? *model.shelf : builtInShelf();
    const std::vector<uc::Palette>& all = shelf.all();
    const uc::Palette current = uc::paletteFor(colour);
    const int index = std::max(shelf.indexOf(colour), 0);
    const auto label = [&](size_t i) {
        return shelf.kindOf(i) == PaletteShelf::Kind::Unsaved ? all[i].name + " (not saved)" : all[i].name;
    };
    auto choose = [&](int which) {
        shelf.choose(which, colour);
        actions.sceneChanged = true;
    };

    // The palette: its strip, with an arrow either side to step through them. Clicking the strip lists them all.
    const float arrow = ImGui::GetFrameHeight();
    const float gap = ImGui::GetStyle().ItemInnerSpacing.x;
    if (ImGui::ArrowButton("##previous", ImGuiDir_Left)) choose(index - 1);
    explain("The palette before this one. (Shift+P)");
    ImGui::SameLine(0.0f, gap);
    const float edit = ImGui::CalcTextSize("Edit").x + ImGui::GetStyle().FramePadding.x * 2.0f;
    const float stripWidth = ImGui::GetContentRegionAvail().x - arrow - gap - edit - gap;
    const ImVec2 at = ImGui::GetCursorScreenPos();
    if (ImGui::InvisibleButton("##palette", ImVec2(stripWidth, arrow))) ImGui::OpenPopup("##palettes");
    const bool overStrip = ImGui::IsItemHovered();
    paletteStrip(current, at.x, at.y, stripWidth, arrow);
    if (overStrip)
        ImGui::GetWindowDrawList()->AddRect(at, ImVec2(at.x + stripWidth, at.y + arrow), ImGui::GetColorU32(kText), 6.0f * scale_, 0,
                                            1.5f * scale_);
    explain(label(static_cast<size_t>(index)) + ". Click to choose from all of them.");
    ImGui::SameLine(0.0f, gap);
    if (ImGui::ArrowButton("##next", ImGuiDir_Right)) choose(index + 1);
    explain("The next palette. (P)");
    ImGui::SameLine(0.0f, gap);
    if (ImGui::Button("Edit")) setEditorOpen(!editorOpen_);
    explain("Change these colours, or make a palette of your own. (E)");

    // The list opens under the strip, and scrolls rather than run off the bottom of the window.
    const float listTop = at.y + arrow + 4.0f * scale_;
    ImGui::SetNextWindowPos(ImVec2(at.x, listTop));
    ImGui::SetNextWindowSizeConstraints(ImVec2(0.0f, 0.0f),
                                        ImVec2(FLT_MAX, std::max(model.height - listTop - kMargin * scale_, 120.0f * scale_)));
    if (ImGui::BeginPopup("##palettes")) {
        const float rowWidth = stripWidth + gap + arrow + gap + edit;  // out to the panel's edge: names of the user's can be long
        for (size_t i = 0; i < all.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            const ImVec2 rowAt = ImGui::GetCursorScreenPos();
            const float rowHeight = ImGui::GetTextLineHeight() + 8.0f * scale_;
            if (ImGui::Selectable("##choice", static_cast<int>(i) == index, 0, ImVec2(rowWidth, rowHeight))) choose(static_cast<int>(i));
            const float strip = rowWidth * 0.42f;
            paletteStrip(all[i], rowAt.x + 4.0f * scale_, rowAt.y + 4.0f * scale_, strip, rowHeight - 8.0f * scale_);
            ImGui::GetWindowDrawList()->AddText(ImVec2(rowAt.x + strip + 14.0f * scale_, rowAt.y + 4.0f * scale_),
                                                ImGui::GetColorU32(kText), label(i).c_str());
            ImGui::PopID();
        }
        ImGui::EndPopup();
    }

    auto slider = [&](const char* id, const char* label, double* value, double lowest, double highest, const char* format, bool logarithmic,
                      const char* help) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        ImGui::SameLine(92.0f * scale_);
        ImGui::SetNextItemWidth(-FLT_MIN);
        const int flags =
            ImGuiSliderFlags_AlwaysClamp | (logarithmic ? ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_NoRoundToFormat : 0);
        const bool moved = ImGui::SliderScalar(id, ImGuiDataType_Double, value, &lowest, &highest, format, flags);
        explain(help);
        if (moved) actions.sceneChanged = true;
        return moved;
    };
    slider("##offset", "Offset", &colour.offset, 0.0, 1.0, "%.2f", false,
           "Slides the colours along the palette without changing the picture's shapes.");
    slider("##stretch", "Stretch", &colour.stretch, uc::ColourSettings::kNarrowest, uc::ColourSettings::kWidest, "%.2f\xC3\x97", true,
           "Above 1 spreads the colours wider apart; below 1 packs more bands into the same space.");
    if (model.smoothnessOffered) {
        double percent = colour.smoothness * 100.0;
        if (slider("##smoothness", "Smoothness", &percent, 0.0, 100.0, "%.0f%%", false,
                   "At 100% the colours blend into each other. Lower it and they separate into bands, one for each step a point "
                   "took to escape."))
            colour.smoothness = percent / 100.0;
    }
    if (model.reliefOffered) {
        bool lit = colour.relief > 0.0;
        if (ImGui::Checkbox("Light it from one side", &lit)) {
            colour.relief = lit ? uc::ColourSettings::kOrdinaryRelief : 0.0;
            actions.sceneChanged = true;
        }
        explain(
            "Lights the picture as if its numbers were heights, like hills seen from above. Hold L and move the mouse to carry "
            "the light about: it comes from where the pointer is, and stands lower the further the pointer is from the middle. "
            "(L)");
        if (colour.relief > 0.0) {
            double percent = colour.relief * 100.0;
            if (slider("##relief", "Depth", &percent, 5.0, 100.0, "%.0f%%", false, "How strongly the slopes are lit and shaded."))
                colour.relief = percent / 100.0;
            slider("##light", "Light from", &colour.light, 0.0, 359.0, "%.0f\xC2\xB0", false,
                   "Which side the light comes from, in degrees round the picture: 0 is the right, 90 the top, 180 the left.");
            slider("##lightheight", "Its height", &colour.lightHeight, uc::ColourSettings::kLowestLight, uc::ColourSettings::kHighestLight,
                   "%.0f\xC2\xB0", false,
                   "How high the light stands over the picture. A low light rakes across and shows every ripple; a high one is "
                   "gentler.");
        }
    }

    bool cycling = colour.cycle != 0.0;
    if (ImGui::Checkbox("Cycle the colours", &cycling)) actions.toggleCycle = true;
    explain("Sets the colours travelling round the palette, as the original CHAOS program could. (C)");
    if (colour.cycle != 0.0) {
        const double before = colour.cycle;
        slider("##cycle", "Speed", &colour.cycle, -uc::ColourSettings::kFastest, uc::ColourSettings::kFastest, "%.2f", false,
               "How many times a second the colours go right round the palette. Below 0 they travel the other way.");
        // A speed of exactly 0 would mean "not cycling" and take this slider away in the middle of a drag
        // from one direction to the other; the tick box is what stops the colours.
        if (colour.cycle == 0.0) colour.cycle = before < 0.0 ? -0.01 : 0.01;
    }
}

// ---- The right panel: bookmarks ---------------------------------------------------------------------

ID3D11ShaderResourceView* Ui::thumbnailOf(const BookmarkStore& store, const Bookmark& bookmark) {
    (void)store;
    const std::wstring key = bookmark.thumbnail.wstring();
    auto found = thumbnails_.find(key);
    if (found == thumbnails_.end()) {
        uc::Texture texture;
        uc::Image image;
        std::error_code ec;
        // A thumbnail is a few tens of kilobytes. Anything huge under that name is not one, and is not read.
        const auto bytes = std::filesystem::file_size(bookmark.thumbnail, ec);
        if (!ec && bytes <= kLargestThumbnailFile && uc::loadPng(bookmark.thumbnail, image))
            texture = gpu_->createTexture(image.width, image.height, image.rgba);
        found = thumbnails_.emplace(key, std::move(texture)).first;  // an empty one is remembered too: no retrying every frame
    }
    return found->second.resource.Get();
}

void Ui::bookmarkGrid(const UiModel& model, BookmarkStore& store, UiActions& actions) {
    (void)model;
    // Two columns that share the panel's width, which is a little less when the panel has a scrollbar.
    const float wide = std::floor((ImGui::GetContentRegionAvail().x - kThumbGap * scale_) * 0.5f);
    const ImVec2 size(wide, std::floor(wide * 9.0f / 16.0f));
    const float rounding = 7.0f * scale_;
    int column = 0;
    ImGui::PushID(&store);
    for (const Bookmark& bookmark : store.all()) {
        ImGui::PushID(bookmark.id.c_str());
        if (column == 1) ImGui::SameLine(0.0f, kThumbGap * scale_);
        ImGui::BeginGroup();

        const ImVec2 at = ImGui::GetCursorScreenPos();
        const ImVec2 corner(at.x + size.x, at.y + size.y);
        if (ImGui::InvisibleButton("##go", size)) actions.open = &bookmark;
        const bool hovered = ImGui::IsItemHovered();
        ImDrawList* draw = ImGui::GetWindowDrawList();
        // A picture is only loaded once its bookmark is scrolled into view.
        if (ID3D11ShaderResourceView* picture = ImGui::IsItemVisible() ? thumbnailOf(store, bookmark) : nullptr)
            draw->AddImageRounded(textureRef(picture), at, corner, ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f),
                                  ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 1.0f)), rounding);
        else
            draw->AddRectFilled(at, corner, ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 0.07f)), rounding);
        draw->AddRect(at, corner, ImGui::GetColorU32(hovered ? kAccent : ImVec4(1.0f, 1.0f, 1.0f, 0.12f)), rounding, 0,
                      (hovered ? 2.0f : 1.0f) * scale_);
        if (hovered && !ImGui::IsPopupOpen("##menu")) {
            if (ImGui::BeginItemTooltip()) {
                ImGui::TextUnformatted(bookmark.name.c_str());
                ImGui::PushStyleColor(ImGuiCol_Text, kDim);
                ImGui::TextUnformatted(store.readOnly() ? "Click to go there." : "Click to go there. Right-click to rename or delete.");
                ImGui::PopStyleColor();
                ImGui::EndTooltip();
            }
        }

        // The user's own bookmarks have a right-click menu: rename, delete.
        if (!store.readOnly() && ImGui::BeginPopupContextItem("##menu")) {
            if (ImGui::IsWindowAppearing() || menuId_ != bookmark.id) {
                menuId_ = bookmark.id;
                confirmingDelete_ = false;
                snprintf(renameText_, sizeof(renameText_), "%s", bookmark.name.c_str());
                ImGui::SetKeyboardFocusHere();
            }
            ImGui::SetNextItemWidth(200.0f * scale_);
            const bool entered = ImGui::InputText("##name", renameText_, sizeof(renameText_), ImGuiInputTextFlags_EnterReturnsTrue);
            ImGui::SameLine();
            if (ImGui::Button("Rename") || entered) {
                if (BookmarkStore::tidyName(renameText_) != bookmark.name && !BookmarkStore::tidyName(renameText_).empty()) {
                    actions.renameId = bookmark.id;
                    actions.renameTo = renameText_;
                }
                ImGui::CloseCurrentPopup();
            }
            ImGui::Separator();
            if (!confirmingDelete_) {
                if (ImGui::Button("Delete\xE2\x80\xA6")) confirmingDelete_ = true;
            } else {
                ImGui::TextUnformatted("Delete this bookmark?");
                if (ImGui::Button("Delete")) {
                    actions.removeId = bookmark.id;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (ImGui::Button("Keep")) confirmingDelete_ = false;
                ImGui::PushStyleColor(ImGuiCol_Text, kDim);
                ImGui::TextUnformatted("It goes to the Recycle Bin.");
                ImGui::PopStyleColor();
            }
            ImGui::EndPopup();
        }

        ImGui::TextUnformatted(fitted(bookmark.name, size.x).c_str());
        ImGui::EndGroup();
        ImGui::PopID();
        column = 1 - column;
    }
    ImGui::PopID();
}

void Ui::bookmarksPanel(const UiModel& model, UiActions& actions, float top, float bottom) {
    // Forget thumbnails when a store changes; they are loaded again as they are drawn.
    const int mineVersion = model.mine ? model.mine->version() : -1, placesVersion = model.places ? model.places->version() : -1;
    if (mineVersion != mineVersion_ || placesVersion != placesVersion_ || model.places != placesShown_) {
        thumbnails_.clear();
        mineVersion_ = mineVersion;
        placesVersion_ = placesVersion;
        placesShown_ = model.places;
    }

    const float width = kPanelWidth * scale_;
    ImGui::SetNextWindowPos(ImVec2(model.width - kMargin * scale_, top), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(width, 0.0f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(width, 0.0f), ImVec2(width, std::max(bottom - top, 60.0f * scale_)));
    if (beginPanel("##bookmarks", model)) {
        ImGui::PushFont(strong_, kHeadingSize);
        ImGui::PushStyleColor(ImGuiCol_Text, kDim);
        ImGui::TextUnformatted("BOOKMARKS");
        ImGui::PopStyleColor();
        ImGui::PopFont();
        if (ImGui::Button("+  Bookmark this view", ImVec2(-FLT_MIN, 0.0f))) actions.addBookmark = true;
        explain("Saves where you are, with its settings and colours, so you can come back. (B)");

        if (model.mine && !model.mine->all().empty()) {
            bookmarkGrid(model, *model.mine, actions);
        } else {
            ImGui::PushStyleColor(ImGuiCol_Text, kDim);
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextUnformatted("Your bookmarks will appear here.");
            ImGui::PopTextWrapPos();
            ImGui::PopStyleColor();
        }
        if (model.places && !model.places->all().empty()) {
            heading("PLACES TO VISIT");
            bookmarkGrid(model, *model.places, actions);
        }
    }
    ImGui::End();
}

// ---- Saving a picture -----------------------------------------------------------------------------------

// The card for a poster: its size, how smooth, and the button that starts it.
void Ui::posterPanel(const UiModel& model, UiActions& actions) {
    const std::vector<PosterSize>& sizes = posterSizes();
    const int custom = static_cast<int>(sizes.size());
    posterSize_ = std::min(std::max(posterSize_, 0), custom);

    ImGui::SetNextWindowPos(ImVec2((kMargin * 2.0f + kPanelWidth) * scale_, kMargin * scale_));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20.0f * scale_, 16.0f * scale_));
    if (beginPanel("##poster", model, ImGuiWindowFlags_AlwaysAutoResize, true)) {
        const float labelWidth = 96.0f * scale_, fieldWidth = 250.0f * scale_;
        const auto row = [&](const char* label) {
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(label);
            ImGui::SameLine(labelWidth);
            ImGui::SetNextItemWidth(fieldWidth);
        };
        ImGui::PushFont(strong_, kTitleSize);
        ImGui::TextUnformatted("Save a poster");
        ImGui::PopFont();
        ImGui::PushStyleColor(ImGuiCol_Text, kDim);
        ImGui::PushTextWrapPos(labelWidth + fieldWidth);
        ImGui::TextUnformatted(
            "This picture at any size, drawn afresh at full sharpness. It shows everything in the window, and more "
            "where the poster's shape leaves room.");
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
        ImGui::Dummy(ImVec2(0.0f, 4.0f * scale_));

        row("Size");
        const char* chosen = posterSize_ < custom ? sizes[static_cast<size_t>(posterSize_)].name.c_str() : "Another size";
        if (ImGui::BeginCombo("##postersize", chosen, ImGuiComboFlags_HeightLargest)) {
            for (int i = 0; i <= custom; ++i) {
                const char* name = i < custom ? sizes[static_cast<size_t>(i)].name.c_str() : "Another size";
                if (ImGui::Selectable(name, i == posterSize_)) posterSize_ = i;
            }
            ImGui::EndCombo();
        }
        int width = 0, height = 0;
        std::string note;
        if (posterSize_ < custom) {
            const PosterSize& size = sizes[static_cast<size_t>(posterSize_)];
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + labelWidth - ImGui::GetStyle().WindowPadding.x + 12.0f * scale_);
            ImGui::Checkbox("Standing up", &posterUpright_);
            explain("Taller than it is wide.");
            width = posterUpright_ ? size.height : size.width;
            height = posterUpright_ ? size.width : size.height;
            note = size.note;
        } else {
            row("Width");
            ImGui::InputInt("##posterwidth", &posterCustom_[0], 0, 0);
            row("Height");
            ImGui::InputInt("##posterheight", &posterCustom_[1], 0, 0);
            for (int& side : posterCustom_) side = std::min(std::max(side, 16), kLongestPosterSide);
            width = posterCustom_[0];
            height = posterCustom_[1];
            char print[96];
            snprintf(print, sizeof(print), "%.0f x %.0f mm at 300 dots an inch", width * 25.4 / 300.0, height * 25.4 / 300.0);
            note = print;
        }

        if (model.smoothingOffered) {
            row("Smoothing");
            static const char* const kSmoothing[] = {"None", "2 \xC3\x97 2", "3 \xC3\x97 3", "4 \xC3\x97 4"};
            smoothing_ = std::min(std::max(smoothing_, 1), 4);
            if (ImGui::BeginCombo("##smoothing", kSmoothing[smoothing_ - 1])) {
                for (int i = 1; i <= 4; ++i)
                    if (ImGui::Selectable(kSmoothing[i - 1], i == smoothing_)) smoothing_ = i;
                ImGui::EndCombo();
            }
            explain(
                "Each pixel is the average of this many points. More makes edges and fine detail smooth where they would be "
                "gritty, and takes that many times as long. Wallpapers use it too.");
        }

        ImGui::Dummy(ImVec2(0.0f, 2.0f * scale_));
        char text[160];
        snprintf(text, sizeof(text), "%d \xC3\x97 %d pixels  \xC2\xB7  %s", width, height, megapixels(width, height).c_str());
        ImGui::TextUnformatted(text);
        ImGui::PushStyleColor(ImGuiCol_Text, kDim);
        if (!note.empty()) ImGui::TextUnformatted(note.c_str());
        const double gigabytes = static_cast<double>(width) * height * 3.0 / 1e9;
        if (gigabytes >= 0.5) {
            snprintf(text, sizeof(text), "The file may be as large as %.1f GB.", gigabytes);
            ImGui::TextUnformatted(text);
        }
        ImGui::PopStyleColor();

        ImGui::Dummy(ImVec2(0.0f, 4.0f * scale_));
        ImGui::BeginDisabled(model.saving);
        if (ImGui::Button("Save poster", ImVec2(130.0f * scale_, 0.0f))) {
            actions.savePoster = true;
            actions.posterWidth = width;
            actions.posterHeight = height;
        }
        ImGui::EndDisabled();
        if (model.saving) explain("One picture at a time: this one can start when the other is done.");
        ImGui::SameLine();
        if (ImGui::Button("Close", ImVec2(96.0f * scale_, 0.0f))) posterOpen_ = false;
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

// The card for saving a video: what it will show, and its size, speed, length and smoothing.
void Ui::videoPanel(const UiModel& model, UiActions& actions) {
    const std::vector<VideoSize>& sizes = videoSizes();
    videoSize_ = std::min(std::max(videoSize_, 0), static_cast<int>(sizes.size()) - 1);
    const Film& film = model.film;
    // The length follows what suits the picture until it is changed by hand, and again when what
    // suits the picture changes (a deeper view is a longer journey).
    const int suggested = static_cast<int>(std::lround(film.seconds));
    if (suggested != videoSuggested_) {
        videoSuggested_ = suggested;
        if (suggested > 0) videoSeconds_ = suggested;
    }
    videoSeconds_ = std::min(std::max(videoSeconds_, static_cast<int>(kShortestVideo)), static_cast<int>(kLongestVideo));

    ImGui::SetNextWindowPos(ImVec2((kMargin * 2.0f + kPanelWidth) * scale_, kMargin * scale_));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20.0f * scale_, 16.0f * scale_));
    if (beginPanel("##video", model, ImGuiWindowFlags_AlwaysAutoResize, true)) {
        const float labelWidth = 96.0f * scale_, fieldWidth = 250.0f * scale_;
        const auto row = [&](const char* label) {
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(label);
            ImGui::SameLine(labelWidth);
            ImGui::SetNextItemWidth(fieldWidth);
        };
        ImGui::PushFont(strong_, kTitleSize);
        ImGui::TextUnformatted("Save a video");
        ImGui::PopFont();
        ImGui::PushStyleColor(ImGuiCol_Text, kDim);
        ImGui::PushTextWrapPos(labelWidth + fieldWidth);
        ImGui::TextUnformatted(film.what.c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
        ImGui::Dummy(ImVec2(0.0f, 4.0f * scale_));

        const VideoSize& size = sizes[static_cast<size_t>(videoSize_)];
        row("Size");
        if (ImGui::BeginCombo("##videosize", size.name.c_str())) {
            for (int i = 0; i < static_cast<int>(sizes.size()); ++i)
                if (ImGui::Selectable(sizes[static_cast<size_t>(i)].name.c_str(), i == videoSize_)) videoSize_ = i;
            ImGui::EndCombo();
        }
        row("Speed");
        char rate[48];
        snprintf(rate, sizeof(rate), "%d frames a second", videoRate_);
        if (ImGui::BeginCombo("##videorate", rate)) {
            for (int choice : {24, 30, 60}) {
                snprintf(rate, sizeof(rate), "%d frames a second", choice);
                if (ImGui::Selectable(rate, choice == videoRate_)) videoRate_ = choice;
            }
            ImGui::EndCombo();
        }
        explain("60 is smoothest. 30 takes half as long to make.");
        row("Length");
        ImGui::BeginDisabled(film.kind == FilmKind::None);
        ImGui::SliderInt("##videolength", &videoSeconds_, static_cast<int>(kShortestVideo), static_cast<int>(kLongestVideo), "%d seconds",
                         ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);
        ImGui::EndDisabled();
        explain("How long the video lasts. It starts at the length that suits what it shows. (Ctrl+click to type a number)");
        if (model.smoothingOffered) {
            row("Smoothing");
            static const char* const kSmoothing[] = {"None", "2 \xC3\x97 2", "3 \xC3\x97 3", "4 \xC3\x97 4"};
            videoSmoothing_ = std::min(std::max(videoSmoothing_, 1), 4);
            if (ImGui::BeginCombo("##videosmoothing", kSmoothing[videoSmoothing_ - 1])) {
                for (int i = 1; i <= 4; ++i)
                    if (ImGui::Selectable(kSmoothing[i - 1], i == videoSmoothing_)) videoSmoothing_ = i;
                ImGui::EndCombo();
            }
            explain(
                "Each pixel is the average of this many points, which stops fine detail from shimmering as it moves. "
                "More takes that many times as long.");
        }

        ImGui::Dummy(ImVec2(0.0f, 2.0f * scale_));
        const int frames = videoSeconds_ * videoRate_;
        const double megabytes = uc::VideoWriter::usualMegabits(size.width, size.height, videoRate_) * videoSeconds_ / 8.0;
        char text[200];
        snprintf(text, sizeof(text),
                 megabytes < 1000.0 ? "%d frames  \xC2\xB7  up to about %.0f MB" : "%d frames  \xC2\xB7  up to about %.1f GB", frames,
                 megabytes < 1000.0 ? megabytes : megabytes / 1000.0);
        if (film.kind != FilmKind::None) ImGui::TextUnformatted(text);
        ImGui::PushStyleColor(ImGuiCol_Text, kDim);
        ImGui::PushTextWrapPos(labelWidth + fieldWidth);
        ImGui::TextUnformatted(
            "Every frame is drawn as carefully as a saved picture, so a video takes far longer to make than to "
            "watch. It goes in Videos, in the folder Unbridled Chaos.");
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();

        ImGui::Dummy(ImVec2(0.0f, 4.0f * scale_));
        ImGui::BeginDisabled(model.saving || film.kind == FilmKind::None);
        if (ImGui::Button("Save video", ImVec2(130.0f * scale_, 0.0f))) {
            actions.saveVideo = true;
            actions.videoWidth = size.width;
            actions.videoHeight = size.height;
            actions.videoRate = videoRate_;
            actions.videoSeconds = videoSeconds_;
            actions.videoSamples = model.smoothingOffered ? videoSmoothing_ : 1;
        }
        ImGui::EndDisabled();
        if (model.saving) explain("One at a time: this can start when the other is done.");
        ImGui::SameLine();
        if (ImGui::Button("Close", ImVec2(96.0f * scale_, 0.0f))) videoOpen_ = false;
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

// The line about a picture being saved, or just saved: at the bottom, in the middle.
void Ui::savingPanel(const UiModel& model, UiActions& actions) {
    ImGui::SetNextWindowPos(ImVec2(model.width * 0.5f, model.height - kMargin * scale_), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f * scale_, 8.0f * scale_));
    if (beginPanel("##saving", model, ImGuiWindowFlags_AlwaysAutoResize, true)) {
        ImGui::AlignTextToFramePadding();
        // A long line (a failure that names a folder) is folded, not run across the window.
        ImGui::BeginGroup();
        ImGui::PushStyleColor(ImGuiCol_Text, model.saveFailed ? kProblem : kText);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + kSaveLineWidest * scale_);
        ImGui::TextUnformatted(model.saveLine.c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
        ImGui::EndGroup();
        if (model.saving) {
            ImGui::SameLine(0.0f, 14.0f * scale_);
            char percent[16];
            snprintf(percent, sizeof(percent), "%.0f%%", static_cast<double>(model.saveProgress) * 100.0);
            ImGui::PushStyleColor(ImGuiCol_PlotHistogram, faded(kAccent, 0.85f));
            ImGui::ProgressBar(model.saveProgress, ImVec2(220.0f * scale_, 0.0f), percent);
            ImGui::PopStyleColor();
        }
        if (!model.saveDetail.empty()) {
            ImGui::SameLine(0.0f, 14.0f * scale_);
            ImGui::PushStyleColor(ImGuiCol_Text, kDim);
            ImGui::TextUnformatted(model.saveDetail.c_str());
            ImGui::PopStyleColor();
        }
        ImGui::SameLine(0.0f, 18.0f * scale_);
        if (model.saving) {
            if (ImGui::Button("Cancel")) actions.cancelSave = true;
            explain("Stop, and remove the part-made file.");
        } else {
            if (model.saved) {
                if (ImGui::Button("Show in folder")) actions.showSaved = true;
                ImGui::SameLine();
            }
            if (ImGui::Button("OK")) actions.dismissSave = true;
        }
        overSaving_ = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

// ---- The status line and the help card --------------------------------------------------------------

void Ui::statusPanel(const UiModel& model, UiActions& actions) {
    ImGui::SetNextWindowPos(ImVec2(kMargin * scale_, model.height - kMargin * scale_), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f * scale_, 8.0f * scale_));
    if (beginPanel("##status", model, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(model.status.c_str());
        if (!model.activity.empty()) {
            ImGui::SameLine();
            ImGui::TextDisabled("\xC2\xB7  %s", model.activity.c_str());
        }
        ImGui::SameLine(0.0f, 16.0f * scale_);
        if (ImGui::Button("Wander")) actions.wander = true;
        explain("Sit back: the program travels by itself, from one place to the next. Any key or click stops it. (W)");
        ImGui::SameLine();
        if (model.notes && model.notes->find(kContentsPage)) {
            if (ImGui::Button("Notes")) {
                if (readerOpen_)
                    readerOpen_ = false;
                else
                    openReader(model.noteId);
            }
            explain("What this picture is, where it came from and what to try. (Shift+N; N shows or hides the short note)");
            ImGui::SameLine();
        }
        if (ImGui::Button("?", ImVec2(ImGui::GetFrameHeight(), 0.0f))) helpOpen_ = !helpOpen_;
        explain("Keys and mouse. (F1)");
        if (!model.problem.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, kProblem);
            ImGui::PushTextWrapPos(520.0f * scale_);
            ImGui::TextUnformatted(model.problem.c_str());
            ImGui::PopTextWrapPos();
            ImGui::PopStyleColor();
        }
        statusHeight_ = ImGui::GetWindowSize().y;
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

void Ui::helpPanel(const UiModel& model, UiActions& actions) {
    // The list is of what works on the picture on screen: a thing in space is turned, not slid, and has
    // no single point to hold or iterations to count.
    const bool orbit = model.module && model.scene && model.module->viewKind(*model.scene) == uc::ViewKind::Orbit;
    const bool point = !model.companionLabel.empty() || !model.pathLabel.empty();
    const bool iterates = model.scene && model.scene->params.count("iterations") != 0;
    std::vector<std::array<const char*, 2>> kLines;
    if (orbit) {
        kLines.push_back({"Mouse wheel", "Closer or further away"});
        kLines.push_back({"Both buttons", "Held together and dragged up or down: closer or further away"});
        kLines.push_back({"Drag", "Turn it round"});
        kLines.push_back({"Arrow keys", "Turn"});
        kLines.push_back({"+  \xE2\x88\x92", "Closer or further away"});
    } else {
        kLines.push_back({"Mouse wheel", "Zoom in or out at the pointer"});
        // (Not on a picture that is being drawn on: there the two buttons draw and rub out.)
        if (!(model.module && model.scene && model.module->brush(*model.scene) > 0.0))
            kLines.push_back({"Both buttons", "Held together and dragged up or down: zoom in or out where you began"});
        kLines.push_back({"Drag", "Move the picture"});
        kLines.push_back({"Wheel", "Over a thing that can be dragged: make it larger or smaller (with Shift: turn it)"});
        kLines.push_back({"+  \xE2\x88\x92", "Over such a thing: the same, without a wheel (a notch a press; hold for more)"});
        if (point) kLines.push_back({"Click", "Hold the point under the pointer (right-click lets it go)"});
        if (!model.companionLabel.empty()) kLines.push_back({"J", "Show or hide the small picture: the point's Julia set"});
        if (!model.pathLabel.empty()) kLines.push_back({"O", "Show or hide the path the point takes"});
        if (!model.companionLabel.empty()) kLines.push_back({"Space", "Swap the small picture with the main one"});
        kLines.push_back({"Arrow keys", "Move"});
        kLines.push_back({"+  \xE2\x88\x92", "Zoom in or out at the middle"});
    }
    kLines.push_back({"Backspace", "Back to the view before"});
    kLines.push_back({"Home", "The opening view"});
    if (iterates) {
        kLines.push_back({"[  ]", "Fewer or more iterations"});
        kLines.push_back({"A", "Iterations chosen automatically"});
    }
    static const char* const kAlways[][2] = {
        {"P", "Next palette (Shift+P: the one before)"},
        {"C", "Start or stop the colours cycling"},
        {"L", "Hold, and move the mouse: light the picture from where the pointer is (where it can be lit)"},
        {"B", "Bookmark this view"},
        {"Ctrl+Z", "Take back the last thing dragged, rolled or made by a button (Ctrl+Y: do it again)"},
        {"W", "Wander: the program travels by itself (any key or click stops it)"},
        {"Ctrl+S", "Save a wallpaper, the size of the screen"},
        {"Ctrl+Shift+S", "Save a poster: choose its size"},
        {"V", "Save a video: choose its size and length"},
        {"E", "Edit the colours: change the palette, or make your own"},
        {"N", "Hide or show the short note (Shift+N: the whole page)"},
        {"Tab", "Hide or show the panels"},
        {"F11", "Full screen"},
        {"F1", "This list"},
    };
    for (const auto& line : kAlways) kLines.push_back({line[0], line[1]});
    ImGui::SetNextWindowPos(ImVec2(model.width * 0.5f, model.height * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(24.0f * scale_, 20.0f * scale_));
    if (beginPanel("##help", model, ImGuiWindowFlags_AlwaysAutoResize, true)) {
        ImGui::PushFont(strong_, kTitleSize);
        ImGui::TextUnformatted("Keys and mouse");
        ImGui::PopFont();
        // When something has gone wrong: the form to say so on, and the file that form asks for. On the
        // title's row, because on a small screen the list is taller than the window and its foot out of sight.
        {
            const float each = 150.0f * scale_, gap = ImGui::GetStyle().ItemSpacing.x;
            const float after = ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x + 3.0f * gap;
            ImGui::SameLine(std::max(ImGui::GetWindowContentRegionMax().x - 2.0f * each - gap, after));
            if (ImGui::Button("Report a problem", ImVec2(each, 0.0f))) actions.reportProblem = true;
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Opens a form in your web browser, which asks for the log file.\nThe program itself sends nothing.");
            ImGui::SameLine();
            if (ImGui::Button("Show the log file", ImVec2(each, 0.0f))) actions.showLog = true;
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip(
                    "Opens the folder the log file is in: what the program wrote down this time,\nand beside it "
                    "what it wrote the time before.");
        }
        ImGui::Dummy(ImVec2(0.0f, 4.0f * scale_));
        if (ImGui::BeginTable("##keys", 2, ImGuiTableFlags_SizingFixedFit)) {
            for (const auto& line : kLines) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::PushStyleColor(ImGuiCol_Text, kAccent);
                ImGui::TextUnformatted(line[0]);
                ImGui::PopStyleColor();
                ImGui::TableNextColumn();
                ImGui::Dummy(ImVec2(10.0f * scale_, 0.0f));
                ImGui::SameLine();
                ImGui::TextUnformatted(line[1]);
            }
            ImGui::EndTable();
        }
        ImGui::Dummy(ImVec2(0.0f, 4.0f * scale_));
        ImGui::PushStyleColor(ImGuiCol_Text, kDim);
        ImGui::TextUnformatted("The panels step aside while you move, and come back when the pointer does.");
        ImGui::TextUnformatted("Unbridled Chaos " UC_VERSION ". Free software: the GNU General Public License, version 3.");
        ImGui::PopStyleColor();
        ImGui::Dummy(ImVec2(0.0f, 4.0f * scale_));
        if (ImGui::Button("Close", ImVec2(96.0f * scale_, 0.0f))) helpOpen_ = false;
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

// ---- The gradient editor -------------------------------------------------------------------------------

// A card for changing the palette's colours: its stops on a bar, to add, drag, recolour and remove.
// The picture follows every change, since the stops are the scene's own.
void Ui::gradientPanel(const UiModel& model, UiActions& actions) {
    using Stop = uc::Palette::Stop;
    const PaletteShelf& shelf = model.shelf ? *model.shelf : builtInShelf();
    uc::ColourSettings& colour = model.scene->colour;
    const uc::Palette now = uc::paletteFor(colour);
    const auto builtInName = [](const std::string& name) {
        const std::vector<uc::Palette>& all = uc::palettes();
        return std::any_of(all.begin(), all.end(), [&](const uc::Palette& palette) { return palette.name == name; });
    };

    // The editor's own list keeps each stop where it was made, so that one dragged past another is
    // still the one in hand. When the colours are changed from outside (another palette chosen, a
    // bookmark opened, the editor just opened) the list is taken afresh, and so is where "undo" goes back to.
    if (editorFresh_ || uc::tidiedStops(editStops_) != now.stops) {
        editStops_ = now.stops;
        editSelected_ = 0;
        editBefore_ = uc::ColourSettings{};
        editBefore_.palette = colour.palette;
        editBefore_.stops = colour.stops;
        const std::string name = colour.stops.empty() ? shelf.freshName() : PaletteShelf::tidyName(now.name);
        snprintf(editName_, sizeof(editName_), "%s", name.c_str());
        editorFresh_ = false;
        ++editTake_;
    }
    if (editStops_.empty()) return;
    editSelected_ = std::min(std::max(editSelected_, 0), static_cast<int>(editStops_.size()) - 1);
    bool changed = false;
    // A marker pressed or a colour added becomes the one in hand only after the picker has been
    // drawn for the old one: a number typed for the old one and not yet entered is its, not the new one's.
    int select = -1;

    ImGui::SetNextWindowPos(ImVec2((kMargin * 2.0f + kPanelWidth) * scale_, kMargin * scale_));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20.0f * scale_, 16.0f * scale_));
    if (beginPanel("##gradient", model, ImGuiWindowFlags_AlwaysAutoResize, true)) {
        // (Each taking of the stops is a new set of controls: a marker held through a change of
        // palette does not go on to drag the new palette's.)
        ImGui::PushID(editTake_);
        const float pickerWidth = 236.0f * scale_, sideWidth = 150.0f * scale_;
        const float barWidth = pickerWidth + ImGui::GetStyle().ItemSpacing.x + sideWidth, barHeight = 34.0f * scale_;
        ImGui::PushFont(strong_, kTitleSize);
        ImGui::TextUnformatted("Edit the colours");
        ImGui::PopFont();
        ImGui::PushStyleColor(ImGuiCol_Text, kDim);
        ImGui::PushTextWrapPos(barWidth);
        ImGui::TextUnformatted("Click the bar to add a colour. Drag the markers under it, and click one to change its colour.");
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
        ImGui::Dummy(ImVec2(0.0f, 4.0f * scale_));

        // The bar: the palette once round, left to right.
        const ImVec2 bar = ImGui::GetCursorScreenPos();
        const float mouseX = ImGui::GetIO().MousePos.x;
        const auto placeOf = [&](float x) { return std::min(std::max((x - bar.x) / barWidth, 0.0f), 0.9999f); };
        ImGui::InvisibleButton("##bar", ImVec2(barWidth, barHeight));
        const bool full = editStops_.size() >= uc::ColourSettings::kMostStops;
        if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !full) {
            editStops_.push_back(now.colourAt(placeOf(mouseX)));
            select = static_cast<int>(editStops_.size()) - 1;
            changed = true;
        }
        if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        explain(full ? "A palette holds 32 colours at most. Remove one to add another." : "Click to add a colour here.");
        paletteStrip(now, bar.x, bar.y, barWidth, barHeight);

        // The markers. The one in hand is offered the mouse first (it may sit on top of another) and drawn last.
        const float markerTop = bar.y + barHeight + 3.0f * scale_, markerHalf = 7.0f * scale_, markerHeight = 19.0f * scale_;
        std::vector<int> order{editSelected_};
        for (int i = 0; i < static_cast<int>(editStops_.size()); ++i)
            if (i != editSelected_) order.push_back(i);
        for (const int i : order) {
            Stop& stop = editStops_[static_cast<size_t>(i)];
            const float x = bar.x + static_cast<float>(stop.at) * barWidth;
            ImGui::PushID(i);
            // (Kept inside the bar's width, so that a marker at the far end does not widen the card.)
            ImGui::SetCursorScreenPos(ImVec2(std::min(x - markerHalf, bar.x + barWidth - markerHalf * 2.0f), markerTop));
            ImGui::InvisibleButton("##stop", ImVec2(markerHalf * 2.0f, markerHeight));
            if (ImGui::IsItemActivated()) {
                select = i;
                editGrab_ = mouseX - x;
            }
            // A click that wobbles is still a click: the marker moves only once the pointer has
            // plainly been dragged, and then by as much as the pointer has, from where it took hold.
            if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
                const double to = placeOf(mouseX - editGrab_);
                if (to != stop.at) {
                    stop.at = to;
                    changed = true;
                }
            }
            if (ImGui::IsItemHovered() || ImGui::IsItemActive()) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
            ImGui::PopID();
        }
        ImDrawList* draw = ImGui::GetWindowDrawList();
        for (size_t k = order.size(); k-- > 0;) {
            const int i = order[k];
            const Stop& stop = editStops_[static_cast<size_t>(i)];
            const float x = std::round(bar.x + static_cast<float>(stop.at) * barWidth);
            const bool selected = i == editSelected_;
            const ImU32 edge = ImGui::GetColorU32(selected ? kText : faded(kText, 0.45f));
            const ImU32 fill = ImGui::GetColorU32(ImVec4(stop.red / 255.0f, stop.green / 255.0f, stop.blue / 255.0f, 1.0f));
            const float point = 6.0f * scale_;
            draw->AddTriangleFilled(ImVec2(x, markerTop), ImVec2(x - markerHalf, markerTop + point),
                                    ImVec2(x + markerHalf, markerTop + point), edge);
            draw->AddRectFilled(ImVec2(x - markerHalf, markerTop + point), ImVec2(x + markerHalf, markerTop + markerHeight), fill,
                                2.0f * scale_);
            draw->AddRect(ImVec2(x - markerHalf, markerTop + point), ImVec2(x + markerHalf, markerTop + markerHeight), edge, 2.0f * scale_,
                          0, (selected ? 2.0f : 1.0f) * scale_);
        }
        ImGui::SetCursorScreenPos(ImVec2(bar.x, markerTop + markerHeight));
        ImGui::Dummy(ImVec2(barWidth, 8.0f * scale_));

        // The marker in hand: its colour, its place, and the things to do with the whole palette.
        Stop& stop = editStops_[static_cast<size_t>(editSelected_)];
        float rgb[3] = {stop.red / 255.0f, stop.green / 255.0f, stop.blue / 255.0f};
        ImGui::SetNextItemWidth(pickerWidth);
        if (ImGui::ColorPicker3("##colour", rgb,
                                ImGuiColorEditFlags_NoSidePreview | ImGuiColorEditFlags_NoSmallPreview | ImGuiColorEditFlags_NoLabel |
                                    ImGuiColorEditFlags_PickerHueBar | ImGuiColorEditFlags_DisplayRGB | ImGuiColorEditFlags_DisplayHex)) {
            const auto byte = [](float value) { return static_cast<uint8_t>(std::lround(std::min(std::max(value, 0.0f), 1.0f) * 255.0f)); };
            const Stop to{stop.at, byte(rgb[0]), byte(rgb[1]), byte(rgb[2])};
            if (to != stop) {
                stop = to;
                changed = true;
            }
        }
        ImGui::SameLine();
        ImGui::BeginGroup();
        ImGui::PushStyleColor(ImGuiCol_Text, kDim);
        ImGui::TextUnformatted("This colour's place");
        ImGui::PopStyleColor();
        double percent = stop.at * 100.0;
        const double lowest = 0.0, highest = 99.99;
        ImGui::SetNextItemWidth(sideWidth);
        if (ImGui::SliderScalar("##place", ImGuiDataType_Double, &percent, &lowest, &highest, "%.1f%%", ImGuiSliderFlags_AlwaysClamp)) {
            stop.at = percent / 100.0;
            changed = true;
        }
        explain("Where round the palette this colour sits: 0% is the left end of the bar.");
        ImGui::BeginDisabled(editStops_.size() <= 2);
        if (ImGui::Button("Remove it", ImVec2(sideWidth, 0.0f))) {
            editStops_.erase(editStops_.begin() + editSelected_);
            editSelected_ = std::max(editSelected_ - 1, 0);
            select = -1;
            changed = true;
        }
        ImGui::EndDisabled();
        explain("Takes this colour out of the palette. A palette keeps at least two.");
        ImGui::Dummy(ImVec2(0.0f, 10.0f * scale_));
        ImGui::PushStyleColor(ImGuiCol_Text, kDim);
        ImGui::TextUnformatted("The whole palette");
        ImGui::PopStyleColor();
        // (After either of these the colour in hand is still the one it was, wherever it has gone.)
        if (ImGui::Button("Reverse", ImVec2(sideWidth, 0.0f))) {
            Stop inHand = editStops_[static_cast<size_t>(editSelected_)];
            inHand.at = inHand.at == 0.0 ? 0.0 : 1.0 - inHand.at;
            editStops_ = uc::reversedStops(editStops_);
            const auto found = std::find(editStops_.begin(), editStops_.end(), uc::tidiedStops({inHand}).front());
            editSelected_ = found != editStops_.end() ? static_cast<int>(found - editStops_.begin()) : 0;
            select = -1;
            changed = true;
        }
        explain("The same colours, running the other way.");
        if (ImGui::Button("Space evenly", ImVec2(sideWidth, 0.0f))) {
            // Where the colour in hand comes in the order the stops are put in (a sort that keeps ties as they were).
            const size_t mine = static_cast<size_t>(editSelected_);
            int rank = 0;
            for (size_t k = 0; k < editStops_.size(); ++k)
                if (editStops_[k].at < editStops_[mine].at || (editStops_[k].at == editStops_[mine].at && k < mine)) ++rank;
            editStops_ = uc::evenlySpaced(editStops_);
            editSelected_ = rank;
            select = -1;
            changed = true;
        }
        explain("Keeps the colours in their order and puts them at equal distances.");
        // (A new name alone is not a change to undo.)
        const bool same = editBefore_.stops == colour.stops && (!colour.stops.empty() || editBefore_.palette == colour.palette);
        ImGui::BeginDisabled(same);
        if (ImGui::Button("Undo changes", ImVec2(sideWidth, 0.0f))) {
            colour.palette = editBefore_.palette;
            colour.stops = editBefore_.stops;
            actions.sceneChanged = actions.coloursEdited = true;
            editorFresh_ = true;
            changed = false;
        }
        ImGui::EndDisabled();
        explain("Back to the palette as it was when you began on it.");
        ImGui::EndGroup();
        if (select >= 0 && select < static_cast<int>(editStops_.size())) editSelected_ = select;

        if (changed && !editorFresh_) {
            // Colours changed by hand are the user's own from here on, under a name of their own.
            if (colour.stops.empty()) {
                std::string name = PaletteShelf::tidyName(editName_);
                if (name.empty() || builtInName(name)) name = shelf.freshName();
                colour.palette = name;
            }
            colour.stops = uc::tidiedStops(editStops_);
            actions.sceneChanged = actions.coloursEdited = true;
        }

        // What these colours are, and keeping them.
        ImGui::Dummy(ImVec2(0.0f, 6.0f * scale_));
        const bool own = !colour.stops.empty();
        const std::string called = own ? colour.palette : now.name;
        const int place = shelf.indexOf(colour);
        const bool saved = own && place >= 0 && shelf.kindOf(static_cast<size_t>(place)) == PaletteShelf::Kind::Saved;
        std::string what;
        if (!own)
            what = "\"" + called + "\" is one of the built-in palettes. Change anything and the colours become your own.";
        else if (saved)
            what = "\"" + called + "\" is saved, and is in the palette list.";
        else if (shelf.hasSaved(called))
            what = "\"" + called + "\" has changed since it was saved.";
        else
            what = "These colours are not saved. They stay with this picture and its bookmarks; saved, they join the palette list.";
        ImGui::PushStyleColor(ImGuiCol_Text, kDim);
        ImGui::PushTextWrapPos(barWidth);
        ImGui::TextUnformatted(what.c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();

        const ImGuiStyle& style = ImGui::GetStyle();
        const float saveWidth = ImGui::CalcTextSize("Save over it").x + style.FramePadding.x * 2.0f;
        const float removeWidth = ImGui::CalcTextSize("Delete").x + style.FramePadding.x * 2.0f;
        ImGui::SetNextItemWidth(barWidth - saveWidth - removeWidth - style.ItemSpacing.x * 2.0f);
        if (ImGui::InputText("##palettename", editName_, sizeof(editName_))) {
            // The name typed is the colours' name at once (in the list, in a bookmark), saved or not.
            const std::string name = PaletteShelf::tidyName(editName_);
            if (own && !name.empty() && !builtInName(name) && name != colour.palette) {
                colour.palette = name;
                actions.sceneChanged = actions.coloursEdited = true;
            }
        }
        explain("The name of these colours, and the name they are saved under.");
        const std::string typed = PaletteShelf::tidyName(editName_);
        const bool nameable = !typed.empty() && !builtInName(typed);
        const bool asSaved = saved && typed == called;  // saved as it stands: nothing to do
        const bool replaces = shelf.hasSaved(typed) && !asSaved;
        ImGui::SameLine();
        ImGui::BeginDisabled(!own || !nameable || asSaved);
        if (ImGui::Button(replaces ? "Save over it" : "Save", ImVec2(saveWidth, 0.0f))) {
            actions.savePalette = typed;
            editBefore_.palette = typed;  // "Undo changes" goes back no further than what was saved
            editBefore_.stops = colour.stops;
        }
        ImGui::EndDisabled();
        explain(!own                 ? "Nothing to save yet: this is still the built-in palette."
                : builtInName(typed) ? "That is the name of a built-in palette. Give these colours another."
                : typed.empty()      ? "Give the colours a name first."
                : asSaved            ? "Saved already."
                : replaces           ? "There is a saved palette called \"" + typed + "\" already: these colours take its place."
                                     : "Keeps these colours in the palette list, after the built-in ones.");
        ImGui::SameLine();
        // (Only the palette on screen, under the name in the box: never one that merely shares a typed name.)
        const bool removable = own && typed == called && shelf.hasSaved(called);
        ImGui::BeginDisabled(!removable);
        if (ImGui::Button("Delete", ImVec2(removeWidth, 0.0f))) actions.removePalette = called;
        ImGui::EndDisabled();
        explain(removable ? "Takes the saved palette \"" + called +
                                "\" off the list. Its file goes to the Recycle Bin; the colours stay on this picture."
                          : std::string("Deletes a saved palette, when the one on screen is saved."));

        ImGui::Dummy(ImVec2(0.0f, 4.0f * scale_));
        if (ImGui::Button("Close", ImVec2(96.0f * scale_, 0.0f))) editorOpen_ = false;
        explain("(E, or Esc)");
        ImGui::PopID();
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

// ---- The notes ----------------------------------------------------------------------------------------

void Ui::openReader(const std::string& page) {
    // (Before the first frame the pages are not known here yet: build() puts a page that does not
    // exist right.)
    std::string next = page;
    if (readerNotes_ && !readerNotes_->find(next)) next = kContentsPage;
    if (readerOpen_ && readerPage_ == next) return;
    if (readerOpen_ && !readerPage_.empty()) readerBack_.push_back(readerPage_);
    if (!readerOpen_) readerBack_.clear();
    readerPage_ = next;
    readerOpen_ = true;
    readerToTop_ = true;
}

void Ui::followLink(const std::string& target, UiActions& actions) {
    std::string rest;
    switch (uc::noteLinkKind(target, rest)) {
    case uc::NoteLinkKind::Web:
        actions.openUrl = rest;
        break;
    case uc::NoteLinkKind::Page:
        openReader(rest);
        break;
    case uc::NoteLinkKind::Show:
        actions.show = rest;
        break;
    case uc::NoteLinkKind::Unknown:
        break;
    }
}

// Some words of a note, folded to the width there is, each run in its own style. Links are coloured,
// and take a click.
void Ui::noteSpans(const std::vector<uc::NoteSpan>& spans, float indent, UiActions& actions) {
    const float wrap = std::max(ImGui::GetContentRegionAvail().x - indent, 60.0f * scale_);
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const ImVec2 origin(start.x + indent, start.y);
    const float letters = ImGui::GetTextLineHeight();
    const float line = std::round(letters * kNoteLeading);
    const float size = ImGui::GetFontSize();
    ImDrawList* draw = ImGui::GetWindowDrawList();

    // First the pieces: each run of letters with no space in it, in its span's style, and how many
    // spaces came before it. (Measured by the font itself: Dear ImGui's own measure rounds every
    // word up to a whole pixel, which adds up to loose spacing along a line.)
    struct Piece {
        const uc::NoteSpan* span;
        ImFont* font;
        const char* from;
        const char* to;
        float width;
        float gap;   // the room the spaces before it take
        bool first;  // of its span's pieces
    };
    std::vector<Piece> pieces;
    int spaces = 0;
    for (const uc::NoteSpan& span : spans) {
        ImFont* const font = span.style == uc::NoteStyle::Strong ? strong_ : span.style == uc::NoteStyle::Emphasis ? emphasis_ : body_;
        ImGui::PushFont(font, 0.0f);
        const float space = font->CalcTextSizeA(size, FLT_MAX, 0.0f, " ", nullptr).x;
        const char* at = span.text.c_str();
        const char* const end = at + span.text.size();
        bool first = true;
        while (at < end) {
            if (*at == ' ') {
                ++spaces;
                ++at;
                continue;
            }
            const char* wordEnd = at;
            while (wordEnd < end && *wordEnd != ' ') ++wordEnd;
            // (More than one space is kept, up to a point: a formula may be set out with them.)
            pieces.push_back({&span, font, at, wordEnd, font->CalcTextSizeA(size, FLT_MAX, 0.0f, at, wordEnd).x,
                              static_cast<float>(std::min(spaces, 8)) * space, first});
            first = false;
            spaces = 0;
            at = wordEnd;
        }
        ImGui::PopFont();
    }

    // Then the lines. A word is the pieces up to the next space, whatever their styles, and it goes
    // to the next line whole: a full stop is not parted from the link it follows.
    struct Hit {
        ImVec2 from, to;
        const uc::NoteSpan* span;
    };
    std::vector<Hit> hits;
    float x = 0.0f, y = 0.0f;
    for (size_t at = 0; at < pieces.size();) {
        size_t wordEnd = at + 1;
        float width = pieces[at].width;
        while (wordEnd < pieces.size() && pieces[wordEnd].gap == 0.0f) width += pieces[wordEnd++].width;
        float gap = x > 0.0f ? pieces[at].gap : 0.0f;
        if (x > 0.0f && x + gap + width > wrap) {
            x = 0.0f;
            y += line;
            gap = 0.0f;
        }
        for (size_t i = at; i < wordEnd; ++i) {
            const Piece& piece = pieces[i];
            const float before = i == at ? gap : 0.0f;
            const ImVec2 from(origin.x + x, origin.y + y);
            const bool link = !piece.span->link.empty();
            draw->AddText(piece.font, size, ImVec2(from.x + before, from.y), ImGui::GetColorU32(link ? kAccent : kText), piece.from,
                          piece.to);
            // (A link's underline runs under the spaces between its words, not under the one before it.)
            if (link)
                hits.push_back({ImVec2(from.x + (piece.first ? before : 0.0f), from.y),
                                ImVec2(from.x + before + piece.width, from.y + letters), piece.span});
            x += before + piece.width;
        }
        at = wordEnd;
    }

    // The links take the pointer: one button a piece, the whole link lit when the pointer is on any of it.
    const uc::NoteSpan* lit = nullptr;
    for (const Hit& hit : hits) {
        ImGui::SetCursorScreenPos(hit.from);
        ImGui::PushID(links_++);
        if (ImGui::InvisibleButton("##link", ImVec2(std::max(hit.to.x - hit.from.x, 1.0f), std::max(hit.to.y - hit.from.y, 1.0f))))
            followLink(hit.span->link, actions);
        if (ImGui::IsItemHovered()) {
            lit = hit.span;
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            std::string rest;
            const uc::NoteLinkKind kind = uc::noteLinkKind(hit.span->link, rest);
            if (kind == uc::NoteLinkKind::Web) explain("Opens in your web browser: " + rest);
            if (kind == uc::NoteLinkKind::Show) explain("Takes the explorer there.");
        }
        ImGui::PopID();
    }
    for (const Hit& hit : hits)
        draw->AddLine(ImVec2(hit.from.x, hit.to.y + 1.0f), ImVec2(hit.to.x, hit.to.y + 1.0f),
                      ImGui::GetColorU32(faded(kAccent, hit.span == lit ? 0.95f : 0.35f)), 1.0f * scale_);
    // The room the words took, as one item, so that what follows goes under them.
    ImGui::SetCursorScreenPos(start);
    ImGui::Dummy(ImVec2(indent + wrap, y + letters));
}

// The short note about the picture as it stands: a card at the top, between the side panels.
void Ui::notePanel(const UiModel& model, UiActions& actions) {
    const uc::NotePage* page = model.notes ? model.notes->find(model.noteId) : nullptr;
    if (!page) return;
    const float left = (kMargin + kPanelWidth + kMargin) * scale_, right = model.width - left;
    const float width = std::min(kNoteWidth * scale_, right - left);
    if (width < kNoteNarrowest * scale_) return;
    ImGui::SetNextWindowPos(ImVec2((left + right) * 0.5f, kMargin * scale_), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(width, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f * scale_, 11.0f * scale_));
    if (beginPanel("##note", model)) {
        ImGui::PushFont(strong_, 0.0f);
        ImGui::TextUnformatted(page->title.c_str());
        ImGui::PopFont();
        // The two things to do with it, at the right of the title's line.
        const ImGuiStyle& style = ImGui::GetStyle();
        const float more = ImGui::CalcTextSize("Read more").x + style.FramePadding.x * 2.0f;
        const float hide = ImGui::CalcTextSize("Hide").x + style.FramePadding.x * 2.0f;
        ImGui::SameLine(ImGui::GetWindowWidth() - style.WindowPadding.x - more - hide - style.ItemSpacing.x);
        if (ImGui::SmallButton("Read more")) openReader(page->id);
        explain("The whole page: what it is, where it came from, what to try. (Shift+N)");
        ImGui::SameLine();
        if (ImGui::SmallButton("Hide")) noteShown_ = false;
        explain("Puts the note away. N brings it back.");
        noteSpans(page->brief, 0.0f, actions);
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

// A whole page, down the right-hand side, where the bookmarks are when it is shut.
void Ui::readerPanel(const UiModel& model, UiActions& actions, float top, float bottom) {
    const uc::NotePage* page = model.notes ? model.notes->find(readerPage_) : nullptr;
    if (!page) return;  // (build() has seen to it that there is one)
    const float width = std::min(kReaderWidth * scale_, model.width * kReaderShare);
    const float height = std::max(bottom - top, 120.0f * scale_);
    ImGui::SetNextWindowPos(ImVec2(model.width - kMargin * scale_, top), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(width, height));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20.0f * scale_, 16.0f * scale_));
    if (beginPanel("##reader", model, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        ImGui::PushFont(strong_, kTitleSize);
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(page->title.c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopFont();

        const ImGuiStyle& style = ImGui::GetStyle();
        const float footer = ImGui::GetFrameHeightWithSpacing() + style.ItemSpacing.y + 2.0f * scale_;
        // (Asked for before the page is begun, so that a new page is never seen where the old one was scrolled to.)
        if (readerToTop_) ImGui::SetNextWindowScroll(ImVec2(-1.0f, 0.0f));
        readerToTop_ = false;
        if (ImGui::BeginChild("##page", ImVec2(0.0f, -footer))) {
            noteSpans(page->brief, 0.0f, actions);
            for (const uc::NoteBlock& block : page->blocks) {
                switch (block.kind) {
                case uc::NoteBlockKind::Heading:
                    ImGui::Dummy(ImVec2(0.0f, 6.0f * scale_));
                    ImGui::PushFont(strong_, kNoteHeadingSize);
                    ImGui::PushTextWrapPos(0.0f);
                    ImGui::TextUnformatted(uc::noteWords(block.spans).c_str());
                    ImGui::PopTextWrapPos();
                    ImGui::PopFont();
                    break;
                case uc::NoteBlockKind::Item: {
                    const ImVec2 at = ImGui::GetCursorScreenPos();
                    ImGui::GetWindowDrawList()->AddText(ImVec2(at.x + 3.0f * scale_, at.y), ImGui::GetColorU32(kDim), "\xE2\x80\xA2");
                    noteSpans(block.spans, 18.0f * scale_, actions);
                    break;
                }
                case uc::NoteBlockKind::Formula: {
                    // A formula is set apart and a little heavier, as it would be in a book.
                    std::vector<uc::NoteSpan> heavy = block.spans;
                    for (uc::NoteSpan& span : heavy) span.style = uc::NoteStyle::Strong;
                    noteSpans(heavy, 20.0f * scale_, actions);
                    break;
                }
                case uc::NoteBlockKind::Paragraph:
                default:
                    noteSpans(block.spans, 0.0f, actions);
                    ImGui::Dummy(ImVec2(0.0f, 1.0f * scale_));  // a little more room between paragraphs than between list items
                    break;
                }
            }
            ImGui::Dummy(ImVec2(0.0f, 4.0f * scale_));
        }
        ImGui::EndChild();

        ImGui::Dummy(ImVec2(0.0f, 2.0f * scale_));
        // "This picture" is the one to go when the reader is too narrow for all four.
        const auto wide = [&](const char* label) { return ImGui::CalcTextSize(label).x + style.FramePadding.x * 2.0f; };
        const float close = wide("Close");
        const bool room = wide("\xE2\x80\xB9  Back") + wide("Contents") + wide("This picture") + close + style.ItemSpacing.x * 3.0f <=
                          ImGui::GetContentRegionAvail().x;
        ImGui::BeginDisabled(readerBack_.empty());
        if (ImGui::Button("\xE2\x80\xB9  Back")) {
            readerPage_ = readerBack_.back();
            readerBack_.pop_back();
            readerToTop_ = true;
        }
        ImGui::EndDisabled();
        explain("The page you came from.");
        ImGui::SameLine();
        ImGui::BeginDisabled(readerPage_ == kContentsPage);
        if (ImGui::Button("Contents")) openReader(kContentsPage);
        ImGui::EndDisabled();
        explain("Every page there is.");
        ImGui::SameLine();
        if (room && model.noteId != readerPage_ && model.notes->find(model.noteId)) {
            if (ImGui::Button("This picture")) openReader(model.noteId);
            explain("The page about the picture on screen now.");
            ImGui::SameLine();
        }
        ImGui::SameLine(ImGui::GetWindowWidth() - style.WindowPadding.x - close);
        if (ImGui::Button("Close")) closeReader();
        explain("Back to the bookmarks. (Esc)");
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

// Ambient mode: nothing but the picture, darkened while one gives way to another, and the name of the
// place it is going to for a few seconds at the foot of the window.
void Ui::wanderLayer(const UiModel& model) {
    const ImVec2 size(static_cast<float>(model.width), static_cast<float>(model.height));
    if (model.veil > 0.0f)
        ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0.0f, 0.0f), size,
                                                      ImGui::GetColorU32(ImVec4(0.0f, 0.0f, 0.0f, std::min(model.veil, 1.0f))));
    if (!model.caption.empty() && model.captionAlpha > 0.0f) {
        // Dark behind light, a pixel off, so the words can be read on any colours.
        const float text = kTitleSize * scale_;
        const ImVec2 at(kMargin * scale_ * 1.5f, size.y - kMargin * scale_ * 1.5f - text);
        ImDrawList* draw = ImGui::GetForegroundDrawList();
        const float a = std::min(model.captionAlpha, 1.0f);
        for (int dx = -1; dx <= 1; ++dx)
            for (int dy = -1; dy <= 1; ++dy)
                if (dx != 0 || dy != 0)
                    draw->AddText(strong_, text, ImVec2(at.x + dx * 1.5f * scale_, at.y + dy * 1.5f * scale_),
                                  ImGui::GetColorU32(ImVec4(0.0f, 0.0f, 0.0f, 0.45f * a)), model.caption.c_str());
        draw->AddText(strong_, text, at, ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 0.92f * a)), model.caption.c_str());
    }
    if (model.hidePointer) ImGui::SetMouseCursor(ImGuiMouseCursor_None);
}

// ---- Everything, once a frame -----------------------------------------------------------------------

UiActions Ui::build(const UiModel& model) {
    UiActions actions;
    companionTop_ = 0.0f;
    overCompanion_ = false;
    overSaving_ = false;
    links_ = 0;
    readerNotes_ = model.notes;
    // (Before anything is drawn this frame. Each change to a palette being edited is another strip.)
    if (strips_.size() > 96) strips_.clear();
    if (!model.module || !model.scene || !model.registry || model.width <= 0 || model.height <= 0) return actions;

    // The layer behind the windows is drawn in two parts: the module's lines (added later, by overlay)
    // underneath, the panels' glass on top.
    ImGui::GetBackgroundDrawList()->ChannelsSplit(2);
    ImGui::GetBackgroundDrawList()->ChannelsSetCurrent(1);
    layered_ = true;

    if (model.wandering) {
        wanderLayer(model);
        statusHeight_ = 0.0f;
        listOpen_ = false;
        return actions;
    }

    // A problem is shown whatever the panels are doing, and so is the help card once asked for.
    const float alpha = model.alpha;
    const bool showPanels = alpha > 0.02f;
    const bool showStatus = showPanels || !model.problem.empty();

    if (showStatus) {
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, model.problem.empty() ? alpha : 1.0f);
        statusPanel(model, actions);
        ImGui::PopStyleVar();
    } else {
        statusHeight_ = 0.0f;
    }
    if (!model.blank.empty()) {
        ImGui::SetNextWindowPos(ImVec2(model.width * 0.5f, model.height * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 1.0f);
        if (beginPanel("##blank", model, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs)) {
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 420.0f * scale_);
            ImGui::TextUnformatted(model.blank.c_str());
            ImGui::PopTextWrapPos();
        }
        ImGui::End();
        ImGui::PopStyleVar();
    }
    if (model.companion && model.companionWidth > 0 && model.companionHeight > 0) {
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 1.0f);
        companionPanel(model, actions);
        ImGui::PopStyleVar();
    }
    // The right-hand panel stops above the small picture when it is there. The page reader, once asked
    // for, takes the bookmarks' place.
    const float top = kMargin * scale_;
    const float rightBottom = (companionTop_ > 0.0f ? companionTop_ : static_cast<float>(model.height)) - kMargin * scale_;
    if (readerOpen_ && !(model.notes && model.notes->find(readerPage_))) {
        readerPage_ = kContentsPage;
        if (!(model.notes && model.notes->find(readerPage_))) readerOpen_ = false;
    }
    if (showPanels) {
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha);
        explorePanel(model, actions, top, model.height - kMargin * scale_ - statusHeight_ - kMargin * scale_);
        if (!readerOpen_) bookmarksPanel(model, actions, top, rightBottom);
        // (The cards that were asked for come first: the note would lie across the poster card's top.)
        if (noteShown_ && !readerOpen_ && !posterOpen_ && !videoOpen_ && !editorOpen_ && !helpOpen_) notePanel(model, actions);
        ImGui::PopStyleVar();
    }
    // The cards that were asked for, and the line about a picture being saved, stay whatever the
    // panels are doing.
    UiModel card = model;
    card.takesMouse = true;
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 1.0f);
    if (!model.saveLine.empty()) savingPanel(card, actions);
    if (readerOpen_ && !helpOpen_) readerPanel(card, actions, top, rightBottom);  // the list of keys has the window to itself
    // (The list of keys has the middle of the window to itself.)
    if (posterOpen_ && !helpOpen_) posterPanel(card, actions);
    if (videoOpen_ && !helpOpen_) videoPanel(card, actions);
    if (editorOpen_ && !helpOpen_) gradientPanel(card, actions);
    if (helpOpen_) helpPanel(card, actions);
    ImGui::PopStyleVar();

    // "In use" covers the pointer resting on a panel, a slider being dragged, a menu open, a name being typed.
    // Only while the panels take the mouse: Dear ImGui's idea of what the pointer is over is a frame old,
    // and panels that have just stepped aside for a zoom must not be called back by it.
    const ImGuiIO& io = ImGui::GetIO();
    listOpen_ = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup);
    actions.engaged = ((helpOpen_ || posterOpen_ || videoOpen_ || editorOpen_ || readerOpen_) &&
                       ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)) ||
                      (model.takesMouse && showPanels &&
                       (ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) ||
                        ImGui::IsAnyItemActive() || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup) || io.WantTextInput));
    return actions;
}
