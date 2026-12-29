#pragma once
#include "core/Gpu.h"
#include "core/Shaders.h"
#include "kit/Orbit.h"
#include "kit/Params.h"
#include "kit/Scene.h"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace uc {

struct ModuleInfo {
    std::string id;       // permanent name, written into saved scenes: "mandelbrot"
    std::string title;    // shown in the module picker: "Mandelbrot set"
    std::string summary;  // one line under the title
};

// What a module draws with.
struct RenderContext {
    Gpu& gpu;
    ShaderLibrary& shaders;
};

// One picture to draw.
struct Frame {
    ID3D11RenderTargetView* target = nullptr;  // where the finished picture goes
    int width = 0;                             // its size in pixels
    int height = 0;
    // The view is in motion: draw something quickly, even if rough. A sharp picture is asked for once it stops.
    bool moving = false;
    // ...but slowly and by itself (ambient mode), with nobody steering: a moving picture may take a few
    // times as long as it otherwise would, and be the sharper for it.
    bool unhurried = false;
    // Roughly how long this call may keep the graphics card busy before handing back, in seconds.
    double budgetSeconds = 0.008;
    // How far the colours have travelled by themselves (palette cycling), in loops of the palette. It is
    // added to the scene's own colour offset. The shell moves it on; a still picture leaves it at 0.
    double colourPhase = 0.0;
    // Which of the module's pictures this is. A module keeps each one's progress apart, so that two
    // pictures drawn turn and turn about (the window's, and a small one in its corner) do not make each
    // other start again. 0 is the main picture, 1 the small one, 2 a picture being saved to a file.
    int surface = 0;
    static constexpr int kExportSurface = 2;
    static constexpr int kSurfaces = 3;
    // Nobody is watching this picture being made (it is going to a file): skip the rough picture that
    // would otherwise be drawn first, and go straight to the sharp one.
    bool sharpOnly = false;
    // The shell is going to draw the module's traces (Module::traces) over this picture: the
    // window's own picture, when it is steered by hand. Not a thumbnail of it, nor ambient mode.
    bool underTraces = false;
    // The part of the whole picture this frame is, when the picture is being made in tiles. A module
    // whose view is a plane can ignore it (each tile is handed its own view); one whose view is an
    // orbit keeps the scene's view and draws this part of what it shows (kit/Orbit.h does the sums).
    Crop crop;
};

// What the three numbers of a scene's view mean to a module, and so what the mouse does to them.
enum class ViewKind {
    Plane,  // a flat picture: the middle of what is shown, and how tall that is. Dragging slides it.
    Orbit,  // a thing in space, circled: see kit/Orbit.h. Dragging turns it.
};

// Facts about the picture for the panel, in the module's own words: a few lines, and optionally a small
// graph. All empty: nothing to say.
struct Readout {
    std::vector<std::string> lines;
    std::vector<float> graph;  // left to right, oldest first
    std::string graphCaption;  // a few words under it
};

// A point of the picture the user has picked out: the one under the pointer, or one held by a click.
struct Probe {
    double x = 0.0;
    double y = 0.0;
    bool held = false;  // fixed where it was clicked, not following the pointer
};

// Something in a flat picture that can be taken hold of, for Module::handles.
struct Handle {
    double x = 0.0, y = 0.0;  // where it is, in the picture's own coordinates
    bool other = false;       // one of a second sort, drawn differently (a magnet that pushes)
    bool minor = false;       // a lesser one, drawn smaller (a corner that reshapes what another moves whole)
    float size = 1.0f;        // how large it is drawn against the ordinary (a magnet made stronger)
};

// Things a module shows moving over a flat picture, for Module::traces: lines through where
// something has been, and dots, each in a colour of its own. In the picture's own coordinates.
struct Trace {
    std::vector<Point2D> points;  // joined in order, the oldest first
    float red = 1.0f, green = 1.0f, blue = 1.0f;
    float strength = 1.0f;  // 1: plain. Less: fainter (a thing that is fading away)
    bool fades = true;      // the old end is drawn fainter than the new. Not so: one weight
    bool head = false;      // the last point is where the thing is now, and is drawn as a disc
};
struct Spot {
    double x = 0.0, y = 0.0;
    float red = 1.0f, green = 1.0f, blue = 1.0f;
    bool hollow = false;  // a ring, not a dot: a place still waiting for its colour
};
struct Traces {
    std::vector<Trace> lines;
    std::vector<Spot> spots;
};

// A stroke of the mouse across a picture that is being drawn on, for Module::stroke: from where
// the pointer was to where it is now, in the picture's own coordinates.
struct Stroke {
    double fromX = 0.0, fromY = 0.0;
    double toX = 0.0, toY = 0.0;
    bool rubbing = false;  // with the right button: rubbing out
    bool begins = false;   // the first of a run: the button has just gone down, and from is to
};

