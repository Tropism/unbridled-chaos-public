#pragma once
#include "Bookmarks.h"
#include "NotesLibrary.h"
#include "PaletteShelf.h"
#include "VideoSaver.h"

#include "core/Gpu.h"
#include "core/Window.h"
#include "kit/Module.h"

#include <map>
#include <string>
#include <vector>

struct ImFont;

// A stretch of line to draw over the picture, in the window's pixels.
struct UiSegment {
    float ax = 0.0f, ay = 0.0f, bx = 0.0f, by = 0.0f;
    float age = 0.0f;  // 0 at the start of the path, 1 at its end: later stretches are drawn fainter
};
struct UiPoint {
    float x = 0.0f, y = 0.0f;
    float age = 0.0f;  // as for a segment
};

// A line through many points, in one colour (kit's Trace), and a dot (kit's Spot), in pixels.
struct UiTrail {
    std::vector<UiPoint> points;  // each one's age: 0 at the new end, 1 at the old
    float red = 1.0f, green = 1.0f, blue = 1.0f, strength = 1.0f;
    bool fades = true;
    bool head = false;  // a disc at the last point
};
struct UiSpot {
    float x = 0.0f, y = 0.0f;
    float red = 1.0f, green = 1.0f, blue = 1.0f;
    bool hollow = false;
};

// What a module wants drawn over its picture this frame (kit's Overlay), already turned into pixels.
struct UiOverlay {
    std::vector<UiSegment> path;
    std::vector<UiPoint> dots;   // the path's points that are on screen, and the overlay's loose dots
    std::vector<UiPoint> marks;  // ringed
    bool held = false;           // the marked point is held, not following the pointer
    // Things that move over the picture (Module::traces).
    std::vector<UiTrail> trails;
    std::vector<UiSpot> spots;
    // Things that can be dragged (Module::handles), and which of them the pointer is on or has hold
    // of (-1: none).
    std::vector<UiPoint> handles;
    std::vector<bool> otherHandles;  // which of them are of the second sort (uc::Handle::other)
    std::vector<bool> minorHandles;  // and which are lesser ones, drawn smaller (uc::Handle::minor)
    std::vector<float> handleSizes;  // and how large each is against the ordinary (uc::Handle::size)
    int hotHandle = -1;
};

// What the panels show this frame. The interface reads it; the scene's settings and colours it may also
// change in place (and says so in UiActions).
struct UiModel {
    int width = 0;  // the window's picture, in pixels
    int height = 0;
    const uc::ModuleRegistry* registry = nullptr;
    // The modules this PC cannot draw (by id), and why: marked in the list, which they stay in.
    const std::map<std::string, std::string>* unable = nullptr;
    uc::Module* module = nullptr;
    uc::Scene* scene = nullptr;
    std::string status;    // "Zoom 808×  ·  1,730 iterations"
    std::string activity;  // what is going on, if anything: "sharpening"
    std::string problem;   // something wrong the user should see; shown even while the panels are faded
    // Why there is no picture at all (a module this PC cannot draw): said in the middle of the
    // window, where the picture would be, whatever the panels are doing.
    std::string blank;
    BookmarkStore* mine = nullptr;        // the user's bookmarks
    BookmarkStore* places = nullptr;      // the module's built-in places to visit
    const PaletteShelf* shelf = nullptr;  // the palettes there are to choose from (null: the built-in ones)
    float alpha = 1.0f;                   // how solid the panels are (PanelFade)
    bool takesMouse = true;               // whether they may take the mouse (PanelFade)
    // The blurred picture to show through the panels, or null for plain dark panels.
    ID3D11ShaderResourceView* backdrop = nullptr;

