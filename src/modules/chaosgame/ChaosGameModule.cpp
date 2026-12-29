// The chaos game: a point jumps part of the way towards a corner picked by throwing dice, over and
// over, and where it lands builds up into a picture. Other moves than jumps towards corners give a
// fern, a dragon, a snowflake's edge.
//
// Games.h has the moves and the dice (plain sums, tested on the processor), and step.hlsl is the
// same for the graphics card. Keeping a million points, moving them on, counting them into a
// picture and colouring the counts is Kit's CountCanvas; this file joins the two to the app, and
// shows the game being played by one point, a jump at a time, as lines over the picture.
#include "Games.h"

#include "kit/CountCanvas.h"
#include "kit/Module.h"
#include "kit/Words.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace uc::modules::chaosgame {
namespace {

// Newly placed points are moved on this many times before any is counted, to bring them on to the picture.
// Goes before the counting begins, so that every point has reached the picture: enough for the
// move that shrinks least to bring the points this much nearer (a pixel of the closest view, against
// the whole picture). Jumps of half-way need two dozen; the gentlest moves offered, the most.
const double kSettledWithin = 1e-7;
const int kFewestSettlingPasses = 24, kMostSettlingPasses = 150;
// The opening view shows the whole picture with this much room above and below it, and across no
// more than this share of the picture's width, which leaves the panels at the sides clear of it.
const double kRoom = 1.25;
const double kWidthUsed = 0.66;
// These pictures are much more evenly busy than an attractor's, whose busiest places are thousands
// of times busier than its quiet ones: they are shown this much brighter than CountCanvas would
// show them, which puts a Brightness of 1 in the middle of the palette and not at its dark end.
const double kLift = 6.0;
// The most jumps of one point that are drawn over the picture, and how many of the latest are joined
// by lines (the rest are dots): a dozen while there are few enough to follow, then fewer, down to
// two, so that the lines do not hide the dots.
const int kMostJumps = 2000;
const int kJoined = 12;
const int kJoinedAtLeast = 2;
const int kFollowable = 30;
// Played slowly, the game makes this many jumps a second at first, and speeds up by this much of
// the jumps made so far: the first dozen can be followed one by one, and two thousand take a third
// of a minute.
const double kSlowest = 2.0;
const double kSpeedsUp = 0.3;

// Must match the Rule buffer in step.hlsl.
struct RuleConstants {
    float turns[kMostMoves][4];
    float shifts[kMostMoves][4];
    uint32_t moves;
    uint32_t corners;
    uint32_t barred;
    uint32_t blend;
};

double within(double value, double lowest, double highest, double otherwise) {
    if (!(value >= lowest)) return std::isfinite(value) ? lowest : otherwise;
    return value <= highest ? value : highest;
}

int wholeOf(const Scene& scene, const char* id, int lowest, int highest, int otherwise) {
    return static_cast<int>(std::floor(within(scene.param(id, otherwise), lowest, highest, otherwise) + 0.5));
}

// How far off a bend of a curve of the user's own may be, in a scene written by hand. (Dragged,
// a bend is held nearer than this by how long a stretch may be.)
const double kFurthestBend = 4.0;
// The names of the settings that say where bend `i` of the curve is: "b2x", "b2y".
std::string bendId(int i, char which) {
    return std::string("b") + static_cast<char>('0' + i) + which;
}

// How far from the middle a corner of the Corners game may be put.
const double kFurthestCorner = 4.0;
// A corner the Corners slider adds is not put this close to one that is there already.
const double kNewCornerClear = 0.1;
// The names of the settings that say where corner `k` has been put: "k3x", "k3y".
std::string cornerId(int k, char which) {
    return std::string("k") + static_cast<char>('0' + k) + which;
}

// The name of one of the seven numbers of move `i` of a game of the user's own: "o3a". (The
// seventh, g, is its chance.)
std::string ownId(int i, char which) {
    return std::string("o") + static_cast<char>('0' + i) + which;
}
const char kOwnNumbers[] = {'a', 'b', 'c', 'd', 'e', 'f', 'g'};
const int kOwnNumberCount = 7;
// How much more of the plane a game of the user's own is first shown with than its picture needs.
const double kOwnRoom = 1.25;
// The frames' colours, one to a move, and the box's.
const float kFrameColours[kMostOwnMoves][3] = {{1.0f, 0.78f, 0.35f}, {0.45f, 0.85f, 1.0f}, {1.0f, 0.5f, 0.55f}, {0.6f, 1.0f, 0.6f},
                                               {0.85f, 0.65f, 1.0f}, {1.0f, 0.95f, 0.55f}, {0.5f, 1.0f, 0.9f},  {1.0f, 0.65f, 0.85f}};
// How far from the box's middle a frame may be taken, in boxes.
const double kFurthestFrame = 3.0;
// The wheel over a frame's corner: each notch makes the frame this much larger, or with Shift
// turns it this many degrees. A frame is not made smaller than this share of the picture's box.
const double kRollGrows = 1.08, kRollTurns = 5.0, kSmallestFrame = 0.01;
// A reshaping corner that would lie on a frame's first corner is shown this far from it, as a
// share of the view's height (about twice a handle's width in the window).
const double kCornersApart = 0.022;

// The box a game of the user's own shows its frames as copies of: the one drawn round the
// picture when the game was taken over.
Box boxOf(const Scene& scene) {
    Box box;
    box.left = scene.param("ownLeft", -1.0);
    box.right = scene.param("ownRight", 1.0);
    box.bottom = scene.param("ownBottom", -1.0);
    box.top = scene.param("ownTop", 1.0);
    const bool sound = std::isfinite(box.left) && std::isfinite(box.right) && std::isfinite(box.bottom) && std::isfinite(box.top) &&
                       box.right - box.left >= 1e-3 && box.top - box.bottom >= 1e-3;
    return sound ? box : Box{};
}

// The scene's settings: kept in range whatever the scene says, and rounded to floats, since floats
// are what the graphics card is given.
Settings settingsOf(const Scene& scene) {
    const auto number = [&](const char* id, double lowest, double highest, double otherwise) {
        return static_cast<double>(static_cast<float>(within(scene.param(id, otherwise), lowest, highest, otherwise)));
    };
    Settings s;
    s.kind = wholeOf(scene, "game", 0, kGames - 1, 0);
    s.corners = wholeOf(scene, "corners", 3, kMostCorners, 3);
    s.jump = number("jump", 0.1, 1.9, 0.5);
    s.twist = number("twist", -180.0, 180.0, 0.0);
    s.rule = wholeOf(scene, "rule", 0, kRules - 1, 0);
    s.extras = wholeOf(scene, "extras", 0, kExtrasChoices - 1, 0);
    // Corners put by hand. The scene says how many it holds places for: one that the Corners
    // slider has added since stands where the ring would have it, until a corner is next moved.
    // (If a corner stands there already, as one that was never moved from a smaller ring may,
    // it takes the next place round that is free: there is always one, the ring's places being
    // further apart than this and more than the corners before it.)
    s.placed = scene.param("placed", 0.0) >= 0.5;
    if (s.placed) {
        const int known = wholeOf(scene, "placedCount", 0, kMostCorners, 0);
        for (int k = 0; k < s.corners; ++k) {
            cornerPlace(s.corners, k, s.cornerX[k], s.cornerY[k]);
            if (k < known) {
                s.cornerX[k] = number(cornerId(k, 'x').c_str(), -kFurthestCorner, kFurthestCorner, s.cornerX[k]);
                s.cornerY[k] = number(cornerId(k, 'y').c_str(), -kFurthestCorner, kFurthestCorner, s.cornerY[k]);
                continue;
            }
            for (int tried = 0; tried < s.corners; ++tried) {
                cornerPlace(s.corners, (k + tried) % s.corners, s.cornerX[k], s.cornerY[k]);
                bool taken = false;
                for (int j = 0; j < k; ++j)
                    taken = taken || std::hypot(s.cornerX[j] - s.cornerX[k], s.cornerY[j] - s.cornerY[k]) < kNewCornerClear;
                if (!taken) break;
            }
        }
    }
    s.fernCurl = number("fernCurl", -0.3, 0.3, 0.04);
    s.dragonAngle = number("dragonAngle", 5.0, 58.0, 45.0);
    s.levyAngle = number("levyAngle", 5.0, 58.0, 45.0);
    s.kochAngle = number("kochAngle", 5.0, 88.0, 60.0);
    s.bends = wholeOf(scene, "bends", kFewestBends, kMostBends, 3);
    for (int i = 0; i < kMostBends; ++i) {
        s.bendX[i] = number(bendId(i, 'x').c_str(), -kFurthestBend, kFurthestBend, s.bendX[i]);
        s.bendY[i] = number(bendId(i, 'y').c_str(), -kFurthestBend, kFurthestBend, s.bendY[i]);
    }
    if (s.kind == kOwnGame) {
        s.ownCount = wholeOf(scene, "ownCount", kFewestOwnMoves, kMostOwnMoves, kFewestOwnMoves);
        for (int i = 0; i < s.ownCount; ++i) {
            double* const numbers[] = {&s.own[i].a, &s.own[i].b, &s.own[i].c, &s.own[i].d, &s.own[i].e, &s.own[i].f, &s.own[i].chance};
            for (int n = 0; n < kOwnNumberCount; ++n) {
                const double reach = n < 4 ? 1.0 : 1000.0;
                *numbers[n] = number(ownId(i, kOwnNumbers[n]).c_str(), n == 6 ? 0.0 : -reach, reach, 0.0);
            }
            // (A scene written by hand may hold a move that does not shrink: it is made to.)
            const Move kept = withinStretch(s.own[i]);
            if (kept.a != s.own[i].a || kept.b != s.own[i].b || kept.c != s.own[i].c || kept.d != s.own[i].d) {
                s.own[i].a = static_cast<double>(static_cast<float>(kept.a));
                s.own[i].b = static_cast<double>(static_cast<float>(kept.b));
                s.own[i].c = static_cast<double>(static_cast<float>(kept.c));
                s.own[i].d = static_cast<double>(static_cast<float>(kept.d));
            }
        }
    }
    return s;
}

// Writes into the scene where every corner of the Corners game is, so that one can then be
// moved by itself. (Until a corner is first moved they are a ring, and the scene says nothing
// of them.)
void placeCorners(Scene& scene, const Settings& s) {
    for (int k = 0; k < s.corners; ++k) {
        double x = 0.0, y = 0.0;
        cornerOf(s, s.corners, k, x, y);
        scene.params[cornerId(k, 'x')] = x;
        scene.params[cornerId(k, 'y')] = y;
    }
    scene.params["placed"] = 1.0;
    scene.params["placedCount"] = s.corners;
}

// Writes move `i` of a game of the user's own into the scene.
void putOwn(Scene& scene, int i, const Move& m) {
    const double numbers[] = {m.a, m.b, m.c, m.d, m.e, m.f, m.chance};
    for (int n = 0; n < kOwnNumberCount; ++n) scene.params[ownId(i, kOwnNumbers[n])] = numbers[n];
}

// Gives every move of the scene's own game the chance that suits its size. (Done whenever a
// frame is reshaped, added or taken away; until then a game keeps the chances it came with.)
void sizeChances(Scene& scene, int count) {
    for (int i = 0; i < count; ++i) {
        Move m;
        m.a = scene.param(ownId(i, 'a'), 0.0);
        m.b = scene.param(ownId(i, 'b'), 0.0);
        m.c = scene.param(ownId(i, 'c'), 0.0);
        m.d = scene.param(ownId(i, 'd'), 0.0);
        scene.params[ownId(i, 'g')] = chanceBySize(m);
    }
}

// The game as the graphics card is given it.
RuleConstants ruleOf(const Game& game, bool blend) {
    RuleConstants rule{};
    for (int i = 0; i < game.count; ++i) {
        const Move& m = game.moves[i];
        const double turns[4] = {m.a, m.b, m.c, m.d}, shifts[4] = {m.e, m.f, m.chance, 0.0};
        for (int n = 0; n < 4; ++n) {
            // (Adding nothing makes a minus nought a plain one: the two are the same move, and
            // rules are told apart by their bytes.)
            rule.turns[i][n] = static_cast<float>(turns[n]) + 0.0f;
            rule.shifts[i][n] = static_cast<float>(shifts[n]) + 0.0f;
        }
    }
    rule.moves = static_cast<uint32_t>(game.count);
    rule.corners = static_cast<uint32_t>(game.corners);
    rule.barred = game.barred;
    rule.blend = blend ? 1u : 0u;
    return rule;
}

// ...and as the card then plays it: with its moves' numbers rounded to floats. (What is measured,
// and what the lines over the picture show, is this game and not the finer one it was rounded from.)
Game gameOf(const RuleConstants& rule) {
    Game game;
    game.count = static_cast<int>(rule.moves);
    game.corners = static_cast<int>(rule.corners);
    game.barred = rule.barred;
    for (int i = 0; i < game.count; ++i)
        game.moves[i] = {rule.turns[i][0],  rule.turns[i][1],  rule.turns[i][2], rule.turns[i][3],
                         rule.shifts[i][0], rule.shifts[i][1], rule.shifts[i][2]};
    return game;
}

// (How many of the moves are corners only matters when some corner is barred from following
// another.)
bool sameGame(const RuleConstants& p, const RuleConstants& q) {
    return p.moves == q.moves && p.barred == q.barred && (p.barred == 0 || p.corners == q.corners) &&
           std::memcmp(p.turns, q.turns, sizeof(p.turns)) == 0 && std::memcmp(p.shifts, q.shifts, sizeof(p.shifts)) == 0;
}

class ChaosGameModule final : public Module {
public:
    ChaosGameModule() { buildParams(); }