// Where a picture was clicked, for Module::clicked.
struct Click {
    double x = 0.0;       // from -1 at the picture's left edge to 1 at its right
    double y = 0.0;       // from -1 at its bottom edge to 1 at its top
    double aspect = 1.0;  // the picture's width over its height
};

// A second picture that goes with the main one for the probed point, shown small in a corner: for the
// Mandelbrot set, the Julia set of the point under the pointer.
struct Companion {
    Scene scene;        // what to draw there. Swapping makes this the main scene.
    std::string title;  // a few words to caption it
    // The probe to start with if this scene becomes the main one (after a swap): the Mandelbrot set
    // comes back with the point its Julia set came from still held.
    bool hasProbe = false;
    Probe probe;
};

// Lines and marks a module wants drawn over its picture, in the picture's own coordinates: the path a
// point takes, say.
struct Overlay {
    std::vector<Point2D> path;   // joined in order, from its first point, which is drawn boldest
    std::vector<Point2D> dots;   // each a small dot, joined to nothing
    std::vector<Point2D> marks;  // each ringed
    // The path is a curve (a swinging bob's), not a string of separate places: its points are only
    // where it was sampled, and are not marked.
    bool curve = false;
};

// What a module offers for a probed point, in words for the panel. Empty text: not offered.
struct ProbeTools {
    std::string companion;  // the tick box that shows the companion: "Julia set of the point"
    std::string overlay;    // the tick box that shows the overlay: "Path of the point"
    // The scene is one that is about the overlay (a game being played slowly, say): it is shown
    // without waiting for the box to be ticked.
    bool overlayNow = false;
    // The picture's points are places, not complex numbers: one is written "(0.25, 0.5)" and not "0.25 + 0.5i".
    bool plainPlaces = false;
};

// What a call to Module::render achieved.
enum class Drawn {
    Finished,    // the picture is as sharp as it gets
    Unfinished,  // a whole picture was drawn, but it can be sharper: call again with the same scene
    Failed,      // nothing usable was drawn: a shader did not compile, the graphics device was lost, or it ran out of memory
};

// One kind of fractal. Each folder in src/modules holds one Module and registers it (see
// src/modules/_template). A module may use Kit and Core and nothing else.
class Module {
public:
    virtual ~Module() = default;
    virtual const ModuleInfo& info() const = 0;

    // The scene the module opens with.
    virtual Scene defaultScene() const = 0;

    // The module's settings, described as data. The shell builds its controls from this list, in this
    // order; their values are in Scene::params.
    virtual const std::vector<ParamSpec>& params() const {
        static const std::vector<ParamSpec> none;
        return none;
    }

    // Draws the scene into the frame's target. While the answer is Unfinished, call again with the same
    // scene and it carries on from where it stopped; an unfinished picture is still a whole one and can
    // be shown meanwhile. After Failed the target holds nothing worth showing.
    virtual Drawn render(RenderContext& context, const Scene& scene, const Frame& frame) = 0;

    // The shortest view (in the scene's units) that still draws correctly in a picture this many pixels
    // tall, with the scene's settings; below it the arithmetic runs out of digits. 0 means no limit.
    virtual double shortestView(RenderContext& context, const Scene& scene, int pictureHeight) const {
        (void)context, (void)scene, (void)pictureHeight;
        return 0.0;
    }

    // Puts a scene's settings in order: after one was changed, or when the scene came from a file. The
    // usual meaning is "every declared setting present and within its range"; a module adds to it when
    // some of its settings do not go together.
    virtual void tidy(Scene& scene) const;

    // Where the picture starts for a scene with these settings: the view Home returns to, and (unless
    // firstView says otherwise) the one shown when a setting changes the picture into a different one.
    virtual View2D openingView(const Scene& scene) const {
        (void)scene;
        return defaultScene().view;
    }

    // What the scene's view means: see ViewKind. A module that can show either kind of picture goes by
    // the scene's settings, and marks the setting that chooses between them `resetsView`.
    virtual ViewKind viewKind(const Scene& scene) const {
        (void)scene;
        return ViewKind::Plane;
    }

    // The view a picture is first shown at, when a setting or a button has just made the scene a
    // different picture. Usually the opening view; a module that remembers where a picture was left
    // (a map, while something made from it was looked at) says so here.
    virtual View2D firstView(const Scene& scene) const { return openingView(scene); }

    // For pictures that move by themselves. Carries the scene's own clock forward by `seconds` (in
    // whatever setting the module keeps it) and brings the module's working state up to it. True if the
    // picture has changed, so it should be drawn again. The shell calls this once a frame for the scene
    // on screen, and never for a picture going to a file: that is drawn as the scene stands.
    virtual bool animate(Scene& scene, double seconds) {
        (void)scene, (void)seconds;
        return false;
    }