    // ---- The point tools (kit's ProbeTools). An empty label: the module does not offer that tool. ----
    std::string companionLabel;  // "Julia set of the point"
    std::string pathLabel;       // "Path of the point"
    bool showCompanion = false;  // the tools' tick boxes
    bool showPath = false;
    bool pathLocked = false;        // shown whatever the box says (a game being played slowly): the box cannot be changed
    std::string probeText;          // a line under them: which point is held, or how to hold one
    uc::Readout readout;            // what the module has to say about the picture: lines and perhaps a graph
    bool smoothingOffered = true;   // a saved picture can be smoothed (some pictures are smooth already)
    bool smoothnessOffered = true;  // the colours have bands for the Smoothness slider to blend
    bool reliefOffered = false;     // the picture can be lit from one side (Module::canBeLit)
    // ---- The notes ----
    const NotesLibrary* notes = nullptr;
    std::string noteId;  // the page about the picture as it stands, or empty
    // The small picture in the corner, or null for none. It is companionWidth x companionHeight pixels
    // (see Ui::companionSize).
    ID3D11ShaderResourceView* companion = nullptr;
    int companionWidth = 0, companionHeight = 0;
    std::string companionTitle;
    bool companionMarked = false;  // ring this point of it (in its own pixels)
    float companionMarkX = 0.0f, companionMarkY = 0.0f;

    // ---- Saving a picture (PictureSaver) ----
    int screenWidth = 0, screenHeight = 0;  // the screen the window is on: the size of a wallpaper
    // A line about the picture being saved or the one just saved, shown at the bottom of the window
    // whatever the panels are doing. Empty: nothing to say.
    std::string saveLine;    // "Saving the poster, 7016 × 4961"
    std::string saveDetail;  // "about 12 s left"
    bool saving = false;     // it is under way: show how far, and offer to cancel
    float saveProgress = 0.0f;
    bool saved = false;       // it is finished: offer to show the file
    bool saveFailed = false;  // the line says what went wrong

    // ---- Saving a video (VideoSaver) ----
    Film film;  // what a video of the picture on screen would be (only worked out while the card is open)

    // ---- Ambient mode (Wander): the picture has the window to itself ----
    bool wandering = false;     // no panels at all
    float veil = 0.0f;          // how dark the picture is drawn, 0 to 1 (one picture giving way to another)
    std::string caption;        // a few words at the foot of the window: the name of the place
    float captionAlpha = 0.0f;  // how solid they are
    bool hidePointer = false;   // the pointer has been still a while: it is put away
};

// What the user asked for through the panels this frame. The app carries these out.
struct UiActions {
    bool sceneChanged = false;       // a setting or a colour was changed (already written into the scene)
    bool coloursEdited = false;      // the palette's colours or name were changed by hand in the editor
    bool openingView = false;        // go back to the module's opening view
    bool resetColours = false;       // colours back to how a new scene has them
    bool toggleCycle = false;        // start or stop the colours travelling
    bool addBookmark = false;        // bookmark the current view
    const Bookmark* open = nullptr;  // go to this bookmark
    std::string removeId;            // delete this bookmark of the user's
    std::string renameId;            // rename this bookmark of the user's...
    std::string renameTo;            // ...to this
    std::string moduleId;            // switch to this module
    std::string pressed;             // one of the module's buttons (a ParamSpec's id) was pressed
    bool toggleCompanion = false;    // show or hide the small picture in the corner
    bool togglePath = false;         // show or hide the path of the point
    bool swap = false;               // the small picture and the main one change places
    bool saveWallpaper = false;      // save the picture at the screen's size
    bool savePoster = false;         // save it at posterWidth x posterHeight
    int posterWidth = 0, posterHeight = 0;
    bool cancelSave = false;     // stop the picture being saved
    bool dismissSave = false;    // clear the line about the last one
    bool showSaved = false;      // open the folder with the saved picture picked out
    bool reportProblem = false;  // open the forms for reporting a problem, in the browser
    bool showLog = false;        // open the folder with the log file picked out
    bool wander = false;         // start ambient mode: the program travels by itself
    bool saveVideo = false;      // save a video of this size, speed, length and smoothing
    int videoWidth = 0, videoHeight = 0, videoRate = 0, videoSamples = 1;
    double videoSeconds = 0.0;
    std::string openUrl;        // a notes page's web link was clicked: open this address in the browser
    std::string show;           // a "Show me" link was clicked: what follows "show:" in its target
    std::string savePalette;    // save the scene's own colours as a palette of this name
    std::string removePalette;  // delete the saved palette of this name
    // The pointer is on a panel, or a control, menu or text box is in use: the panels should stay.
    bool engaged = false;
};

// The floating panels, drawn with Dear ImGui. This is the only file that draws interface; modules
// describe their settings as data (kit/Params.h) and never see it.
class Ui {
public:
    Ui() = default;
    Ui(const Ui&) = delete;
    Ui& operator=(const Ui&) = delete;
    ~Ui();