    const ModuleInfo& info() const override { return info_; }

    std::string note(const Scene& scene) const override {
        static const char* const kPages[kGames] = {"chaosgame",  "barnsley-fern", "dragon-curve",     "levy-c-curve",
                                                   "koch-curve", "collage",       "curve-of-your-own"};
        return kPages[settingsOf(scene).kind];
    }
    const std::vector<ParamSpec>& params() const override { return params_; }

    Scene defaultScene() const override {
        Scene scene;
        scene.module = info_.id;
        for (const ParamSpec& spec : params_)
            if (spec.kind != ParamSpec::Kind::Button) scene.params[spec.id] = spec.start;
        scene.colour.palette = "Ember";
        scene.view = openingView(scene);
        return scene;
    }

    // The whole picture, with a little room round it.
    View2D openingView(const Scene& scene) const override {
        const Settings s = settingsOf(scene);
        const Measured& m = measured(ruleOf(gameFor(s), false));
        const double wide = m.right - m.left, tall = m.top - m.bottom;
        if (!m.finite || !(wide >= 0.0) || !(tall >= 0.0)) return {0.0, 0.0, 3.0};
        // Fitted for a picture 16 wide and 9 tall; a picture of another shape keeps its width.
        // (A game of the user's own is given more room: its frames have corners at the
        // picture's edges and beyond, and they have to be within reach.)
        const double room = s.kind == kOwnGame ? kOwnRoom : 1.0;
        const double height = room * std::max({tall * kRoom, wide * 9.0 / 16.0 / kWidthUsed, 0.25});
        return {(m.left + m.right) * 0.5, (m.bottom + m.top) * 0.5, height};
    }