    // For pictures that move by themselves: the scene as it will be `seconds` from now, for the frames
    // of a video. Only the scene is changed (its own clock, in whatever setting the module keeps it):
    // nothing of the module's working state, which is the window's. The view is left as it is.
    virtual void later(Scene& scene, double seconds) const { (void)scene, (void)seconds; }

    // One of the module's buttons (a ParamSpec of Kind::Button) was pressed: change the scene to do what
    // the button is for.
    virtual void pressed(Scene& scene, const std::string& button) const { (void)scene, (void)button; }
    // The same, for a button that is about the point picked out in the picture: the shell calls this
    // one, with that point. A module that has no such button leaves it alone.
    virtual void pressedAt(Scene& scene, const std::string& button, const Probe& probe) const {
        (void)probe;
        pressed(scene, button);
    }

    // ---- Optional: things in the picture that can be taken hold of ----
    // Places in a flat picture, in its own coordinates, where there is something the user can take
    // hold of and drag about (the magnets under the pendulum). The shell draws a disc at each,
    // follows the mouse and tells the module what was done to which, by its place in this list. The
    // module changes the scene; the shell tidies it and draws the picture again, roughly while the
    // dragging goes on. Not for a thing in space.
    virtual std::vector<Handle> handles(const Scene& scene) const {
        (void)scene;
        return {};
    }
    // One was dragged: (x, y) is where it has been taken to.
    virtual void handleMoved(Scene& scene, int which, double x, double y) const { (void)scene, (void)which, (void)x, (void)y; }
    // One was clicked without being dragged. True if that changed the scene.
    virtual bool handleClicked(Scene& scene, int which) const {
        (void)scene, (void)which;
        return false;
    }
    // The wheel was rolled over one that was not being held: `notches` forward (above 0) or back,
    // and `turning` if Shift was down, which asks for the thing to be turned where plain rolling
    // makes it larger or smaller (forward: larger, or anticlockwise; a thing with no size to
    // change may turn finely without Shift and coarsely with). True if the wheel is the
    // thing's, whether or not it could go any further; false leaves the wheel to the view, which
    // it zooms as it does anywhere else.
    virtual bool handleRolled(Scene& scene, int which, double notches, bool turning) const {
        (void)scene, (void)which, (void)notches, (void)turning;
        return false;
    }
    // One was right-clicked, which is how a thing is taken away. True if that changed the scene.
    virtual bool handleRemoved(Scene& scene, int which) const {
        (void)scene, (void)which;
        return false;
    }

    // ---- Optional: things that move over the picture ----
    // Lines and dots to draw over a flat picture this frame, whatever the point tools are doing:
    // pendulums swinging over the magnets, each with its trail. The shell draws them; the module
    // moves them on in animate. They are not part of the picture, and a saved picture has none.
    virtual void traces(const Scene& scene, Traces& out) const {
        (void)scene;
        out = Traces{};
    }

    // ---- Optional: a picture that is drawn on with the mouse ----
    // How broad the brush is (its radius, in the picture's own units) when dragging on the scene's
    // picture draws on it; 0 when dragging moves the view, as it does for most modules and scenes.
    // While it is not 0 the shell shows the brush as a ring at the pointer, hands every drag on
    // the picture to `stroke` (the left button draws, the right rubs out), and leaves the view to
    // the wheel and the arrow keys. Flat pictures only.
    virtual double brush(const Scene& scene) const {
        (void)scene;
        return 0.0;
    }
    // The mouse has gone from one place to another with a button down. What is drawn belongs to
    // the module (a world on the card, say), not usually to the scene; the shell draws the picture
    // again afterwards.
    virtual void stroke(Scene& scene, const Stroke& stroke) { (void)scene, (void)stroke; }

    // The picture itself was clicked (pressed and let go without being dragged), for a module to which
    // that means something: change the scene to do it and answer true, or leave the scene alone and
    // answer false. The shell treats a true answer as it does a button: if the scene is now another
    // picture (samePicture), that picture starts at firstView. Not for a module that has point tools
    // (probeTools), where a click holds the point.
    virtual bool clicked(Scene& scene, const Click& click) const {
        (void)scene, (void)click;
        return false;
    }

    // The module's pictures are as smooth as they can be made already (each pixel is a count of what
    // fell in it, say, not one sample of something): a saved picture is not drawn larger and averaged.
    virtual bool smoothsItself() const { return false; }

    // The colours come in bands that the Smoothness setting blends (a count of steps for every pixel).
    // A module whose colours have no bands says no, and the setting is not offered.
    virtual bool coloursInBands() const { return true; }

    // The picture is a number for every pixel that can be read as a height, and so can be lit
    // from one side (ColourSettings::relief): a module that hands its picture to FieldCanvas,
    // which does the lighting, says yes. The shell then offers the light.
    virtual bool canBeLit() const { return false; }