    // `automated`: the app was started by a script (--background), with the mouse faked by messages.
    bool create(uc::Window& window, uc::Gpu& gpu, bool automated);

    // One frame: beginFrame, build, endFrame, in that order, every pass of the app's loop. draw may then
    // be called any number of times (or not at all) until the next beginFrame.
    void beginFrame();
    UiActions build(const UiModel& model);
    // Lines and marks over the picture, under the panels. Call it after build and before endFrame, once
    // the frame's view is settled, so the lines sit exactly on the picture they belong to.
    void overlay(const UiOverlay& overlay);
    // The monitor's scaling (1 at 100%), for sizes the shell measures in pixels itself.
    float scale() const { return scale_; }
    void endFrame();
    // Draws the panels built last over `target`, which must be the size of the window's picture.
    // (Nothing, once the graphics driver has given out.)
    void draw(ID3D11RenderTargetView* target);
    // Dear ImGui's Direct3D code makes a texture (the letters', in the first frame drawn) without
    // looking at whether the graphics made it, and when it is done with one releases what it
    // holds without looking either. On a driver that gave out before the first frame was shown
    // (a picture too heavy for the graphics) the program ended by crashing, where it should have
    // started itself again. This takes out of the library's hands every texture it holds no
    // picture for, and says how many there were. (For the library's context in use; a few bytes
    // are left unfreed for each, in a program that is about to end.)
    static int disownUnmadeTextures();

    // As of the last frame: the mouse is over a panel (so it is not the picture's), and the keyboard is
    // being typed into a text box (so keys are not shortcuts).
    bool wantsMouse() const;
    bool wantsText() const;

    // As of the last frame: the pointer is on the small picture in the corner, which stays put (and takes
    // clicks) whatever the panels are doing.
    bool overCompanion() const { return overCompanion_; }
    // How big the small picture is in a window of this size.
    void companionSize(int width, int height, int& companionWidth, int& companionHeight) const;

    bool helpOpen() const { return helpOpen_; }
    void setHelpOpen(bool open) { helpOpen_ = open; }

    // The short note beside the picture, and the page reader.
    bool noteShown() const { return noteShown_; }
    void setNoteShown(bool shown) { noteShown_ = shown; }
    bool readerOpen() const { return readerOpen_; }
    // Opens the reader at a page (the contents, if there is no such page), remembering the page it was on.
    void openReader(const std::string& page);
    void closeReader() { readerOpen_ = false; }

    // The card for choosing a poster's size.
    bool posterOpen() const { return posterOpen_; }
    void setPosterOpen(bool open) {
        posterOpen_ = open;
        if (open) editorOpen_ = videoOpen_ = false;  // they share a place
    }
    // The card for changing the palette's colours (the gradient editor).
    bool editorOpen() const { return editorOpen_; }
    void setEditorOpen(bool open) {
        if (open && !editorOpen_) editorFresh_ = true;
        editorOpen_ = open;
        if (open) posterOpen_ = videoOpen_ = false;
    }
    // The card for saving a video.
    bool videoOpen() const { return videoOpen_; }
    void setVideoOpen(bool open) {
        videoOpen_ = open;
        if (open) posterOpen_ = editorOpen_ = false;  // the three share a place
    }
    // The smoothing chosen for saved pictures: each pixel the average of this many points a side.
    int smoothing() const { return smoothing_; }
    // As of the last frame: the pointer is on the line about a picture being saved.
    bool overSaving() const { return overSaving_; }
    // As of the last frame: a drop-down list or a menu is open. closeLists shuts it (between beginFrame
    // and build).
    bool listOpen() const { return listOpen_; }
    void closeLists();

private:
    void applyTheme(float scale);
    void loadFonts();
    void panelBackground(const UiModel& model, bool onTop);
    bool beginPanel(const char* name, const UiModel& model, int extraFlags = 0, bool onTop = false);
    void heading(const char* text);
    void explain(const std::string& text);
    void explorePanel(const UiModel& model, UiActions& actions, float top, float bottom);
    void settings(const UiModel& model, UiActions& actions);
    void colours(const UiModel& model, UiActions& actions);
    void paletteStrip(const uc::Palette& palette, float x, float y, float width, float height);
    void bookmarksPanel(const UiModel& model, UiActions& actions, float top, float bottom);
    void bookmarkGrid(const UiModel& model, BookmarkStore& store, UiActions& actions);
    void pointTools(const UiModel& model, UiActions& actions);
    void readout(const UiModel& model);
    void companionPanel(const UiModel& model, UiActions& actions);
    void statusPanel(const UiModel& model, UiActions& actions);
    void wanderLayer(const UiModel& model);
    void helpPanel(const UiModel& model, UiActions& actions);
    void posterPanel(const UiModel& model, UiActions& actions);
    void videoPanel(const UiModel& model, UiActions& actions);
    void gradientPanel(const UiModel& model, UiActions& actions);
    void savingPanel(const UiModel& model, UiActions& actions);
    void notePanel(const UiModel& model, UiActions& actions);
    void readerPanel(const UiModel& model, UiActions& actions, float top, float bottom);
    void noteSpans(const std::vector<uc::NoteSpan>& spans, float indent, UiActions& actions);
    void followLink(const std::string& target, UiActions& actions);
    ID3D11ShaderResourceView* thumbnailOf(const BookmarkStore& store, const Bookmark& bookmark);