    double shortestView(RenderContext&, const Scene& scene, int pictureHeight) const override {
        const Measured& m = measured(ruleOf(gameFor(settingsOf(scene)), false));
        const double size = m.finite ? std::max({m.right - m.left, m.top - m.bottom, 0.5}) : 2.0;
        // (A thin picture can be seen closer than one that fills its box: more of its points stay in view.)
        return std::max(pictureHeight, 1) * CountCanvas::smallestPixel(size, m.finite ? dimensionFrom(m.fill) : 2.0);
    }

    // A count of points is as smooth as a picture gets: nothing is gained by drawing it larger.
    bool smoothsItself() const override { return true; }
    bool coloursInBands() const override { return false; }

    // The same moves with the same chances are the same picture.
    bool samePicture(const Scene& p, const Scene& q) const override {
        return sameGame(ruleOf(gameFor(settingsOf(p)), false), ruleOf(gameFor(settingsOf(q)), false));
    }

    // A frame added to a game of the user's own makes it another picture, but one to be seen
    // from where the view already is: the user is in the middle of shaping it. (Corners put by
    // hand need nothing here: dragging one or taking one away never asks where to begin, and
    // the Corners game picked afresh should open on its corners wherever they are.)
    View2D firstView(const Scene& scene) const override {
        const Settings s = settingsOf(scene);
        if ((s.kind == kOwnGame || s.kind == kOwnCurve) && scene.param("ownStay", 0.0) >= 0.5) return scene.view;
        return openingView(scene);
    }

    // A scene written by hand may say its corners were put by hand and leave places out: the
    // corners from the first one left out stand in the ring. (Seen to before the settings left
    // out are given their starting values: after that, a place left out cannot be told from
    // one at the middle.)
    void tidy(Scene& scene) const override {
        if (scene.param("placed", 0.0) >= 0.5) {
            int held = 0;
            while (held < kMostCorners && scene.params.count(cornerId(held, 'x')) != 0 && scene.params.count(cornerId(held, 'y')) != 0)
                ++held;
            const auto count = scene.params.find("placedCount");
            if (count == scene.params.end() || !(count->second <= held)) scene.params["placedCount"] = held;
        }
        Module::tidy(scene);
        // A curve's line written by hand with a stretch too long to be a move could never be
        // put right by dragging (no bend would have anywhere to go): it is given the line a
        // curve starts with, with as many bends. Dragging never makes such a line.
        const Settings s = settingsOf(scene);
        if (s.kind == kOwnCurve) {
            bool tooLong = false;
            for (int i = 0; i < stretchesOf(s); ++i) {
                double px = 0.0, py = 0.0, qx = 0.0, qy = 0.0;
                curvePoint(s, i, px, py);
                curvePoint(s, i + 1, qx, qy);
                tooLong = tooLong || std::hypot(qx - px, qy - py) > kMostStretch;
            }
            if (tooLong) {
                const Settings start;
                for (int i = 0; i < kMostBends; ++i) {
                    scene.params[bendId(i, 'x')] = start.bendX[i];
                    scene.params[bendId(i, 'y')] = start.bendY[i];
                }
            }
        }
    }

    // ---- A game of the user's own: each move a frame, with three corners to take hold of ----
    std::vector<Handle> handles(const Scene& scene) const override {
        std::vector<Handle> corners;
        const Settings s = settingsOf(scene);
        if (s.kind == kCornersGame) {
            // The Corners game: its corners, to be put anywhere.
            for (int k = 0; k < s.corners; ++k) {
                double x = 0.0, y = 0.0;
                cornerOf(s, s.corners, k, x, y);
                corners.push_back({x, y, false, false});
            }
            return corners;
        }
        if (s.kind == kOwnCurve) {
            // A curve of the user's own: the bends of its line. (Its two ends stay put.)
            for (int i = 0; i < s.bends; ++i) corners.push_back({s.bendX[i], s.bendY[i], false, false});
            return corners;
        }
        if (s.kind != kOwnGame) return corners;
        const Box box = boxOf(scene);
        Frame3 frames[kMostOwnMoves];
        for (int i = 0; i < s.ownCount; ++i) frames[i] = frameOf(s.own[i], box);
        // A reshaping corner that lies on some frame's first corner (its own, when the frame is
        // squeezed flat as the fern's stem is, or a neighbour's, where frames meet) could not be
        // told from it: it is shown a little way off, back along its side, or out to the right
        // or upwards if it has no side to speak of. Dragged, it goes where the pointer takes it.
        const double height = std::isfinite(scene.view.height) && scene.view.height > 0.0 ? scene.view.height : 1.0;
        const double tooNear = kCornersApart * 0.6 * height, apart = kCornersApart * height;
        for (int i = 0; i < s.ownCount; ++i) {
            const Frame3& frame = frames[i];
            corners.push_back({frame.x[0], frame.y[0], false, false});
            for (int c = 1; c < 3; ++c) {
                double x = frame.x[c], y = frame.y[c];
                const auto crowded = [&](double px, double py) {
                    for (int other = 0; other < s.ownCount; ++other)
                        if (std::hypot(frames[other].x[0] - px, frames[other].y[0] - py) < tooNear) return true;
                    return false;
                };
                if (crowded(x, y)) {
                    const double sideX = x - frame.x[0], sideY = y - frame.y[0], side = std::hypot(sideX, sideY);
                    if (side < tooNear) {
                        // On its own first corner: out along its side, or to the right or upwards;
                        // and if another frame's first corner is there, a quarter turn on from
                        // that, until a place is clear.
                        double outX = side > 1e-9 * height ? sideX / side : (c == 1 ? 1.0 : 0.0);
                        double outY = side > 1e-9 * height ? sideY / side : (c == 1 ? 0.0 : 1.0);
                        for (int turn = 0; turn < 4; ++turn) {
                            x = frame.x[0] + outX * apart;
                            y = frame.y[0] + outY * apart;
                            if (!crowded(x, y)) break;
                            const double was = outX;
                            outX = -outY;
                            outY = was;
                        }
                    } else {  // on another frame's
                        const double back = std::fmin(apart, side * 0.5);
                        x -= sideX / side * back;
                        y -= sideY / side * back;
                    }
                }
                corners.push_back({x, y, false, true});
            }
        }
        return corners;
    }

