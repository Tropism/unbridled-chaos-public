# Architecture

This describes how the program is put together.

## Layers

| Layer | Folder | Build target | Holds |
|---|---|---|---|
| Shell | `src/shell/` | `uc_shell` (a library) and `UnbridledChaos` (the program: `main.cpp` on top of it) | Start-up, the main loop with mouse and keyboard flying, the panels, bookmarks, drawing to a file without a window, saving pictures and videos, the notes |
| Modules | `src/modules/<name>/` | `uc_mod_<name>` | One fractal family each (twenty of them, and `_template` to copy) |
| Kit | `src/kit/` | `uc_kit` | What every module shares: `Module` and the registry, `Scene`, `ParamSpec`, `View2D`, `ViewAnimator` and `ViewHistory`, `Palette` and `ColourSettings`, `FieldCanvas` |
| Core | `src/core/` | `uc_core` | Window and input, Direct3D (`Gpu`), shaders with live reload, PNG files, JSON, paths, logging, command line |

Third-party code sits in `third_party/` (`uc_imgui`, and the doctest header for tests). Only the shell
links Dear ImGui: Kit, Core and the modules cannot include it.

## The layer rule

A layer may use the layers below it. A module may use Kit and Core, never another module or the shell.

How the build enforces it:

- A layer's public headers are in `src/<layer>/include/<layer>/`. They are included by layer name:
  `#include "core/Window.h"`.
- Each build target is given only the include folders of the layers below it. Core cannot see
  `kit/...`; a module cannot see `shell/...` or another module's folder. The include fails to compile.
- A relative `../` include would get round that, so those are banned in both the `"quoted"` and
  `<angled>` forms. The `layering` test (`tools/check_layers.cmake`) fails if it finds one in any file
  under `src/`.

What the build does not catch: every module is linked into the one program, so a module that declares
another module's function by hand, without including anything, will still link. Nothing automatic stops
that. Two habits keep it from happening:

- Everything in a module except its `register_<name>` function goes in an anonymous namespace, or in
  `uc::modules::<name>` when several of the module's own files share it.
- Reviews look for it.

Tests are the one exception: `tests/test_modules.cpp` declares `register_template` by hand, because the
template is deliberately left out of the generated list.

## How modules are found

- CMake looks at the folders in `src/modules/`. Each becomes a static library, `uc_mod_<name>`.
- A module has one entry point: `void uc::modules::register_<name>(uc::ModuleRegistry&)`.
- CMake writes `build/generated/RegisterModules.cpp`, which calls each module's entry point from
  `uc::registerAllModules`. Writing the list out as code means the linker cannot quietly drop a module.
- A folder starting with `_` (the template) is compiled, and tests may call its entry point directly,
  but it is not in the generated list, so it is not in the app.

## Scenes

A `Scene` is everything needed to draw one picture: the module's id, the view (centre and height), the
settings by name, and the colours (`ColourSettings`: palette, offset, stretch, smoothness, cycling
speed, and, when the colours are the user's own, the palette's stops themselves, so that the scene
needs nothing but itself to be drawn again). It is saved as a few lines of JSON, read and written by our own small `Json` (numbers come back
exactly as written). Members a reader does not know are ignored, which is how a bookmark file is a scene
file with a `"name"` added. The shell owns the scene; a module is handed it each frame and keeps nothing
between frames that the scene does not determine.

## Settings

A module declares its settings as data: `Module::params()` returns a list of `ParamSpec` (id, label, a
line of help, kind, range, starting value, whether the slider is logarithmic, whether 0 means
"automatic"). The shell builds a control for each and writes the value into the scene. A module contains
no interface code. `Module::effective` says what value is really in use, which is what the slider shows
while a setting is automatic. A saved picture or video is made with every automatic setting held at
what the window was using (`withChoicesFixed`), except one marked `ParamSpec::suitsPicture`: its
choice goes by the picture's size, so a poster chooses again (the forgeries' Layers).

A setting's kind is a number, a whole number, a tick box, a choice from a named list, or a button. A
button has no value in the scene: when it is pressed the shell calls `Module::pressed(scene, id)`, and
the module changes the scene to do what the button is for ("Launch from one place" sets the points'
age back to nothing and picks a new starting place). More things a `ParamSpec` can say:

- `hidden`: kept in the scene but given no control, because something else works it (a Julia set's
  on/off is worked by swapping pictures).
- `showWith`: shown only while another setting has a certain value (the power only for Multibrot).
- `resetsView`: changing it gives a different picture altogether (the formula), so the shell jumps to
  `Module::openingView(scene)` and starts the Backspace history afresh.
- `aboutView`: it records a view (where a Julia set's map was left), not something that shapes the
  picture. It goes back to its start when a `resetsView` setting changes.

`Module::samePicture(a, b)` says whether two scenes are views of one picture, which is what decides
between gliding to a bookmark and jumping to it. The usual meaning is "every setting that shapes the
picture is equal"; the Mandelbrot family narrows it to what its formula actually uses.

`Module::tidy(scene)` puts a scene's settings in order: every declared setting present and in range,
plus whatever the module adds (Newton has no Julia sets). The shell calls it on every scene that comes
from a file and after every change. A module still never trusts the numbers it is given: it brings them
into range again when it draws.

## Two kinds of view

A scene's view is three numbers (`View2D`). What they mean is the module's to say, with
`Module::viewKind(scene)`:

- `Plane` (the usual): the middle of a flat picture and how tall the part shown is. Dragging slides it
  and the wheel zooms at the pointer.
- `Orbit`: a thing in space that the camera circles. `x` is how far round the camera has gone and `y`
  how far up it has tilted, both in degrees; `height` is still how tall the region seen is, at the
  thing's middle. Dragging turns it and the wheel goes closer. `kit/Orbit.h` turns such a view into a
  lens (`orbitLens`) for a shader, and `orbitProject` does the same sums on the processor for tests.

Keeping one `View2D` for both is what lets gliding, Backspace, bookmarks, scene files and "fit the
picture's shape" work on an orbit view without knowing it is one. The shell branches in four places
only: what a drag, the wheel and the arrow keys do; the limits (a multiple of the opening view either
way, not a number of digits); never tipping past upright; and gliding the short way round
(`nearestTurn`).

## Pictures that move

`Module::animate(scene, seconds)` is called once a frame for the scene on screen. The module carries
its own clock forward (the attractors keep it in a hidden setting, `age`, counted in time steps) and
says whether the picture changed, in which case the shell draws again. It may also move the scene's
view (the attractors turn slowly); the shell passes that on to `ViewAnimator`, and tells `ViewHistory`
with `drifts` so that a view turning by itself still counts as resting and Backspace steps back a view,
not back along the turning.

`Module::readout(scene)` gives the panel a few lines of text and optionally a graph, in the module's own
words (the distance between two points, and its history).

A picture going to a file is never animated: it is drawn from the scene as it stands. A module with
state that moves keeps a separate copy for `Frame::kExportSurface`, taken when the first piece of the
picture is asked for, so that a poster's tiles are all of one instant.

## The probed point

Some things a module can show are about one point of the picture. The shell keeps that point, the
`Probe`: under the pointer, or held where the user clicked. The module is asked two questions about it
and answers with data, so it needs no input or drawing code:

- `companion(scene, probe)`: a second scene to show small in the corner, with a title. For the map it
  is the point's Julia set; for a Julia set it is the map, with a probe of its own to mark. Swapping
  makes the companion's scene the main one.
- `overlay(scene, probe)`: points and lines in the picture's own coordinates. For the Mandelbrot family
  it is the path the point takes. The shell turns them into pixels and clips them (`clipSegment`).

`probeTools(scene)` gives the words for the two tick boxes, or nothing where a tool is not offered.
It can also say that the overlay is to be shown now, ticked or not (`overlayNow`: the chaos game
while it is being played slowly), and that the picture's points are plain places and not complex
numbers (`plainPlaces`). An overlay has lines (`path`), loose dots (`dots`) and rings (`marks`): the
chaos game's is one point's jumps, the latest joined, the earlier ones dots, the corners ringed.
A path that is a curve and not a list of jumps says so (`Overlay::curve`: the magnets' bob), and
its points are then drawn without dots. A button that needs to know the probed point is answered
through `pressedAt(scene, button, probe)`, which by default is `pressed(scene, button)`: the
magnets' "Let it go" starts its bob at the held point.

The small picture is drawn by the same `render` as the main one. `Frame::surface` says which of the two
it is, and a module keeps each one's progress apart (the Mandelbrot family has a `FieldCanvas` for
each), so drawing them turn and turn about does not make either start again.

## How a picture is drawn

Every module answers one request: `render(context, scene, frame)`, "draw this scene into this target".
It answers `Finished`, `Unfinished` (a whole picture that could still be sharper, so the caller asks
again) or `Failed` (a shader that does not compile, a lost graphics device, no memory). The window,
drawing to a file and the tests all use that one request. Drawing to a file exits with an error and
writes no picture after `Failed` or while any shader is broken, so a bad picture is never saved as good.

Escape-time fractals draw in two steps, both run by `FieldCanvas` in Kit:

1. **The field.** The module's shader works out one number per pixel (for the Mandelbrot set, the
   smoothed count of steps to escape; below 0 means "inside") into a hidden image.