    // In ambient mode the colours drift slowly round the palette. A module whose colours mean
    // something where they are (the sea is the palette's blue end) says no, and they are left alone.
    virtual bool coloursDrift(const Scene& scene) const {
        (void)scene;
        return true;
    }

    // Whether the scene shows anything left to itself. A world that is empty until the user draws
    // on it says no, and ambient mode, where nobody draws, does not stop there.
    virtual bool showsByItself(const Scene& scene) const {
        (void)scene;
        return true;
    }

    // For a thing in space (viewKind is Orbit): how far the view may be turned by itself, in degrees
    // to either side. 0 means all the way round, which is the usual thing: ambient mode circles it
    // slowly and a video goes once round it. A module whose camera can be close in front of a
    // surface, with nothing to see from behind, gives a few degrees: the view is then swung gently
    // to and fro instead.
    virtual double ambientSwing(const Scene& scene) const {
        (void)scene;
        return 0.0;
    }

    // Which notes page is about the picture as it stands: the page's id (see kit/Notes.h). A module
    // with several formulas names the page of the one in use. No such page: no note is shown.
    virtual std::string note(const Scene& scene) const {
        (void)scene;
        return info().id;
    }

    // Why this PC cannot draw the module's pictures at all, in words fit to show the user, or
    // nothing if it can. Asked once, at the start. A module that only loses speed on lesser
    // graphics carries on and answers `onProcessor`: this is for one with no way round.
    virtual std::string cannotDraw(RenderContext& context) const {
        (void)context;
        return {};
    }
    // Whether the picture last drawn for this `Frame::surface` was worked out on the processor
    // because the graphics cannot do its sums (see FieldJob::onProcessor). The shell tells the
    // user, and that it will be slower: of the window's picture, the small one in the corner
    // while that is shown, and a picture while it is being saved.
    virtual bool onProcessor(int surface) const {
        (void)surface;
        return false;
    }

    // What there is to say about the picture as it stands (see Readout).
    virtual Readout readout(const Scene& scene) const {
        (void)scene;
        return {};
    }

    // Whether two scenes are views of the same picture, so that the view can glide from one to the other
    // (another formula is a different picture; a different iteration limit is not). The usual meaning:
    // every setting that shapes the picture is the same. A module narrows it when some of its settings
    // do nothing at the moment (a Julia set's point while the map is showing).
    virtual bool samePicture(const Scene& a, const Scene& b) const;

    // ---- Optional: for modules with something to show about a single point ----
    virtual ProbeTools probeTools(const Scene& scene) const {
        (void)scene;
        return {};
    }
    // The picture that goes with this scene for the probed point. False if there is none.
    virtual bool companion(const Scene& scene, const Probe& probe, Companion& out) const {
        (void)scene, (void)probe, (void)out;
        return false;
    }
    // What to draw over the picture for the probed point. Leaves `out` empty if there is nothing.
    virtual void overlay(const Scene& scene, const Probe& probe, Overlay& out) const { (void)scene, (void)probe, (void)out; }

    // The value a setting actually has in this scene. It differs from the scene's own number when that
    // number means "choose for me" (an iteration limit of 0, say).
    virtual double effective(const Scene& scene, const std::string& setting) const { return scene.param(setting, 0.0); }

    // ---- Optional: for modules whose picture is a field of numbers that is then coloured ----
    // The field's value at one point of the plane, worked out on the processor. False if not offered.
    virtual bool evaluate(const Scene& scene, double x, double y, double& value) const {
        (void)scene, (void)x, (void)y, (void)value;
        return false;
    }
    // The whole field for a picture of this size, worked out on the graphics card: one number a pixel,
    // rows top to bottom. With a coarseness above 1 it is the rough field shown while the view moves: one
    // number worked out for each block of coarseness x coarseness pixels. False if not offered, or if it failed.
    virtual bool renderField(RenderContext& context, const Scene& scene, int width, int height, std::vector<float>& field,
                             int coarseness = 1) {
        (void)context, (void)scene, (void)width, (void)height, (void)field, (void)coarseness;
        return false;
    }
};

// Every module the app knows, in the order they were added.
class ModuleRegistry {
public:
    // Returns false, and drops the module, if its id is empty or already taken.
    bool add(std::unique_ptr<Module> module);
    Module* find(std::string_view id) const;  // null if there is none
    const std::vector<std::unique_ptr<Module>>& modules() const { return modules_; }

private:
    std::vector<std::unique_ptr<Module>> modules_;
};

// Adds every module in src/modules, except folders starting with "_". The body is generated by
// CMakeLists.txt from the folder names.
void registerAllModules(ModuleRegistry& registry);

}  // namespace uc