    // The frames themselves, each in a colour of its own, and faintly the box they are copies of.
    void traces(const Scene& scene, Traces& out) const override {
        out = Traces{};
        const Settings s = settingsOf(scene);
        if (s.kind == kOwnCurve) {
            // A curve of the user's own: its line, the rough shape every stretch of which is
            // a copy of the whole, and a dot at each of its two ends, which stay put.
            Trace bent;
            for (int i = 0; i <= stretchesOf(s); ++i) {
                double x = 0.0, y = 0.0;
                curvePoint(s, i, x, y);
                bent.points.push_back({x, y});
            }
            bent.fades = false;
            bent.strength = 0.9f;
            out.lines.push_back(bent);
            out.spots.push_back({0.0, 0.0, 1.0f, 1.0f, 1.0f, false});
            out.spots.push_back({1.0, 0.0, 1.0f, 1.0f, 1.0f, false});
            return;
        }
        if (s.kind != kOwnGame) return;
        const Box box = boxOf(scene);
        Trace whole;
        whole.points = {{box.left, box.bottom}, {box.right, box.bottom}, {box.right, box.top}, {box.left, box.top}, {box.left, box.bottom}};
        whole.fades = false;
        whole.strength = 0.3f;
        out.lines.push_back(whole);
        for (int i = 0; i < s.ownCount; ++i) {
            const Frame3 frame = frameOf(s.own[i], box);
            Trace edge;
            edge.points = {{frame.x[0], frame.y[0]},
                           {frame.x[1], frame.y[1]},
                           {frame.x[1] + frame.x[2] - frame.x[0], frame.y[1] + frame.y[2] - frame.y[0]},
                           {frame.x[2], frame.y[2]},
                           {frame.x[0], frame.y[0]}};
            edge.fades = false;
            edge.strength = 0.9f;
            edge.red = kFrameColours[i][0];
            edge.green = kFrameColours[i][1];
            edge.blue = kFrameColours[i][2];
            out.lines.push_back(edge);
        }
    }

    // A corner dragged: the first of a frame's three takes the whole frame with it, the others
    // reshape it.
    void handleMoved(Scene& scene, int which, double x, double y) const override {
        const Settings s = settingsOf(scene);
        if (s.kind == kCornersGame) {
            // A corner of the Corners game goes where it is taken, as far as a corner may.
            if (which < 0 || which >= s.corners || !std::isfinite(x) || !std::isfinite(y)) return;
            placeCorners(scene, s);
            scene.params[cornerId(which, 'x')] = within(x, -kFurthestCorner, kFurthestCorner, 0.0);
            scene.params[cornerId(which, 'y')] = within(y, -kFurthestCorner, kFurthestCorner, 0.0);
            return;
        }
        if (s.kind == kOwnCurve) {
            // A bend of the curve goes where it is taken, while the two stretches that meet at
            // it are long enough to be seen and short enough to be moves; past that, to the
            // nearest place where they are, so that a bend held at its limit still follows the
            // pointer round.
            if (which < 0 || which >= s.bends || !std::isfinite(x) || !std::isfinite(y)) return;
            double beforeX = 0.0, beforeY = 0.0, afterX = 0.0, afterY = 0.0;
            curvePoint(s, which, beforeX, beforeY);
            curvePoint(s, which + 2, afterX, afterY);
            x = within(x, -kFurthestBend, kFurthestBend, 0.0);
            y = within(y, -kFurthestBend, kFurthestBend, 0.0);
            if (!bendWithinReach(beforeX, beforeY, afterX, afterY, x, y)) return;
            scene.params[bendId(which, 'x')] = x;
            scene.params[bendId(which, 'y')] = y;
            return;
        }
        if (s.kind != kOwnGame || which < 0 || which >= 3 * s.ownCount || !std::isfinite(x) || !std::isfinite(y)) return;
        const Box box = boxOf(scene);
        const double cx = (box.left + box.right) * 0.5, cy = (box.bottom + box.top) * 0.5;
        const double reachX = kFurthestFrame * (box.right - box.left), reachY = kFurthestFrame * (box.top - box.bottom);
        x = std::min(std::max(x, cx - reachX), cx + reachX);
        y = std::min(std::max(y, cy - reachY), cy + reachY);
        const int move = which / 3;
        Move dragged = moveOnto(frameDragged(frameOf(s.own[move], box), box, which % 3, x, y), box);
        dragged.chance = s.own[move].chance;
        putOwn(scene, move, dragged);
        if (which % 3 != 0) sizeChances(scene, s.ownCount);  // (its size has changed)
    }

    // The wheel rolled over a corner: its frame grows or shrinks about its first corner (the
    // one that moves it whole), or with Shift turns about it. It grows no larger than a move
    // may stretch things; and where growing or turning would take a corner further off than a
    // frame may be dragged, or shrinking would take the frame to next to nothing, it stays
    // as it is.
    bool handleRolled(Scene& scene, int which, double notches, bool turning) const override {
        const Settings s = settingsOf(scene);
        if (s.kind != kOwnGame || which < 0 || which >= 3 * s.ownCount || !std::isfinite(notches)) return false;
        const Box box = boxOf(scene);
        const double cx = (box.left + box.right) * 0.5, cy = (box.bottom + box.top) * 0.5;
        const double reachX = kFurthestFrame * (box.right - box.left), reachY = kFurthestFrame * (box.top - box.bottom);
        const int move = which / 3;
        const Frame3 frame = frameOf(s.own[move], box);
        const double angle = turning ? notches * kRollTurns * kPi / 180.0 : 0.0;
        double by = turning ? 1.0 : std::pow(kRollGrows, notches);
        // (A move may stretch things only so far: the frame grows up to that and stops.)
        const double stretch = stretchOf(s.own[move]);
        if (by > 1.0 && stretch > 0.0) by = std::max(std::min(by, kMostStretch * (1.0 - 1e-9) / stretch), 1.0);
        const double cosine = std::cos(angle), sine = std::sin(angle);
        Frame3 rolled = frame;
        double longest = 0.0;
        for (int corner = 1; corner < 3; ++corner) {
            const double sideX = frame.x[corner] - frame.x[0], sideY = frame.y[corner] - frame.y[0];
            rolled.x[corner] = frame.x[0] + (sideX * cosine - sideY * sine) * by;
            rolled.y[corner] = frame.y[0] + (sideX * sine + sideY * cosine) * by;
            // (No further out than a frame may go. One dragged out past that already, by its
            // first corner, may still come back in.)
            const double outX = std::fabs(rolled.x[corner] - cx), outY = std::fabs(rolled.y[corner] - cy);
            if ((outX > reachX && outX > std::fabs(frame.x[corner] - cx)) || (outY > reachY && outY > std::fabs(frame.y[corner] - cy)))
                return true;
            longest = std::max(longest, std::hypot(rolled.x[corner] - frame.x[0], rolled.y[corner] - frame.y[0]));
        }
        if (by < 1.0 && longest < kSmallestFrame * std::max(box.right - box.left, box.top - box.bottom)) return true;
        Move made = moveOnto(rolled, box);
        made.chance = s.own[move].chance;
        putOwn(scene, move, made);
        if (!turning) sizeChances(scene, s.ownCount);  // (its size has changed)
        return true;
    }