    uc::Gpu* gpu_ = nullptr;
    uc::Window* window_ = nullptr;
    bool created_ = false;
    bool unmade_ = false;  // the library was left holding a texture the graphics did not make: nothing more is drawn
    bool automated_ = false;
    float scale_ = 1.0f;  // the monitor's scaling: 1 at 100%, 1.5 at 150%
    ImFont* body_ = nullptr;
    ImFont* strong_ = nullptr;
    ImFont* emphasis_ = nullptr;
    bool helpOpen_ = false;
    float statusHeight_ = 0.0f;  // the status panel's height last frame, so the others stop above it
    float companionTop_ = 0.0f;  // the top of the corner picture's panel this frame, or 0 if there is none
    bool overCompanion_ = false;
    bool layered_ = false;  // the layer behind the panels is split in two this frame: overlay under, glass over

    // The notes.
    bool noteShown_ = true;
    bool readerOpen_ = false;
    std::string readerPage_;
    std::vector<std::string> readerBack_;  // the pages come from, latest last
    bool readerToTop_ = false;             // a page was just opened: show it from its top
    const NotesLibrary* readerNotes_ = nullptr;
    int links_ = 0;  // links drawn so far this frame, so each has a name of its own

    // The gradient editor.
    bool editorOpen_ = false;
    bool editorFresh_ = false;                  // just opened: take the colours on screen as where it began
    std::vector<uc::Palette::Stop> editStops_;  // the stops in the order they were made, so one being dragged stays in hand
    int editSelected_ = 0;                      // which of them the colour picker is on
    int editTake_ = 0;                          // goes up each time the stops are taken afresh: what the mouse held is let go
    float editGrab_ = 0.0f;                     // where on the marker being dragged the pointer took hold, from its middle
    uc::ColourSettings editBefore_;             // the palette as it was when the editor took it up
    char editName_[256] = {};                   // (a tidied name is 60 characters at most, of up to 4 bytes each)

    // Saving a picture.
    bool posterOpen_ = false;
    int posterSize_ = 4;  // which of posterSizes(), or one past the end for a size typed in
    bool posterUpright_ = false;
    int posterCustom_[2] = {6000, 4000};
    int smoothing_ = 3;

    // Saving a video.
    bool videoOpen_ = false;
    int videoSize_ = 1;       // which of videoSizes()
    int videoRate_ = 60;      // frames a second
    int videoSmoothing_ = 2;  // points a side for each pixel
    int videoSeconds_ = 0;    // its length
    int videoSuggested_ = 0;  // the length last suggested for it: when that changes, the length follows
    bool overSaving_ = false;
    bool listOpen_ = false;

    // Thumbnails as textures, by the path of the PNG. Forgotten when their store changes.
    std::map<std::wstring, uc::Texture> thumbnails_;
    int mineVersion_ = -1, placesVersion_ = -1;
    const BookmarkStore* placesShown_ = nullptr;
    // Each palette as a short row of colours, for drawing its strip.
    std::map<std::string, uc::Texture> strips_;  // each palette as a one-pixel-high picture

    // The bookmark whose right-click menu is open.
    std::string menuId_;
    char renameText_[200] = {};
    bool confirmingDelete_ = false;
};