2. **The colour.** A second pass looks each number up in the palette, as the scene's `ColourSettings`
   say: which palette, slid along by the offset (plus `Frame::colourPhase`, how far cycling has carried
   it), spread by the stretch, and blended or banded by the smoothness. A change of colour repeats only
   this step, so it is instant at any depth. The same pass lights the picture from one side when
   `ColourSettings::relief` is above 0 (`field_colour.hlsl`): how far along the palette a pixel is
   stands for its height, the slope comes from its four neighbours in the field, measured against
   the whole picture's height (`Frame::crop` says what part of it a poster's tile is, so tiles and
   pictures drawn larger to be averaged are lit alike), and a slope is brightened or darkened by
   how much of the light it catches compared with flat ground. A module whose picture goes through
   `FieldCanvas` answers `Module::canBeLit`, and the shell then offers the light (a tick box, three
   sliders, and L held to carry the light with the pointer). Carrying the light redraws only this
   pass.

A field can also sort its points into groups as well as counting steps (Newton: which root a point
reaches). Its value is then `group * FieldJob::colourGroupSize + count`, and the colour pass starts
each group `colourGroupShift` further round the palette.

`FieldCanvas` also takes care of:

- **Precision.** Each field shader is compiled twice, in single and double precision
  (`kit/shaders/field_view.hlsli` gives it `real` and `fieldPoint`). Double takes over when a pixel is
  smaller than single precision can tell apart. Below the smallest pixel double can tell apart, the
  module's `shortestView` stops the zoom (unless the module has another way: see "Deep zoom"). For a
  thing in space the shell has a closest view of its own (a fortieth of the opening one), used when the
  module's `shortestView` answers 0; a module that answers gets what it says, whether that is less close,
  to keep the camera outside what it looks at (the forgeries), or far closer (the Mandelbulb).
- **Staying smooth.** While the view moves, the field is drawn rough (one number for every 2x2 up to
  16x16 pixels, whichever takes about 4 ms) and stretched. When it stops, the full picture is drawn piece
  by piece from the middle outwards, a few milliseconds per frame.
- **Never hanging the graphics card.** Work is cut into pieces sized by the iteration limit: at most
  100 million iterations in a piece, down to 32x32 pixels (so above 100,000 iterations a piece holds
  more: ten times as much at the limit of a million). A piece is one draw and cannot be interrupted;
  Windows treats a draw of 2 seconds as a hang. A draw takes at least as long as its slowest pixel,
  whatever its size: about half a second at a million iterations on a fast graphics card of 2024.
- **Keeping the card busy.** Pieces go to the card several at a time (a "lot"), and the card is waited
  for after each lot (`Gpu::finish`, a fence). One small piece alone leaves most of a modern card idle:
  how long it takes is set by how long one pixel's sums are, not by how many pixels there are. A lot is
  sized from the most work a second the card has been seen to do, to take about the time the caller
  allows, and never less than about 1.3 times what a piece takes by itself (measured by sending one
  alone every sixteen lots), since no lot can be quicker than that. At 20,000 iterations this made a
  picture twenty times quicker than one piece at a time. The speed is counted in pixels times the
  iteration limit, which pixels that leave early fall far short of; a lot sized on those that lands on
  the inside of the set is bounded by a cap on a lot's work (about 0.1 to 0.2 s on that card), and the
  next lot is sized by how long it took.
- **A rough picture for a heavy view at rest.** A view that arrives at rest with no rough picture, and
  turns out to need more than a second to sharpen, is given one first.
- **Never showing a stale picture.** A rough picture that runs out of time shows what it did not reach as
  black, not as part of an earlier view.

`ViewAnimator` (Kit) owns the motion: a zoom is always about an anchor point, which stays put on screen
while the height eases towards its target; gliding between two views uses the one point that both views
show in the same place. `ViewHistory` (Kit) keeps the views the picture has rested on, for Backspace.

## When the graphics lack something

The program is given to people whose PCs cannot be tried first, so what it needs beyond
DirectX 11 has a second way, or a plain refusal that leaves the rest working.

- **Which adapter.** `Gpu::create` (Core) tries the fastest adapter, then any other, then the
  one Windows works out on the processor, and remembers whether it had to fall back
  (`fellBack`) and, if nothing started, why in plain words (`failure`), which the shell shows in
  a message window.
- **Sums the graphics cannot do.** A module whose picture is a number per pixel hands
  `FieldCanvas` a function of a point (`FieldJob::onProcessor`) when its view needs double
  precision and the graphics have none. `ProcessorField` (Kit) then works the field out on up
  to eight threads, in passes of 16 by 16 blocks, 4 by 4 and single pixels, rows from the
  middle outwards, and the canvas sends each pass to the card to be coloured as usual. So a
  still view sharpens as on the card, and a moving one shows blocks: work begun for one frame
  is let run until its first pass has been shown before it is dropped for the view as it is
  by then, so the picture follows a pass behind. The Mandelbrot family's
  deep zoom goes this way too (`DeepPixel.h` is its shader in C++, reading the same path).