    // A corner right-clicked: its frame is taken out of the game, unless only two are left.
    bool handleRemoved(Scene& scene, int which) const override {
        const Settings s = settingsOf(scene);
        if (s.kind == kCornersGame) {
            // A corner of the Corners game is taken away, unless only three are left; the rest
            // stay where they are.
            if (which < 0 || which >= s.corners || s.corners <= 3) return false;
            placeCorners(scene, s);
            for (int k = which; k + 1 < s.corners; ++k)
                for (const char axis : {'x', 'y'}) scene.params[cornerId(k, axis)] = scene.param(cornerId(k + 1, axis), 0.0);
            scene.params["corners"] = s.corners - 1;
            scene.params["placedCount"] = s.corners - 1;
            return true;
        }
        if (s.kind == kOwnCurve) {
            // A bend of the curve is taken out, and the line goes straight from the one before
            // it to the one after: unless it is the last bend, or that would be too long a
            // stretch to be a move, or too short a one to be seen.
            if (which < 0 || which >= s.bends || s.bends <= kFewestBends) return false;
            double beforeX = 0.0, beforeY = 0.0, afterX = 0.0, afterY = 0.0;
            curvePoint(s, which, beforeX, beforeY);
            curvePoint(s, which + 2, afterX, afterY);
            const double joined = std::hypot(afterX - beforeX, afterY - beforeY);
            if (joined > kLongestStretch || joined < kShortestStretch) return false;
            for (int i = which; i + 1 < s.bends; ++i) {
                scene.params[bendId(i, 'x')] = s.bendX[i + 1];
                scene.params[bendId(i, 'y')] = s.bendY[i + 1];
            }
            scene.params["bends"] = s.bends - 1;
            return true;
        }
        if (s.kind != kOwnGame || which < 0 || which >= 3 * s.ownCount || s.ownCount <= kFewestOwnMoves) return false;
        for (int i = which / 3; i + 1 < s.ownCount; ++i) putOwn(scene, i, s.own[i + 1]);
        putOwn(scene, s.ownCount - 1, noMove());
        scene.params["ownCount"] = s.ownCount - 1;
        sizeChances(scene, s.ownCount - 1);
        return true;
    }

    // Whether the scene's game can be taken over as it stands: no more moves than a game of
    // the user's own may have, and no rule about which may follow which (frames cannot say that).
    static bool canBeOwned(const Game& game) { return game.count >= kFewestOwnMoves && game.count <= kMostOwnMoves && game.barred == 0; }

    // ---- The game played slowly: one point's jumps, drawn over the picture ----
    ProbeTools probeTools(const Scene& scene) const override {
        ProbeTools tools;
        tools.overlay = "Jumps of one point";
        tools.overlayNow = scene.param("playing", 0.0) >= 0.5;
        tools.plainPlaces = true;
        return tools;
    }

    void overlay(const Scene& scene, const Probe& probe, Overlay& out) const override {
        out = Overlay{};
        if (!std::isfinite(probe.x) || !std::isfinite(probe.y)) return;
        const Game game = gameOf(ruleOf(gameFor(settingsOf(scene)), false));
        const int jumps = wholeOf(scene, "jumps", 0, kMostJumps, 12);
        // The dice fall the same way wherever the point starts: so two starting places can be seen
        // to be brought together, jump by jump.
        Player player;
        player.x = probe.x;
        player.y = probe.y;
        if (scene.param("playing", 0.0) >= 0.5 && !probe.held) {
            // Played slowly, the game is not about the pointer (which is likely on the button that
            // started it): it begins in the middle of where the picture will be, unless a point is held.
            const Measured& m = measured(ruleOf(game, false));
            player.x = m.finite ? (m.left + m.right) * 0.5 : 0.0;
            player.y = m.finite ? (m.bottom + m.top) * 0.5 : 0.0;
        }
        const Point2D start{player.x, player.y};
        std::vector<Point2D> places;
        places.reserve(static_cast<size_t>(jumps) + 1);
        places.push_back({player.x, player.y});
        for (int i = 0; i < jumps; ++i) {
            play(game, player);
            if (!std::isfinite(player.x) || !std::isfinite(player.y)) break;
            places.push_back({player.x, player.y});
        }
        // The latest few jumps as lines, the newest first (and so boldest); the ones before as dots.
        const int lines = jumps <= kFollowable ? kJoined : std::max(kJoinedAtLeast, kJoined - (jumps - kFollowable) / 15);
        const size_t joined = std::min(places.size(), static_cast<size_t>(lines) + 1);
        for (size_t i = 0; i < joined; ++i) out.path.push_back(places[places.size() - 1 - i]);
        for (size_t i = 1; i + joined < places.size(); ++i) out.dots.push_back(places[i]);
        out.marks.push_back(start);
        // The places a jump can be towards, in the Corners game.
        if (game.corners > 0) {
            const Settings s = settingsOf(scene);
            Settings still = s;
            still.jump = 1.0;  // a jump all the way lands on the place itself
            still.twist = 0.0;
            const Game places2 = gameFor(still);
            for (int i = 0; i < places2.count; ++i) out.marks.push_back({places2.moves[i].e, places2.moves[i].f});
        }
    }

    void pressed(Scene& scene, const std::string& button) const override {
        if (button == "own") {
            // The game in hand becomes the user's own: the same moves, now each a frame, and
            // the box round the picture as it is now for the frames to be copies of.
            const Settings s = settingsOf(scene);
            const RuleConstants rule = ruleOf(gameFor(s), false);
            const Game game = gameOf(rule);
            if (s.kind == kOwnGame || !canBeOwned(game)) return;
            const Measured& m = measured(rule);
            if (!m.finite || !(m.right - m.left >= 1e-3) || !(m.top - m.bottom >= 1e-3)) return;
            for (int i = 0; i < kMostOwnMoves; ++i) putOwn(scene, i, i < game.count ? game.moves[i] : noMove());
            scene.params["ownCount"] = game.count;
            scene.params["ownLeft"] = m.left;
            scene.params["ownRight"] = m.right;
            scene.params["ownBottom"] = m.bottom;
            scene.params["ownTop"] = m.top;
            scene.params["game"] = kOwnGame;
            // (It opens on its frames, whatever was being shaped before it was taken over.)
            scene.params["ownStay"] = 0.0;
            return;
        }
        if (button == "frame") {
            const Settings s = settingsOf(scene);
            if (s.kind != kOwnGame || s.ownCount >= kMostOwnMoves) return;
            putOwn(scene, s.ownCount, addedMove(boxOf(scene), s.own, s.ownCount));
            scene.params["ownCount"] = s.ownCount + 1;
            sizeChances(scene, s.ownCount + 1);
            scene.params["ownStay"] = 1.0;  // (see firstView)
            return;
        }
        if (button == "bend") {
            // One more bend in the curve's line: in the middle of its longest stretch, and out
            // to the left of it by a quarter of its length, so that it can be seen for a bend.
            const Settings s = settingsOf(scene);
            if (s.kind != kOwnCurve || s.bends >= kMostBends) return;
            int longest = 0;
            for (int i = 1; i < stretchesOf(s); ++i)
                if (stretchLength(s, i) > stretchLength(s, longest)) longest = i;
            double px = 0.0, py = 0.0, qx = 0.0, qy = 0.0;
            curvePoint(s, longest, px, py);
            curvePoint(s, longest + 1, qx, qy);
            for (int i = s.bends; i > longest; --i) {
                scene.params[bendId(i, 'x')] = s.bendX[i - 1];
                scene.params[bendId(i, 'y')] = s.bendY[i - 1];
            }
            scene.params[bendId(longest, 'x')] = (px + qx) * 0.5 - (qy - py) * 0.25;
            scene.params[bendId(longest, 'y')] = (py + qy) * 0.5 + (qx - px) * 0.25;
            scene.params["bends"] = s.bends + 1;
            scene.params["ownStay"] = 1.0;  // (see firstView)
            return;
        }
        if (button == "ring") {  // the corners back where the ring has them
            scene.params["placed"] = 0.0;
            return;
        }
        if (button != "play") return;
        if (scene.param("playing", 0.0) >= 0.5) {  // pressed again: enough, show the picture
            scene.params["playing"] = 0.0;
            scene.params["picture"] = 1.0;
            return;
        }
        scene.params["playing"] = 1.0;
        scene.params["played"] = 0.0;
        scene.params["jumps"] = 0.0;
        scene.params["picture"] = 0.0;
    }

    bool animate(Scene& scene, double seconds) override {
        if (scene.param("playing", 0.0) < 0.5 || !(seconds > 0.0)) return false;
        double played = scene.param("played", 0.0);
        const double jumps = scene.param("jumps", 0.0);
        if (std::floor(played) != jumps) played = jumps;  // the slider was moved meanwhile: carry on from there
        played += std::min(seconds, 0.1) * (kSlowest + kSpeedsUp * played);
        if (played >= kMostJumps) {
            // That is as many as are drawn one by one. The picture is what billions more give.
            played = kMostJumps;
            scene.params["playing"] = 0.0;
            scene.params["picture"] = 1.0;
        }
        scene.params["played"] = played;
        scene.params["jumps"] = std::floor(played);
        return true;
    }

    Readout readout(const Scene& scene) const override {
        Readout readout;
        const CountCanvas& canvas = canvases_[0];
        // (With the picture hidden, the jumps that count are the few drawn one by one.)
        if (canvas.points() > 0.0 && scene.param("picture", 1.0) >= 0.5)
            readout.lines.push_back(plainNumber(canvas.points()) + (canvas.points() < canvas.wanted() ? " jumps so far." : " jumps."));
        const Settings s = settingsOf(scene);
        if (s.kind == kCornersGame) {
            // (Three corners are the fewest: a right-click then takes none away.)
            const std::string drag =
                s.placed ? "The corners are where you put them. Drag one to move it" : "Drag a corner and it goes where you take it";
            const char* const click = s.placed ? "; a right-click takes it away." : "; a right-click takes one away.";
            readout.lines.push_back(drag + (s.corners > 3 ? click : "."));
        }
        if (s.kind == kOwnCurve) {
            const double dimension = curveDimension(s);
            char text[240];
            if (dimension <= 2.0)
                std::snprintf(text, sizeof text,
                              "%d stretches, each a small copy of the whole curve. Its dimension is %.2f if the copies keep clear of "
                              "each other, and no more than that if they do not.",
                              stretchesOf(s), dimension);
            else
                std::snprintf(text, sizeof text,
                              "%d stretches, each a small copy of the whole curve. They are too long for the copies to keep clear of "
                              "each other: its dimension is no more than a plane's 2.",
                              stretchesOf(s));
            readout.lines.push_back(text);
            readout.lines.push_back(s.bends > kFewestBends ? "Drag a bend of the line to move it; a right-click takes it out."
                                                           : "Drag the bend of the line to move it.");
        }
        if (s.kind == kOwnGame)
            readout.lines.push_back(
                "Each frame is one move: where it puts the whole picture. Drag a frame by its larger corner, or reshape "
                "it by the two smaller ones. Roll the wheel over a corner (or hold + or -) to make the frame larger or smaller, and with "
                "Shift held to turn it; a right-click takes it away.");
        else if (!canBeOwned(gameFor(s)))
            readout.lines.push_back("Make it my own needs a game of eight moves or fewer, with no rule.");
        else if ((s.kind == kCornersGame && s.placed) || s.kind == kOwnCurve) {
            // (Corners all level with each other or all one above the other, or a curve whose
            // line has been pulled straight: no box to frame.)
            const Measured& m = measured(ruleOf(gameFor(s), false));
            if (!m.finite || !(m.right - m.left >= 1e-3) || !(m.top - m.bottom >= 1e-3))
                readout.lines.push_back("Make it my own needs a picture with some width and some height.");
        }
        return readout;
    }

    Drawn render(RenderContext& context, const Scene& scene, const Frame& frame) override {
        RuleConstants rule{};
        CountJob job = jobFor(context, scene, rule, frame.height);
        // The dark is for watching one point's jumps on, in the window. A picture going to a file is
        // of the picture, and in ambient mode nobody is playing.
        job.hidden = scene.param("picture", 1.0) < 0.5 && frame.surface != Frame::kExportSurface && !frame.unhurried;
        return canvases_[frame.surface >= 0 && frame.surface < Frame::kSurfaces ? frame.surface : 0].render(context, job, scene.view,
                                                                                                            scene.colour, frame);
    }

    // For the tests: how busy each pixel is, against an even spread of the points over the part of
    // its box that the picture fills, once the picture is finished.
    bool renderField(RenderContext& context, const Scene& scene, int width, int height, std::vector<float>& field, int) override {
        RuleConstants rule{};
        const CountJob job = jobFor(context, scene, rule, height);
        return canvases_[Frame::kExportSurface].field(context, job, scene.view, width, height, field);
    }

private:
    // What playing a game for a while says about it (how big its picture is, above all). Kept from
    // one frame to the next, since a slider held still asks every frame; the last few are kept, since
    // the window and a picture being saved may be of different games, and ask turn and turn about.
    const Measured& measured(const RuleConstants& rule) const {
        for (const Kept& kept : measured_)
            if (kept.known && sameGame(kept.rule, rule)) return kept.measured;
        Kept& kept = measured_[nextMeasured_];
        nextMeasured_ = (nextMeasured_ + 1) % measured_.size();
        kept.measured = measure(gameOf(rule));
        kept.rule = rule;
        kept.known = true;
        return kept.measured;
    }