- **Graphics that are slow.** Windows stops a graphics driver that one lot of drawing keeps
  busy for two seconds, and the program loses its picture with it. A draw cannot be
  interrupted and takes at least as long as its slowest pixel, and the graphics built into a
  processor get through about a twentieth of what a fast card does in a second (though one
  pixel alone is no slower on them). So nothing is sent by what suits a fast card:
  - `Gpu::finish` times every wait (`lastWait`, `longestWait`; the log says the longest as
    the program closes), and `Gpu::goesASecond` and `secondsAGo` measure the adapter once, with
    a small loop of their own, the first time a picture needs to know. The measure has to
    hold while other programs use the same graphics (a draw then waits its turn): it goes on
    until fourfold the goes take fourfold the time twice running, and one copy of the
    program measures at a time.
  - `FieldCanvas` sends no lot, and cuts no piece, larger than the adapter can do in a quarter
    of a second by that measure. Where one pixel alone would take well over a second
    (`FieldCanvas::tooHeavy`: a million iterations of a high power, deep), the Mandelbrot
    family leaves the picture to the processor, by the routes above.
  - A picture that draws for itself with a heavy pixel shader (the Mandelbulb's and the
    forged landscapes' lines of sight) sends it with `Gpu::drawRectInBands`: bands of rows,
    each waited for and timed, never more than a sixteenth of the picture, and fewer rows
    where the heaviest row seen says so. The caller keeps that row's time beside its target.
  - `CountCanvas` does a go of a rule whose weight it does not yet know, or knows to be
    heavy, in strips of rows, each waited for and timed and sized by the last. A go in strips
    that is not done when a window's frame is up is carried on by the next frame, so the
    panels go on answering. The picture is the same to the last bit (a test builds it both
    ways).
  - `tools/sweep.ps1` opens every scene in a window on a named adapter, with `--time-frames`
    so that whole frames are timed too, and lists what stopped a driver or came within half
    of the two seconds. Nothing in the tests does this: they draw to files, on the fastest
    adapter. `UC_PRETEND=slow-graphics` makes an adapter out to be a hundred times slower by
    every time measured of it, which is how the tests reach the strips and the small lots.
- **Runs the graphics cannot follow.** The bifurcation diagram is no field: it keeps runs of a
  rule in double precision on the card. Without double precision it keeps them in memory and
  follows them on the processor (`advance`, which is `step.hlsl` and `points.hlsl` over
  again), a stretch of columns to each thread of a `Crew` (Kit: a few waiting threads that
  share out a loop), counts where they land into an array laid out like the card's count,
  and sends that to the card (`Gpu::write`), which colours it as it would its own.
- **Saying so.** A module says which of its pictures were worked out on the processor
  (`Module::onProcessor`, by `Frame::surface`). For the window's picture, or the small one in
  the corner, the shell adds a line to the panel for as long as that is so, and the first
  time each module goes that way in a run, a notice for twenty seconds; a picture being
  saved that goes that way gets a notice of its own. A notice waits for one already showing,
  and for ambient mode to end. The software adapter gets a notice at the start and a line
  that stays.
- **A module with no second way** answers `Module::cannotDraw` with the reason. The shell
  marks it in the list, shows the reason where the picture would be, and `--render` and
  `--video` say it and stop. No module answers it today: it is there for the next thing that
  truly cannot be done another way.
- **A driver that stops.** A Direct3D device that is lost cannot be mended in place without
  every module making everything again, so the shell saves the scene and starts the program
  afresh at it, once; a second loss within a minute ends with an explanation. (Dear ImGui's
  Direct3D code does not look at whether the graphics made what it asked for, and frees what
  it holds without looking: `Ui::draw` draws nothing on a driver that has stopped, and
  `Ui::disownUnmadeTextures` takes a texture that was never made out of its hands. Without
  that, a driver that stopped before the first frame was shown ended in a crash.)
- **Pretending.** `UC_PRETEND` makes `Gpu::create` report less than is there, so that all of
  the above is tested on a PC that lacks none of it. It is kept honest by `ShaderLibrary`,
  which is told what the graphics say they can do, asks each compiled shader what it
  requires (`D3DReflect`), and refuses one that needs double precision the graphics have
  not got, real or made out: a module that so much as asks for such a shader shows "A shader
  did not compile", and the test that draws every module that way fails.

## Deep zoom

Past about ten trillion times a double cannot say where a pixel is. Three things carry the Mandelbrot
set, its higher powers and the Julia sets of both on from there, to a view about 10^-297 high (pixels
of 10^-300).

- **Long numbers.** `BigFixed` (Kit) is a signed number with 32 bits before the point and 1,120 after
  (about 337 digits), with exact adding and a multiplication that can be told to keep fewer pieces.
  Nothing was downloaded for it.
- **A view that knows where it is.** `View2D` has an `origin` (a `BigPoint`): the view's true centre is
  `origin + (x, y)`. The origin is zero except in deep views, so everything that only knows `x` and `y`
  goes on working near the surface. `ViewAnimator` keeps `x` and `y` within 64 heights of the origin
  (it moves the origin, exactly), measures both ends of a glide from the deeper view's origin, and
  arrives at exactly the view it was given. `centreOf` gives the centre as doubles (for anything that
  can make do), `exactCentre` gives it whole, `offsetFromPixel` gives a pixel's place in the view's own
  frame. Two views are equal when they show the same place, however each is measured. A scene file
  writes a deep centre out in digits (`"deep": {"x": "...", "y": "..."}`) beside the plain `x` and `y`.
- **One path, and differences from it.** `src/modules/mandelbrot/DeepReference.*` follows one point's
  path with `BigFixed`, on a thread of its own (`PathWorker`), keeping only as many pieces as the depth
  needs plus room to zoom further. `deep.hlsl` then follows every pixel as its difference from that
  path, in doubles, reading the path from a table (`Gpu::createTable`, handed to `FieldCanvas` as
  `FieldJob::table`). Each picture (the window's, the corner's, one going to a file) keeps its own path
  and worker, and takes a copy of another's path when that will serve. When a pixel's z comes closer to 0 than its difference is large, or the path runs
  out, the pixel starts measuring again from the path's first step ("rebasing"), so one path serves
  the whole picture. The module hands `FieldCanvas` a view measured from the path's own point, which
  is a small number, so the canvas needs no long numbers.

The module chooses the deep method when a pixel is smaller than 1e-14 (a little before doubles give
out, so the two overlap where both are right), for the Mandelbrot and Multibrot formulas, as maps
and as Julia sets. A Julia set's path starts at the view's own point and not at 0, so it cannot be
the one to start measuring again from: a second path (that of 0 under the set's c, which is the
map's path for that c) follows it in the same table, and a pixel goes over to it the first time it
rebases. A Julia set's paths also need more digits than the pixel's size says wherever the picture
passes close to 0 on the way (nothing is added at each step to keep its pixels apart, and a step
from near 0 turns a difference of h into h^power): `leanBits` follows the difference between
neighbouring pixels along the path, the paths are made to serve the least it comes to, and
`shortestView` ends the zoom where that would fall below what a double holds. The step of a path that leaves is worked out in doubles where `BigFixed` has no room
for it (a power of 4 or more, or a Julia set's path begun far outside). While a path is being
worked out for a window, `FieldCanvas::showAgain` leaves the last picture up; a picture going to a
file (`Frame::sharpOnly`) and `renderField` wait for it. A path is reused for any view whose centre
is within 1e9 pixels of its point and whose pixels it has digits enough for; a longer one is worked
out when more iterations are asked for, and one with more digits a good while before it is needed.

The tests check the deep shader against sums done on the processor with every digit kept: round the
point i at depths from 1e-20 down to the bottom, and round a small copy of the set 34 digits down,
where every pixel starts measuring again many times. They also check it against the ordinary shader
where both work (a scene with a hidden `deep` setting of 1 is drawn by the deep method at any depth).
The two agree wherever the picture is steady. At about one point in two hundred of a busy deep
picture the true value changes by hundreds within a millionth of a pixel (a spike far thinner than
a pixel); no sum in sixteen digits can be held to a value there, and the tests pass those points over.

A glide between two views (`ViewAnimator::glideTo`) is worked out from the smaller view's end, so that
it runs exactly into a place however many times smaller it is than where the glide began. Views more
than a million screens apart (of the larger) are jumped between: the way there would be a blur, and
doubles could not steer it.

## Saving a picture at any size

Three pieces, one in each layer below the modules' own:

- **`TiledExport` (Kit)** draws a scene at any pixel size as a grid of tiles, each at most 2048 points a
  side, by asking the module for the same `render` the window uses, on a surface of its own
  (`Frame::kExportSurface`) and with `Frame::sharpOnly` set so no rough draft is made. With smoothing,
  each tile is drawn `samples` times larger and averaged down in linear light. Automatic settings are
  fixed once for the whole picture (`withChoicesFixed`), so tiles agree. Finished rows go to a sink,
  top to bottom, a band at a time. `step(context, seconds)` does one slice of the work and returns, so
  whoever calls it decides how much of each frame a save may have.
- **`PngWriter` (Core)** takes rows as they come and writes them through WIC to `<name>.part`, renamed
  when the last row is in. Dropping it, or `cancel`, removes the part file.
- **`PictureSaver` (Shell)** joins the two: it picks the file name, checks the disk has room, steps the
  export, writes the scene file beside a finished picture, and knows how far along it is. It holds no
  interface code; `Ui.cpp` draws its state and `App.cpp` steps it once a pass of the main loop.

Nothing here holds the whole picture in memory, which is why there is no size cap: the most that is
held is one row of tiles, and `planExport` makes the tiles of a very wide picture shorter to bound it. `--render` goes
through `TiledExport` and `PngWriter` too, so the tests' reference pictures exercise the same path.

A module needs to do nothing to be saveable beyond drawing through `FieldCanvas`, or otherwise
honouring `Frame::surface` and `Frame::sharpOnly` and treating the view it is given as the picture to draw.

That last part differs for an `Orbit` module. A tile of a flat picture is just a smaller view, and
`TiledExport` hands each tile its own. A tile of a thing in space is not a view from anywhere else: the
camera stays put and the tile is an off-centre window onto what it sees. So every tile is given the
whole picture's view and `Frame::crop` (which part of the whole this frame is, as fractions), and
`orbitLens` takes the crop. Anything sized in pixels (a line's width) is sized against the whole
picture's height, `frame.height / frame.crop.height`, so tiles agree and a poster looks like the window.

## Journeys, and the view moving by itself

`Journey` (Kit, `kit/Journey.h`) is the way from one flat view to another: van Wijk and Nuij's path,
which pulls out to cross a long way and moves the picture at an even pace on screen throughout. Its
length is in steps (one step is a zoom of about four times, or a slide of about seven tenths of the
picture's height); `at(along)` gives the view that far along. It is worked in logarithms, and places a
deep view from the nearer end's exact centre, so it runs between any two views the program can show,
hundreds of digits deep included, and ends exactly on the last one. `journeySeconds` and
`journeyAlong` put a clock on it: an even pace with a gentle start and stop.

Two things travel by it:

- **Ambient mode** is `Wander` (Shell), a small clockwork with no drawing or input in it: resting,
  travelling, fading out, fading in. `App.cpp` asks it each frame what to do, and does it: sets the
  view from the journey, blends the colours (`uc::blended`), fades through black between pictures that
  are not the same kind (`Module::samePicture`), circles a thing in space. While it runs,
  `Frame::unhurried` tells a module that smoothness matters more than quickness, and `FieldCanvas`
  gives moving frames four times as long.
- **A video** is `VideoSaver` (Shell). `filmOf` says what there is to film in a scene (a journey from
  its opening view, a turn round a thing in space, the colours going round), `frameScene` gives the
  scene of any frame, and each frame is drawn by `TiledExport` exactly as a saved picture is, into
  memory, then handed to `VideoWriter` (Core), which is Media Foundation's H.264 encoder writing an
  MP4. Core turns the colours to the video's own form itself (`rgbaToVideo`), weighting each block's
  colour by brightness so that fine bright lines on black keep their colour.

A picture that moves by itself keeps its own clock in its scene, and `Module::later(scene, seconds)`
moves that clock on for a video's frames. The attractors' clock is the age of their points; their
picture for a file is carried on from the frame before when it is only a little later, so a video's
frames cost a few steps each and not a fresh start.

## Pictures that are counts

`src/modules/density` and `src/modules/chaosgame` draw a third way: the picture is a count of how
often a moving point lands in each pixel. The machinery is Kit's `CountCanvas`, as `FieldCanvas` is
for a number a pixel. A module writes one shader, its rule (`kit/shaders/count_step.hlsli` says what
it is given), and hands it over in a `CountJob` with the rule's own numbers and a few facts about
the picture.

A million points are kept as a square texture, one point a pixel: where it is, a number the picture
can be coloured by, and one more that is the rule's to use. The rule's shader moves them all on by
one go, into a second texture, and the two swap. `count_points.hlsl` then draws every point as a
single dot (`Gpu::drawAdded` with `Shapes::Points`), adding one to the count of the pixel it lands
in. `count_tone.hlsl` turns counts into colours: a pixel's count is measured against what it would
be if the points were spread evenly over an area the module names (`CountJob::boxArea`), so the
picture keeps its brightness as it builds up and whatever its size, and the logarithm of that sets
the brightness. A rule that throws dice is told the number of the go (`turn`), so that each go's
throws are new, and the same again when a saved picture's next tile starts from the same points.

`CountCanvas::render` does as many passes as fit in `Frame::budgetSeconds` (timing each batch with `Gpu::finish`)
and answers `Unfinished` until enough points are in, so the shell keeps calling it: the picture builds
up in front of you. A change of view starts the count again; the last picture good enough to keep is
held as an ordinary texture and shown through the new count, moved to where it now belongs, until the
new one has enough points to stand alone.

Two things follow for saving. `Module::smoothsItself()` tells `TiledExport` not to draw the picture
larger and average it down, since a count is already an average. And every tile starts from the same
scattering of points and throws the same number, so a pixel's count is the same whichever tile it is in.

The attractor pictures' `Maps.h` has the maps' sums and `measure`, which follows one point on the
processor to find how big the attractor is and whether it is chaotic at all (which is how "Surprise
me" picks its numbers).

Things in a picture that can be dragged are a service of the shell's, asked for through Kit:
a module answers `Module::handles` with the places of its draggable things (in a flat
picture's own coordinates), and the shell draws a disc at each, takes hold of one on a press
within reach, and tells the module what was done: `handleMoved` as it is dragged,
`handleClicked` for a press let go without moving, `handleRemoved` for a right-click,
`handleRolled` for the wheel turned over one, or + or - pressed there (which the module may
decline, leaving the wheel or the keys to the view). The
module only changes the scene; the shell tidies it and draws again, as a moving picture while
the dragging goes on (so a `FieldCanvas` shows its rough field), and a press on a handle is
neither a drag of the picture nor a click for the point tools. The magnets are the first
user: their places live in hidden settings (`placed`, `count`, `m0x` to `m7push`), written
out the first time one is touched (`place` in `MagnetsModule.cpp`), and `tableOf` reads the
table either way. Nothing else changed in the sums but `Table::spread`, which widens the
grid the lie of the land is read from when magnets are further out than the ring.

Things that move over a picture are a second such service: a module answers `Module::traces`
with lines (each a string of points, a colour, and whether a disc is drawn at its new end) and
dots, in the picture's own coordinates, and the shell draws them over the picture every frame,
cut to the part in view. They are the module's own to move on, in `animate`; they are not
part of the scene or of the picture, and a saved picture has none. The pendulums let go by
hand are the first user (`Bobs.h`: each bob is stepped as the frames go by, over the table as
it is at that moment, which is why they are not worked out from the scene as the map is). A
click on the picture reaches the module through `Module::clicked`, which the Mandelbulb
introduced; the module offers no point tools in that view, so the click is its own. The shell
says which pictures it will draw traces over (`Frame::underTraces`: the window's own, steered
by hand), so that a module can draw that picture differently, as the magnets keep the map
back behind the pendulums there and nowhere else.

Magnets and pendulum (`src/modules/magnets`) is a number per pixel again, on `FieldCanvas`, but
the number is the end of a small simulation. `Pendulum.h` has the sums: the pull on the bob and the
height of the "hill" it rolls on, one step of its motion, and `planFor`, which reads the lie of the
land before any pixel is drawn. It samples the hill on a grid and finds its hollows the way rising
water would (`dipsOf`: the grid's places are taken from the lowest up, each joining the water
beside it, so a place with none beside it is a new hollow's bottom and a place between two waters
is the pass where they meet). Dips too shallow to matter are filled in, bottoms and passes are
sharpened by Newton's method, and each hollow is given a rim (a little below the pass where it
meets another) and a reach (short of the nearest ground below that rim that is not its own, found
by flooding the grid from its bottom). A bob is caught by a hollow once its energy is below that
rim and it is within reach, since it can then never leave; the pixel's value is which hollow, and
how long that took. A bob still loose when the time runs out is given to the nearest resting
place. (An earlier version found the level places by Newton's method alone and walked downhill
from each pass; near settings where a hollow appears or vanishes that lost hollows and gave
pictures of one colour. `levelPlaces` is kept as the tests' second opinion.) `field.hlsl` is the same on the
card. The plan's numbers are rounded to single precision before either uses them, so that both
work from the same ones. Pixels finer than a ten-thousandth are worked out in double precision
(the shader is compiled both ways), and `FieldJob::colourGroupFade` darkens each hollow's colour
by the time taken.

Fractal forgeries (`src/modules/forgeries`) draws for itself, and is one surface shown four ways
(`kind`: landscape, map, planet, clouds), so its view means different things at different times:
`Module::viewKind` takes the scene, and `Module::firstView` says where a picture starts when a
setting has just made it a different one (the map comes back to where it was left). `Heights.h`
has the sums. The surface is a pile of layers of smooth noise, layer i with bumps 2^-i wide and
2^(-iH) tall (H = 3 - the fractal dimension), every layer made from an integer hash so that the
card and the processor get the same bits. Nothing is stored: the height of any place is worked
out where it is wanted, which is what lets the map be zoomed a hundred thousand million times.
What makes that work in single precision is the *window* (`windowFor`): for the piece of the
surface in view, the layers too wide to see as bumps are added up on the processor into one
tilted, gently curved sheet, and each finer layer is handed over as the grid square the middle of
the view is in and how far across it, so the card only ever adds small numbers. The landscape is
a square block of the map (`landFor`), its heights scaled to its own range so that a small piece
makes as good a block as the whole; each pixel's line of sight is followed to the land
(`seenAlong`), striding over empty air by a table of heights the card fills once per piece, and
the line from there towards the sun is followed over the same table for the shadows. `land.hlsl`
is all of that on the card and writes what is seen at each pixel (tone, light, gloss and what it
is: land, water, cut earth, sky); `colour.hlsl` colours it, so a change of palette does not work
the land out again. A still picture is the average of eight such passes, each a little off the
pixel's middle. The colours go by height above the sea, the shore at the palette's start; in a
small piece the fine layers count for more in the colour than in the height (`boostFor`), or
every close view would be one flat colour. A module whose colours mean something where they are
says `coloursDrift` is false, and ambient mode leaves them alone.

The bifurcation diagram (`src/modules/bifurcation`) is a count, like the attractor pictures, but
it keeps its own runs and does not use `CountCanvas`: that keeps one cloud of points for every
view, in single precision, and this picture has to be looked into deeply. Here the runs are laid
out to fit the view: a texture one column a pixel across and 64 rows deep, each run a double (as
two whole numbers) and a running total for its Lyapunov exponent. `step.hlsl` moves every run on
one go at its column's setting of the rule's number; `points.hlsl` throws them at the count
(each lands in its own column, at the height of its value); `tone.hlsl` colours the count.
`Maps.h` has the five rules for the processor, what becomes of a run (`fateOf`: its cycle, its
Lyapunov exponent), and `shareWithin`, a rough measure of how much of the runs' values lands in
a view, which sets how bright the picture is drawn and how long it is counted. A finished
picture is always made the same way (runs started afresh from the same values, `settle` goes,
then the count), so it owes nothing to what was looked at before; a view that has just changed
is shown at once from the runs as they stand, a few goes on (`count` in `BifurcationModule.cpp`
has both). A run goes by its column in the whole picture, and the whole picture's left edge and
width are rounded to a millionth of the width, so a tile of a saved picture has the very runs
the whole would have had there (but for the very deepest views, where that millionth is only
a few of a double's last digits and a tile's runs may be a hundredth of a pixel aside: the
same picture, with other speckle where there is chaos). The view is in the picture's own units (the rule's number times
`widen` across, the value times `plainScale` up): `tidy` puts the view right when a setting has
changed what those are, and `firstView` hands the shell the result. The second picture, a
cobweb, is one shader (`cobweb.hlsl`) and is the diagram's companion.

Lyapunov fractals (`src/modules/lyapunov`) is a number for every pixel, so it is the plainest
kind of module: `field.hlsl` works the number out and Kit's `FieldCanvas` does the rest. The
number is the Lyapunov exponent of the logistic map run with the pixel's two numbers taken in
turn, in the order the scene's sequence says (`Exponent.h` has the same sum for the processor,
and how the picture's number holds the exponent: its size, in one of the canvas's two colour
groups for order and the other for chaos, or below 0 for a run that flew away). The shader is
compiled plain and in double precision, as the Mandelbrot set's is, but the double one is used
at every depth: a chaotic run in single precision is soon going round a short loop of the few
numbers a float can hold, and its exponent is then that loop's, however long it is measured.
Only the run itself is in doubles (two multiplications and two additions a go; the logarithms
are single precision's), which costs little, and it needs no division, so any card with
doubles will do. How many goes a run is measured for is an automatic setting
that goes by the depth of the view, which the exporter fixes for every tile from the whole
picture's view (`Module::effective`).

Plants and curves (`src/modules/lsystems`) is L-systems, and the first module whose picture is
plain geometry, drawn by Kit's `LineCanvas`. `Grammar.h` rewrites the word, a generation at a time, and has a turtle walk
it; the result is a list of lines, fitted into a frame of a fixed size so that every picture
opens with the same view. The module hands the lines to `LineCanvas` (eight numbers each:
the two ends, how far along the drawing, how deep the branch, which way it points, half its
width), which sends them to the card once and keeps them there, for each of the module's
pictures, until the module says they have changed. Kit's `lines.hlsl` draws each as a strip
of two triangles and keeps how much of every pixel the lines cover, with their colours
weighted by it; `lines_resolve.hlsl` makes the picture of that. A line at least a pixel wide has
round ends and a soft edge, and is laid over what was drawn before it, as ink would be: where
two cross the later one shows, and joints do not. A thinner one is drawn a pixel wide and
fainter by as much, and such lines are added up, so that a million lines too fine to see make
an even glow as bright as the paper they cover. Both are one way of blending, which the pixel
shader steers (`Gpu::drawLaidOver` in Core: what is kept of the pixel underneath is a second
colour the shader gives). A
line's width is in the drawing's own units (a share of the turtle's step, up to a limit), so
lines broaden as the view closes in and a poster's are as broad, against the picture, as the
window's. Saved pictures need nothing special: a tile is handed its own view and draws every
line that reaches into it.

Fractal flames (`src/modules/flames`) is the fourth user of `CountCanvas`, and the chaos game
taken a step further: each move, after its plain part, bends the plane one of 23 ways
(`vary` in `Flame.h`, worked as Scott Draves's flam3 works them; `varied` in `step.hlsl`).
A point's third number is its colour, which every move pulls half-way to its own, and the
canvas colours each pixel by the average of it (the palette's colour at that place). A scene holds the whole flame, eleven
numbers a move for five moves, most of them settings with no control of their own, so a
place is a file of numbers and Surprise me (`surprise` in `Flame.h`: dice for everything,
tried again until `worthLooking` says yes) only has to write them into the scene. A flame
has no edge, so its box is where all but the furthest hundredth of the landings fall
(`measure`, which plays it as the card does: many points for a few dozen goes each, so that
a flame that never settles is measured as it will be drawn), and it is counted as if that box were four times bigger than it is
(`countedArea`): the canvas then throws four times the points and shows every place that
much brighter, which lifts the wisps without lifting their grain. Arms and the mirror are
a random turn and a coin toss after every move. Keep turning moves the Turn setting on by
itself (`animate`, `later`), and such a flame's points are carried on from frame to frame
and not placed afresh (`CountJob::carriesOn` in Kit: only in the window, and only when the
flame is the last one turned a little further), which leaves most of a frame's time for
counting. A flame kept turning is measured once for the whole round (`measureRound`), so
its opening view, its brightness and the film a video makes of it hold still as it turns.
Shaped by hand, each move's plain part is a triangle (where it puts the corners (0, 0),
(1, 0) and (0, 1)) with its three corners for handles, as the chaos game's frames are; the
triangles are the turned ones, as the picture is, and a drag is turned back before it is
written into the scene (`triangleOf`, `shapeTo`).

The Mandelbulb (`src/modules/mandelbulb`) is the one solid thing: a test of whether a point
of space belongs to it, and no surface to send to the card. So each pixel's line of sight is
walked in strides (`march` in `Bulb.h`, `seePixel` in `bulb.hlsl`), each a share of an
estimate of how far off the bulb is (`fateOf`: half of r ln r over how fast r grows), until
the bulb is nearer than half of what a pixel spans there. It draws in two steps as the
forgeries do: what is seen at each pixel (a tone for the palette, how lit, how hemmed in,
a glint), then the colouring, eight shifted passes averaged for a still picture. The view
circles a place kept in hidden settings: the middle of the bulb to begin with, and after a
click (`Module::clicked` in Kit, new with this module: the shell hands over a click on the
picture that was not a drag) the place clicked, found by walking that pixel's line on the
processor; the camera stays where it is and turns to face it, which the module hands the
shell through `firstView`. A view circling a place on the surface is not taken round the
back by itself, where it would be inside the bulb: `Module::ambientSwing` (Kit, also new)
says how far to either side ambient mode and a video's turn may go instead. The goes a
point gets are chosen from what a pixel spans (`goesFor`), by the whole picture's size and
not a tile's, so a poster is finer than the window and its tiles agree. Single precision
is used throughout, and `shortestView` stops the wheel where it runs out.

The Buddhabrot (`src/modules/buddhabrot`) is the third user of `CountCanvas`, and the one whose
points are not all alike: each is a run of z squared plus c that lasts a few goes or a few
thousand. A point keeps where its run is, how long it is and the go it ends at; its c is made
again each go from the point's number and the go the run began, so it need not be kept
(`step.hlsl`). When a run is over the point tries new numbers until one gives a run of the kind
wanted, within an allowance of work for the go. A point's first run is started part of the way
along, long runs being the likelier by as much as they are longer: that is how the points
would be found after a long time, and it is what lets a count far shorter than the longest
runs be a fair picture of them. For the colours, `CountJob::tagLowest` has the canvas go by
the logarithm of a point's third number (here, how long its run is).

Toy universes (`src/modules/universes`) is cellular automata. A world is a grid of cells, a byte
each, whose edges join; it lives on the card as two textures (`R8_UINT`) and one generation is
one pass of `step.hlsl` from one into the other. `Rules.h` has the same rules for the processor
(`nextCell`, `step`, `worldAt`) and how a world starts (`startOf`: every cell's dice are a hash of
the start number and its place, so the card's world can be loaded from the processor's start and
any world can be made again). Three families share the byte: Life and its kin (255 alive, 254
dying in Brian's Brain, and below that a dead cell's afterglow, which the rule does not read),
cyclic worlds (the colour's number) and excitable worlds (0 resting, 1 excited, then the stages
of recovering). The world is fixed by rule, start and generation, and the generation is a hidden
setting in the scene: `animate` moves it on in the window, `later` for a video's frames, and
`render` brings the surface's world to it (`bring`: forward if it is the same world and not
ahead, from the start otherwise; as much as fits in `Frame::budgetSeconds`, `Unfinished` until
there). The window and a picture being saved each have their own world (`Frame::surface`), so a
poster does not disturb the window's, and all of a poster's tiles show one generation; the saved
picture's world starts from a copy of the window's when that is the same world and not past the
generation wanted, so that a world a day old need not be run again. The one thing that is not
in the scene is what has been drawn on the window's world with the mouse: `Module::brush` says
dragging draws, `Module::stroke` turns each drag into dabs (`Rules.h`: short lines between
cells with a brush a whole number of cells and a half in reach, so that whole numbers decide
every cell and the card's `paintPixel` cannot differ from the processor's `covers`), and the
next `render` of the window puts them on its world. A world that has been drawn on is no longer
the one its rule, start and generation name (`World::drawn`, the number of its latest touch),
so a picture saved of it starts from a copy of it whenever the two are not the same drawing. `animate` holds the clock
while the card is more than a second behind it. A setting that makes it another world starts
that world's clock: `tidy` keeps a hidden number in the scene (`markOf`, a hash of what fixes
the world) and puts the generation back to 0 when the number no longer fits. `show.hlsl`
draws a world for a view measured in cells from its middle, looking several places in each pixel
when cells are smaller than pixels and drawing thin lines between cells when they are large.
Colours are palette positions (`inkOf`): an empty cell the palette's start, a live one its bright
part, a cyclic world's colours right round it. The shell's video maker films such a picture
"as it goes on" (`FilmKind::Itself`): it asks `later` whether the scene is a different one a
second from now. Ambient mode asks `later` the same thing on arriving at a place, and leaves a
running clock as it stands (`arrivalSettings` in `Wander.h`).

The chaos game's `Games.h` has its sums: a game is a list of moves (each takes the plane to a
smaller copy of itself), their chances, and for the Corners game which corner may follow which. Its
`step.hlsl` is the same on the card, each point throwing its own dice. A game of the user's own
is moves kept in hidden settings (seven numbers each: the six of the move and its chance) and
shown as frames: a frame is where its move puts a box drawn round the picture when the game was
taken over, three of its corners are handles (`Module::handles`, the reshaping two drawn
smaller with `Handle::minor`), its outline is a trace (`Module::traces`), and `frameOf`,
`moveOnto` and `frameDragged` go between frames and moves, never letting a move stop
shrinking (a corner pulled too far goes to the nearest place it may be, and a scene written
by hand with a move that does not shrink has it made smaller as it is read). Its pictures are fractals,
which fill less of their box the finer it is looked at, so the module measures how thin the picture
is (`dimensionFrom`) and allows for that twice: in the area it names to `CountCanvas`, so that a
close view is as bright as a far one and asks for no more points than it needs, and in how close
the view may go (`CountCanvas::smallestPixel`).

Newton's roots (`src/modules/roots`) is a number per pixel on `FieldCanvas`: which root the
guesses from that point reach, times 1024, plus how many goes it took (smoothed), as the
Mandelbrot family's Newton picture is. The difference is that the roots are settings, moved
by hand through `Module::handles`. `Roots.h` has the sums, written with the sum of
1/(z - root) over the roots in place of p'/p, which needs no powers and lets a root count
twice by adding its term twice; `field.hlsl` is the same on the card, in double precision
for deep views where the card can divide in it.

Mirror circles (`src/modules/circles`) is a number per pixel on `FieldCanvas`, as Newton's
roots are: how many times a point is mirrored (inverted in the first circle that has it on
its mirroring side) before no circle has it, with the first circle's number in the thousands
for the canvas's colour groups. Where two circles' mirroring sides overlap the one with
the smaller side is tried first (`putInOrder`), so nothing goes by the order of the list;
the card is handed the circles in that order. The circles are settings, rounded to single precision before
the card or the processor uses them, and each is two handles (its middle, and a lesser one
on its rim for its size, whose angle is kept in a setting so that it stays under the
pointer); their outlines are traces that do not fade. `Mirrors.h` has the sums.

Reaction and diffusion (`src/modules/reaction`) is built as the toy universes are: a world of
cells in two textures on the card (`R32G32_FLOAT`: how much of each chemical), one step a
pass of `step.hlsl` from one into the other, `show.hlsl` to draw it (the second chemical's
amount along the palette, mixed smoothly between cells and lit from one side), the same
sums in `Chemistry.h` for the tests. The scene's clock is the number of steps; the window
and a picture being saved have a world each; the brush is the universes' (`Module::brush`,
`Module::stroke`, dabs kept until the next `render`), here with a soft edge, since the cells
hold amounts. What names a world is its size, its start and how often it has been started
again; the recipe is left out, so that it can be changed as the world runs.

Sandpiles (`src/modules/sandpiles`) is the same build once more: a table of squares in two
`R32_FLOAT` textures (a square's grains, a whole number), a round of toppling a pass of
`step.hlsl` (every square with four or more gives away as many fours as it has, a grain of
each to each neighbour; nothing comes back from beyond the edge), `show.hlsl` to draw it,
`Sand.h` for the tests. Pouring is a pass of `pourPixel` for each square the hand passed
over, kept until the next `render`.

Frost (`src/modules/frost`) is the sandpiles' build with another rule: a pane of squares in
two `R32_FLOAT` textures (0 nothing, 1 a speck, 2 and upwards ice, the number telling the
step it froze at), a step a pass of `step.hlsl`, `show.hlsl` to draw it, `Frost.h` for the
tests. The specks wander by a block rule: the pane is cut into blocks of two by two, each
turned a quarter turn one way or the other by dice thrown from the block's place, the step
and the scene's start number (whole-number sums, the same on the card and the processor),
and the cut moves one square over and down on every other step. That moves every speck at
once with no two wanting the same square. Planting and melting are passes of `plantPixel`.

A tree to bend (`src/modules/tree`) is the second user of `LineCanvas`, and the fifth module
with handles. `Tree.h` makes the lines: the trunk is one line, each branch of the first fork
is given by where its tip is, and a branch is the move (a turn and a shrinking, kept as one
complex number) that carries the trunk on to it; the lines are made a generation at a time
by multiplying those moves together. The handles are the first fork's tips. The whole tree
is made again whenever one moves (thousands of lines as a rule, a few hundred thousand at
the most), and sent to the card afresh.

## How the attractors are drawn

The module is three parts. `Systems.h` is each system's rule, one Runge-Kutta step, and the numbers
measured for it (its middle, reach, top speed, time step, opening view). `Trails` is the moving points:
where each is now, and the last few hundred places of each kept round and round in one flat array, a
row per time step. Both are plain sums with no drawing, tested directly. `AttractorsModule.cpp` joins
them to the app.

Drawing has no vertex data. The array of places is copied to the card as a `PointBuffer` (only the rows
written since last frame), and `lines.hlsl`'s vertex shader works out from `SV_VertexID` alone which
trail and which step a vertex belongs to, reads the two places, and builds a strip between them a few
pixels wide, facing the screen. The pixel shader gives the strip a bright middle and a soft edge, fades
it towards the trail's tail, and colours it from the palette. Strips are added together
(`Gpu::drawAdded`) into a 16-bit floating-point texture; `resolve.hlsl` then turns the summed light
into the picture with `1 - exp(-light)`, so crossings glow without going flat white.

## The notes

A notes page is a text file in a small part of Markdown. `kit/Notes.h` reads one into a `NotePage`: a
title, the brief note (its first paragraph) and blocks (paragraphs, headings, list items, formulas)
made of spans (plain, strong or emphasised words, perhaps a link). The reader is strict: a mark left
open, or a link that is not `page:`, `show:` or `https://`, is an error with its line number, so a
slip in a page fails a test and does not reach the screen.

`NotesLibrary` (shell) finds the pages when the program starts: `src/shell/notes/*.md` and each
module's `src/modules/<name>/notes/*.md`. A page's id is its file's name, shared by them all, so pages
link across modules. It also turns a `show:` target into a scene: a module's place, a scene in its
notes folder, or the module as it opens. Names are held to letters, digits, `-` and `_`, so a link
cannot reach a file outside those folders.

The module's only part is `Module::note(scene)`: the id of the page about the picture as it stands.
`Ui.cpp` draws the short note (a card at the top) and the reader (down the right, in the bookmarks'
place), folding the spans itself since Dear ImGui has no text of mixed styles. A click on a link
becomes `UiActions::show` or `UiActions::openUrl`, or a page change inside the reader; the app opens
a shown scene as it opens a bookmark, and hands an `https://` address to Windows to open in the
browser (a `--background` run only writes "would open" to the log).

## The interface

The picture fills the window; the panels float over it. Four pieces in the shell, each with one job:

- **`Ui`** is all the Dear ImGui code. Once a frame it is handed a `UiModel` (the module, the scene, the
  status text, the bookmark stores, how visible the panels are) and returns `UiActions` (what the user
  asked for). It changes the scene's settings and colours directly and nothing else; the app carries out
  the rest. It hooks the window's messages so Dear ImGui sees the mouse and keyboard.
- **`Undo`** keeps the things done to the scene with the mouse (a handle dragged, clicked or
  taken away; a button that made another picture), so that Ctrl+Z takes the last one back and
  Ctrl+Y does it again. A step is only the settings that thing changed, each as it was and as
  it became, so taking it back leaves alone whatever was changed since; a step that moved
  the view keeps both views. Plain logic, unit-tested (`tests/test_undo.cpp`); `App.cpp`
  says when a step was made, and forgets them all when the scene becomes another one.
- **`PanelFade`** decides how visible the panels are and whether they take the mouse. It is plain logic
  with no drawing, fed four facts a frame (pointer moved, user is flying, panels in use, a shortcut was
  pressed), and has its own unit tests.
- **`Backdrop`** makes the frosted glass. While panels show, the module draws into a texture instead of
  the window; a quarter-size copy is blurred twice; the sharp picture is copied to the window and the
  panels draw the blurred one behind themselves. With no panels showing, the module draws straight to
  the window and none of this runs.
- **The gradient editor** changes `scene.colour.stops`, and nothing else: a module asks Kit for
  `paletteFor(scene.colour)` (the user's stops, or the built-in palette of that name) and remembers
  its palette texture by `paletteKey`, so every module follows an edit with no code of its own. The
  editor's sums (adding, ordering, reversing, spacing stops, a stop as text) are plain functions in
  `kit/Palette.h` with tests; the card itself is in `Ui.cpp`.
- **`PaletteShelf`** is the list of palettes to choose from: the built-in ones, then the user's
  saved ones (`Palettes\<id>.json` beside the bookmarks: a name and its stops), then the last few sets
  of colours that have been on screen and are not saved, so that stepping to the next palette does
  not lose them. The P key, the strip's arrows and the list all go through it.
- **`BookmarkStore`** is a folder of bookmarks: `<id>.json` (a scene plus `"name"`) and `<id>.png` (a
  320x180 picture). The user's store is `Documents\Unbridled Chaos\Bookmarks`; each module may ship a
  read-only store of places to visit in `src/modules/<name>/places/`.

The main loop (`App.cpp`) each pass: starts the interface frame; gives the mouse to the picture unless
it is on a visible panel, and keys to shortcuts unless a name is being typed; builds the panels; carries
out what they asked; advances the view; moves the probed point and hands the module's lines to
`Ui::overlay`, so they are placed with this frame's view and not the last one's; ends the interface
frame; advances the fade and the colour cycling; then draws only if something changed (the view, a
setting, the probed point, a picture still sharpening, cycling colours, a fade under way, or input in
the last second). Otherwise it sleeps until the next message.

The small corner picture has a texture of its own, made before the panels are built (they keep hold of
it until the frame is drawn) and filled just before the main picture is. The lines over the picture and
the panels' glass share Dear ImGui's layer behind the windows, split in two so that the lines always
end up under the glass whichever is added first.

## Shaders

Shaders are `.hlsl` files beside the code that uses them, compiled when the app starts and again whenever
the file changes on disk. A failed compile keeps the last good version running, logs the error, and the
library goes on reporting it (`lastError`) until the file is fixed, whatever else compiles meanwhile. They are found by
walking up from the program to the project's `src/` folder, or in a `shaders` folder beside the program.

## The program by itself

The program given to people is a folder: `UnbridledChaos.exe` and, beside it, a `shaders` folder
that is `src` with everything but what the program reads while it runs left out (the shaders,
each module's places and notes, the shell's notes). `tools/package.ps1` makes it, zips it, and
tries the zip from a bare folder (`.\build.ps1 -Package`). The same root serves all three
readers (`uc::shaderRoot`, in Core's `Paths`): the shader library, the notes and the built-in
places. So anything new the program reads at run time has to be a kind of file that script
copies.

What the program is called is one line, `UC_VERSION` in `core/Version.h` (only `#define`s: the
resource compiler reads it too). `src/shell/app.rc` puts it into the program file with the
icon, `src/shell/app.ico`, which `tools/make_icon.py` draws; the window takes its icon from
the program's resources (`WindowOptions::iconResource`; the tests' windows have none).

The program needs nothing to start that some Windows lacks. Media Foundation, which videos are
written with, is linked to be looked for only when first used (`/DELAYLOAD`), and
`uc::videoAvailable` is asked before that first use, so its absence is a sentence and not a
crash.

The log (`core/Log.h`) is written beside the program, or with Windows' temporary files where
that is not allowed, and each start keeps the one before as `<name>.previous.log`. It writes
the user's own Windows folder as `%USERPROFILE%`, since logs get attached to reports anyone
can read. "Report a
problem" opens `UC_REPORT_URL` in the browser; the program sends nothing itself.

## Tests

`uc_tests` (doctest) links the shell library, Kit, Core and every module, including `_template`. `ctest`
runs four tests:

- `unit`: the doctest program. It includes tests that run shaders on the graphics card with no window
  and check them against the same formula on the processor (`tests/FieldCheck.h`), both the sharp field
  and the rough one shown while moving. The attractors have no field to compare, so their tests are of
  the sums (`tests/test_attractors.cpp`: each rule at a point worked out by hand, the step's accuracy,
  each system's measured size and speed, that nearby points do part), of the camera
  (`tests/test_orbit.cpp`), and of its pictures (`tests/test_export.cpp`): one drawn in tiles matches
  the same drawn whole, a save is of one moment while the points move on, the rows sent to the card a
  few at a time add up to the whole, and a point at rest is still drawn. The count pictures are checked
  the nearest way to `compareField` that chaos allows (`tests/test_density.cpp`,
  `tests/test_chaosgame.cpp`): the share of points each part of the picture gets on the card against
  the same rule counted on the processor. The magnets' picture is a field and is checked with
  `compareField` in both precisions (`tests/test_magnets.cpp`), with a grain far coarser than a
  rounding in single precision, since a bob's path multiplies small differences; its sums are
  checked by hand, against differences, by the energy, its resting places against Newton's method
  and a plain search of a grid, and every bob's end against a long simulation at settings where
  hollows are about to appear, vanish or join. The forgeries' sums are checked against
  differences, against the plain sum at every depth, and by their spread; the card's heights
  against the processor's for the map, the clouds and the globe, and what each pixel's line of
  sight meets for the landscape (`tests/test_forgeries.cpp`). The toy universes' rules are checked
  against what is known of them (Life's block, blinker and glider; the glider gun's five more cells
  every thirty generations; the R-pentomino's 116 cells at generation 1103), and the card's world
  against the processor's cell for cell (`tests/test_universes.cpp`). The bifurcation diagram's
  rules are checked against the landmarks its notes give (where the forks and the window of
  three are, Feigenbaum's number from two different rules, the tent map's bands), and the card's
  count against the processor's, by shares and, where a rule settles, to the pixel
  (`tests/test_bifurcation.cpp`). The Lyapunov fractals' exponent is checked against the
  logistic map's known values, against what it means (how fast two runs a hair apart close up
  or part), and the card against the processor: closely where the rule settles, on the whole
  where it is chaotic, and BA's picture as AB's in a mirror, to the last digit
  (`tests/test_lyapunov.cpp`). The Buddhabrot's picture is held to one counted on the
  processor, in doubles, by other dice: the share of the light each part gets must agree to
  within the grain, which the test measures by counting twice; and a count four times as long
  must give the same picture (`tests/test_buddhabrot.cpp`). The L-systems' rewriting is checked
  by hand and their curves against what is known of them (the snowflake closes, the Hilbert
  curve visits every square once, the dragon's turns are a folded strip's); the card's picture
  is held, pixel by pixel, to the turtle's lines worked out again on the processor, and the
  light of lines too fine to see to their length times their width (`tests/test_lsystems.cpp`). The flames' bends are checked
  by hand and against what is known of them (spherical is its own undoing, julia squared
  gives the point back), a flame with no bend against Sierpinski's triangle, and the card's
  picture of 31 flames, one for every bend among them, against the same flame played on the
  processor: the share of the landings each part gets, and the share that lands in the
  picture at all (`tests/test_flames.cpp`); the colours, on a flame whose every part is
  reached by known moves (`tests/test_export.cpp`). The Mandelbulb's power is checked by hand and
  against what must be true of it (sizes multiply, a turn about the pole is multiplied, the pole
  itself follows the rule for plain numbers, whose answers are known), its estimate of distance
  against a search for anything nearer, and the card's walk along every pixel's line of sight
  against the processor's (`tests/test_mandelbulb.cpp`). The chaos game's sums are checked against what is known of
  its pictures too (the holes of Sierpinski's triangle, the size of the fern and the dragon). These need a graphics device and fail without one. The colour
  settings are checked on real pictures too (`tests/test_colour.cpp`), and every place a module ships is
  opened and checked (`tests/test_bookmarks.cpp`). The panels themselves are not unit-tested: they are
  driven with posted mouse and key messages in a background run and looked at.
- The notes: the reader on small pages written into the tests, then every real page: each must read
  without error, have a brief note of 8 to 60 words, end with a web link, be reachable from the
  contents, and have every `page:` and `show:` link go somewhere; and every value of every choice a
  module offers must name a page that exists (`tests/test_notes.cpp`).
- `layering`: no `../` includes.
- `pictures`: draws each scene in `tests/reference/` with the real program and compares it with the PNG
  saved beside it (`tools/check_reference.cmake`). The same graphics card draws the same picture exactly,
  so the allowance is tiny; another card or a new driver may need the pictures looked at and saved afresh.
  With the graphics chosen by hand (`UC_ADAPTER` set), `build.ps1 -Test` leaves this one out.

Where there is no graphics card, Windows works the pictures out on the processor (`UC_ADAPTER=software`),
and a few of the tests then take minutes each. `UC_TESTS=quick` in the environment as well makes those
pass themselves over, saying so (`leftToAGraphicsCard` in `tests/Heavy.h`: a test that takes more than
about ten seconds that way asks it first), and gives the package script a lighter trial of the zip.
A test that writes a video asks first whether this Windows can (`canSaveVideos` in
`tests/VideoCheck.h`). That is how the program is built and tested on GitHub's machines, by
`.github/workflows/build.yml`: every push is built, tested the quick way and packed, and the push of
a tag that is the program's version also makes a draft of a release with the zip on it.