    // The picture of a scene, as CountCanvas is asked for it. `rule` is filled in and must outlive the job.
    CountJob jobFor(RenderContext& context, const Scene& scene, RuleConstants& rule, int pictureHeight) {
        if (library_ != &context.shaders) {  // first use: fetch the shader
            library_ = &context.shaders;
            step_ = context.shaders.pixel("modules/chaosgame/step.hlsl");
        }
        const int colourBy = wholeOf(scene, "colourBy", 0, 2, 0);
        rule = ruleOf(gameFor(settingsOf(scene)), colourBy == 2);
        const Measured& m = measured(rule);
        CountJob job;
        job.step = step_;
        job.rule = &rule;
        job.ruleBytes = sizeof(rule);
        const double shrink = leastShrink(gameOf(rule));
        job.settlingPasses =
            shrink > 0.0 && shrink < 1.0
                ? std::min(std::max(static_cast<int>(std::ceil(std::log(kSettledWithin) / std::log(shrink))), kFewestSettlingPasses),
                           kMostSettlingPasses)
                : kMostSettlingPasses;
        // "Spread evenly" is over the part of the box that the picture fills: a thin curve in a big
        // box would otherwise be all at full brightness, and take far more points than it needs.
        // How much it fills goes by how finely it is looked at: the grid the picture was measured on
        // had squares a 48th of the box, and a picture's pixels are far smaller. A fractal fills less
        // and less of its box the finer the squares, by the squares' size to the power of what its
        // dimension is short of 2. Allowing for that keeps a picture as bright close up as from afar.
        const double wide = m.finite ? std::max(m.right - m.left, 0.05) : 2.0, tall = m.finite ? std::max(m.top - m.bottom, 0.05) : 2.0;
        const double fill = m.finite ? std::min(std::max(m.fill, 0.02), 1.0) : 1.0;
        const double pixel = scene.view.height / std::max(pictureHeight, 1), square = std::sqrt(wide * tall) / 48.0;
        const double finer = std::min(std::max(pixel / square, 1e-6), 1.0);
        job.boxArea = wide * tall * fill * std::pow(finer, 2.0 - dimensionFrom(fill));
        job.tagUnit = std::max(static_cast<double>(rule.moves), 1.0);  // the moves' numbers, spread along the palette
        job.brightness = kLift * scene.param("brightness", 1.0);
        job.colourByTag = colourBy != 0;
        return job;
    }

    void buildParams() {
        ParamSpec game;
        game.id = "game";
        game.label = "Game";
        game.help =
            "Which moves the point has to choose from. Corners is the game as it is usually told; the others are the same "
            "game with moves that draw a particular shape.";
        game.kind = ParamSpec::Kind::Choice;
        game.choices = {"Corners",      "Barnsley's fern", "Dragon curve",       "L\xC3\xA9vy's C curve",
                        "Koch's curve", "One of your own", "A curve of your own"};
        game.highest = kGames - 1;
        game.resetsView = true;
        params_.push_back(game);

        const auto only = [](ParamSpec spec, int kind) {
            spec.showWith = "game";
            spec.showWithValue = kind;
            return spec;
        };

        ParamSpec corners;
        corners.id = "corners";
        corners.label = "Corners";
        corners.help =
            "How many corners there are to jump towards. They are evenly spaced round a circle, until one is dragged somewhere "
            "else.";
        corners.kind = ParamSpec::Kind::Whole;
        corners.lowest = 3;
        corners.highest = kMostCorners;
        corners.start = 3;
        params_.push_back(only(corners, kCornersGame));

        ParamSpec ring;
        ring.id = "ring";
        ring.label = "Back in a ring";
        ring.help = "Puts the corners back evenly round a circle, after they have been dragged about.";
        ring.kind = ParamSpec::Kind::Button;
        ring.showAlso = "placed";
        ring.showAlsoValue = 1.0;
        params_.push_back(only(ring, kCornersGame));

        ParamSpec jump;
        jump.id = "jump";
        jump.label = "Jump";
        jump.help =
            "How far the point goes each time, as a share of the way to the corner it picked: 0.5 is half-way. Above 1 it "
            "overshoots the corner.";
        jump.lowest = 0.1;
        jump.highest = 1.9;
        jump.start = 0.5;
        params_.push_back(only(jump, kCornersGame));

        ParamSpec rule;
        rule.id = "rule";
        rule.label = "Rule";
        rule.help =
            "Which corner may be picked after which. Barring some gives quite other pictures, above all with four corners "
            "or more. (A rule that would leave fewer than two corners to pick from is not applied.)";
        rule.kind = ParamSpec::Kind::Choice;
        rule.choices = {"Any corner", "Not the same one twice", "Not the next one round", "Not the one two round", "Not a neighbour"};
        rule.highest = kRules - 1;
        params_.push_back(only(rule, kCornersGame));

        ParamSpec extras;
        extras.id = "extras";
        extras.label = "Also aim at";
        extras.help = "More places for the point to jump towards. The rule above is about corners only: these may always be picked.";
        extras.kind = ParamSpec::Kind::Choice;
        extras.choices = {"Nothing", "The centre", "The middle of each side", "Both"};
        extras.highest = kExtrasChoices - 1;
        params_.push_back(only(extras, kCornersGame));

        ParamSpec twist;
        twist.id = "twist";
        twist.label = "Twist";
        twist.help =
            "The point is swung this many degrees round the corner as it jumps towards it. A little gives the picture spiral arms.";
        twist.lowest = -180.0;
        twist.highest = 180.0;
        twist.start = 0.0;
        params_.push_back(only(twist, kCornersGame));

        ParamSpec curl;
        curl.id = "fernCurl";
        curl.label = "Curl";
        curl.help = "How much each frond is turned from the one below it. At 0 the fern stands straight; Barnsley's own is 0.04.";
        curl.lowest = -0.3;
        curl.highest = 0.3;
        curl.start = 0.04;
        params_.push_back(only(curl, kFern));

        ParamSpec dragon;
        dragon.id = "dragonAngle";
        dragon.label = "Fold";
        dragon.help =
            "The angle, in degrees, at which the two halves of the curve leave its ends. 45 is the dragon; less, and the "
            "folds no longer close up.";
        dragon.lowest = 5.0;
        dragon.highest = 58.0;
        dragon.start = 45.0;
        params_.push_back(only(dragon, kDragon));

        ParamSpec levy = dragon;
        levy.id = "levyAngle";
        levy.help = "The angle, in degrees, at which the two halves of the curve leave its ends. 45 is L\xC3\xA9vy's curve.";
        params_.push_back(only(levy, kLevy));

        ParamSpec koch;
        koch.id = "kochAngle";
        koch.label = "Tent";
        koch.help =
            "How steeply the sides of the tent on the middle of each stretch rise, in degrees. 60 is Koch's curve; near 90 "
            "the curve all but fills a triangle.";
        koch.lowest = 5.0;
        koch.highest = 88.0;
        koch.start = 60.0;
        params_.push_back(only(koch, kKoch));

        ParamSpec own;
        own.id = "own";
        own.label = "Make it my own";
        own.help =
            "Takes this game over as it stands. Each of its moves becomes a frame laid over the picture, showing where that move "
            "puts the whole of it, and the frames can then be dragged about and reshaped.";
        own.kind = ParamSpec::Kind::Button;
        own.showWith = "game";
        own.showWithValue = kOwnGame;
        own.showWithout = true;
        params_.push_back(own);

        ParamSpec frame;
        frame.id = "frame";
        frame.label = "Add a frame";
        frame.help = "One more move, as a frame half the size of the picture. There can be up to eight.";
        frame.kind = ParamSpec::Kind::Button;
        params_.push_back(only(frame, kOwnGame));

        ParamSpec bend;
        bend.id = "bend";
        bend.label = "Add a bend";
        bend.help = "One more bend in the line, in the middle of its longest stretch. There can be up to seven.";
        bend.kind = ParamSpec::Kind::Button;
        params_.push_back(only(bend, kOwnCurve));

        ParamSpec brightness;
        brightness.id = "brightness";
        brightness.label = "Brightness";
        brightness.help = "How bright the places are that the point seldom lands in. The busiest are bright whatever this is.";
        brightness.lowest = 0.1;
        brightness.highest = 10.0;
        brightness.start = 1.0;
        brightness.logarithmic = true;
        params_.push_back(brightness);

        ParamSpec colourBy;
        colourBy.id = "colourBy";
        colourBy.label = "Colour by";
        colourBy.help =
            "What the colours show. How often: the palette runs from the places seldom landed in to the busiest. The last "
            "move: each place has the colour of the move that brought the point there, which shows the picture to be made "
            "of small copies of itself, one to a move. The last few moves: the moves before count too, each half as much as "
            "the one after it.";
        colourBy.kind = ParamSpec::Kind::Choice;
        colourBy.choices = {"How often", "The last move", "The last few moves"};
        colourBy.highest = 2.0;
        params_.push_back(colourBy);

        ParamSpec picture;
        picture.id = "picture";
        picture.label = "Show the picture";
        picture.help = "Off, there is only the dark, for watching one point's jumps on (tick Jumps of one point, below).";
        picture.kind = ParamSpec::Kind::Toggle;
        picture.start = 1.0;
        picture.aboutView = true;
        params_.push_back(picture);

        ParamSpec jumps;
        jumps.id = "jumps";
        jumps.label = "Jumps shown";
        jumps.help =
            "With Jumps of one point ticked: how many of the point's jumps are drawn, from where the pointer is. The latest "
            "are joined by lines.";
        jumps.kind = ParamSpec::Kind::Whole;
        jumps.lowest = 0;
        jumps.highest = kMostJumps;
        jumps.start = 12;
        jumps.aboutView = true;
        params_.push_back(jumps);

        ParamSpec play;
        play.id = "play";
        play.label = "Play it slowly";
        play.help =
            "Plays the game with one point from the start, on the dark: a jump at a time, then faster, until there are too many "
            "to follow and the whole picture is shown. Press again to stop.";
        play.kind = ParamSpec::Kind::Button;
        params_.push_back(play);

        // Kept in the scene with no control of their own: whether the game is being played slowly,
        // and how far it has got (a clock: the jumps shown are its whole part).
        ParamSpec playing;
        playing.id = "playing";
        playing.label = "Being played slowly";
        playing.kind = ParamSpec::Kind::Toggle;
        playing.hidden = true;
        playing.aboutView = true;
        params_.push_back(playing);
        ParamSpec played;
        played.id = "played";
        played.label = "Played so far";
        played.highest = kMostJumps;
        played.hidden = true;
        played.aboutView = true;
        params_.push_back(played);

        // A game of the user's own: how many moves, each move's six numbers, and the box the
        // frames are copies of. It starts as the fern.
        Settings fern;
        fern.kind = kFern;
        const RuleConstants fernRule = ruleOf(gameFor(fern), false);
        const Game fernGame = gameOf(fernRule);
        const Measured fernBox = measure(fernGame);
        ParamSpec ownCount;
        ownCount.id = "ownCount";
        ownCount.label = "Frames";
        ownCount.kind = ParamSpec::Kind::Whole;
        ownCount.lowest = kFewestOwnMoves;
        ownCount.highest = kMostOwnMoves;
        ownCount.start = fernGame.count;
        ownCount.hidden = true;
        params_.push_back(ownCount);
        for (int i = 0; i < kMostOwnMoves; ++i) {
            const Move m = i < fernGame.count ? fernGame.moves[i] : Move{};
            const double numbers[] = {m.a, m.b, m.c, m.d, m.e, m.f, i < fernGame.count ? m.chance : 0.0};
            for (int n = 0; n < kOwnNumberCount; ++n) {
                ParamSpec number;
                number.id = ownId(i, kOwnNumbers[n]);
                number.label = "Frame " + std::to_string(i + 1) + ", " + kOwnNumbers[n];
                number.lowest = n == 6 ? 0.0 : (n < 4 ? -1.0 : -1000.0);
                number.highest = n < 4 ? 1.0 : 1000.0;
                number.start = numbers[n];
                number.hidden = true;
                params_.push_back(number);
            }
        }
        const char* const sides[] = {"ownLeft", "ownRight", "ownBottom", "ownTop"};
        const double starts[] = {fernBox.left, fernBox.right, fernBox.bottom, fernBox.top};
        for (int n = 0; n < 4; ++n) {
            ParamSpec side;
            side.id = sides[n];
            side.label = "The frames' box";
            side.lowest = -1000.0;
            side.highest = 1000.0;
            side.start = starts[n];
            side.hidden = true;
            params_.push_back(side);
        }
        // The Corners game's corners, once one has been put somewhere by hand: that they have
        // been, how many the scene holds places for, and the places.
        ParamSpec placed;
        placed.id = "placed";
        placed.label = "Corners put by hand";
        placed.kind = ParamSpec::Kind::Toggle;
        placed.hidden = true;
        params_.push_back(placed);
        ParamSpec placedCount;
        placedCount.id = "placedCount";
        placedCount.label = "Corners put by hand: how many";
        placedCount.kind = ParamSpec::Kind::Whole;
        placedCount.highest = kMostCorners;
        placedCount.hidden = true;
        params_.push_back(placedCount);
        for (int k = 0; k < kMostCorners; ++k)
            for (const char axis : {'x', 'y'}) {
                ParamSpec place;
                place.id = cornerId(k, axis);
                place.label = place.id;
                place.lowest = -kFurthestCorner;
                place.highest = kFurthestCorner;
                place.hidden = true;
                params_.push_back(place);
            }

        // A curve of the user's own: how many bends its line has, and where they are.
        ParamSpec bends;
        bends.id = "bends";
        bends.label = "Bends in the curve's line";
        bends.kind = ParamSpec::Kind::Whole;
        bends.lowest = kFewestBends;
        bends.highest = kMostBends;
        bends.start = Settings{}.bends;
        bends.hidden = true;
        params_.push_back(bends);
        for (int i = 0; i < kMostBends; ++i)
            for (const char axis : {'x', 'y'}) {
                ParamSpec place;
                place.id = bendId(i, axis);
                place.label = place.id;
                place.lowest = -kFurthestBend;
                place.highest = kFurthestBend;
                place.start = axis == 'x' ? Settings{}.bendX[i] : Settings{}.bendY[i];
                place.hidden = true;
                params_.push_back(place);
            }

        // A frame or a bend has just been added: the view stays where it is (firstView).
        // Forgotten, like everything about the view, when another game is picked.
        ParamSpec ownStay;
        ownStay.id = "ownStay";
        ownStay.label = "Keep the view";
        ownStay.kind = ParamSpec::Kind::Toggle;
        ownStay.hidden = true;
        ownStay.aboutView = true;
        params_.push_back(ownStay);
    }

    ModuleInfo info_{"chaosgame", "The chaos game",
                     "A point jumps towards a corner picked by dice, millions of times. The picture is where it has landed."};
    std::vector<ParamSpec> params_;

    struct Kept {
        bool known = false;
        RuleConstants rule;
        Measured measured;
    };
    mutable std::array<Kept, 4> measured_;
    mutable size_t nextMeasured_ = 0;

    CountCanvas canvases_[Frame::kSurfaces];
    const ShaderLibrary* library_ = nullptr;
    PixelShader* step_ = nullptr;
};

}  // namespace
}  // namespace uc::modules::chaosgame

namespace uc::modules {

void register_chaosgame(ModuleRegistry& registry) {
    registry.add(std::make_unique<chaosgame::ChaosGameModule>());
}

}  // namespace uc::modules
