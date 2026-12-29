// Fractal flames: the chaos game with its moves bent, shown on a scale that lets the faint parts be
// seen beside the bright, and coloured by the way the point came.
//
// Flame.h has the sums (plain arithmetic, tested on the processor), and step.hlsl is the same sums
// for the graphics card. Keeping a million points, moving them on, counting them into a picture and
// colouring the counts is Kit's CountCanvas; this file joins the two to the app. A scene holds the
// whole flame: every move's numbers are settings, most of them with no control of their own.
#include "Flame.h"

#include "kit/CountCanvas.h"
#include "kit/Module.h"
#include "kit/Words.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace uc::modules::flames {
namespace {

// A flame is taken to be about this thin (2: it fills its box; 1: a plain line), for how closely it
// may be looked at.
const double kDimension = 1.7;
// The widest a move's plain numbers go.
const double kWidest = 4.0;
const int kMostSymmetry = 8;
// Left to turn by itself, a flame goes this many degrees round a second: once round in a minute.
const double kDegreesASecond = 6.0;
// ...and a flame turned no further than this from the one a canvas last drew is near enough to it
// for the points to be carried on.
const double kCarriedTurn = 2.0;

// The moves' triangles, shown while the flame is shaped by hand: each in a colour of its own.
const float kTriangleColours[kMostMoves][3] = {
    {1.0f, 0.78f, 0.35f}, {0.45f, 0.85f, 1.0f}, {1.0f, 0.5f, 0.55f}, {0.6f, 1.0f, 0.6f}, {0.85f, 0.65f, 1.0f}};
// A lesser corner that would lie on its triangle's first corner is shown this far from it, as a
// share of the view's height (about twice a handle's width in the window).
const double kCornersApart = 0.022;
// A move added by hand: its triangle's sides as a share of the view's height, and the least and
// the most they are (a move as large as the plane it works on brings nothing together).
const double kAddedShare = 0.25, kAddedLeast = 0.02, kAddedMost = 0.6;
// The wheel over a corner: each notch makes its triangle this much larger, or with Shift turns
// it this many degrees. A triangle is not made smaller than kSmallestSide along its longer side.
const double kRollGrows = 1.08, kRollTurns = 5.0, kSmallestSide = 0.01;
// While a flame is shaped by hand its picture is taken to reach no further than this from the
// middle, for where the view opens and how far in and out it may go: a move dragged out of
// shape can send the points flying, and the view must not go after them.
const double kShapedReach = 10.0;

// Must match the Rule buffer in step.hlsl.
struct RuleConstants {
    float turns[kMostMoves][4];
    float shifts[kMostMoves][4];
    float bends[kMostMoves][4];
    float bend;
    uint32_t symmetry;
    uint32_t mirrored;
    uint32_t spare;
};

double within(double value, double lowest, double highest, double otherwise) {
    if (!(value >= lowest)) return std::isfinite(value) ? lowest : otherwise;
    return value <= highest ? value : highest;
}

int wholeOf(const Scene& scene, const std::string& id, int lowest, int highest, int otherwise) {
    return static_cast<int>(std::floor(within(scene.param(id, otherwise), lowest, highest, otherwise) + 0.5));
}

// The id of one of a move's settings: m1a, m3chance.
std::string moveId(int move, const char* what) {
    return "m" + std::to_string(move + 1) + what;
}

// The flame a scene holds: every number kept in range, whatever the scene says.
Flame flameOf(const Scene& scene) {
    const Flame& opening = openingFlame();
    const auto number = [&](const std::string& id, double lowest, double highest, double otherwise) {
        return within(scene.param(id, otherwise), lowest, highest, otherwise);
    };
    Flame flame;
    for (int i = 0; i < kMostMoves; ++i) {
        Move& move = flame.moves[i];
        const Move& start = opening.moves[i];
        move.a = number(moveId(i, "a"), -kWidest, kWidest, start.a);
        move.b = number(moveId(i, "b"), -kWidest, kWidest, start.b);
        move.c = number(moveId(i, "c"), -kWidest, kWidest, start.c);
        move.d = number(moveId(i, "d"), -kWidest, kWidest, start.d);
        move.e = number(moveId(i, "e"), -kWidest, kWidest, start.e);
        move.f = number(moveId(i, "f"), -kWidest, kWidest, start.f);
        move.chance = number(moveId(i, "chance"), 0.0, 1.0, start.chance);
        move.colour = number(moveId(i, "colour"), 0.0, 1.0, start.colour);
        move.first = wholeOf(scene, moveId(i, "first"), 0, kVariations - 1, start.first);
        move.second = wholeOf(scene, moveId(i, "second"), 0, kVariations - 1, start.second);
        move.mix = number(moveId(i, "mix"), 0.0, 1.0, start.mix);
    }
    flame.bend = number("bend", 0.0, 1.0, 1.0);
    flame.turn = number("turn", 0.0, 360.0, 0.0);
    flame.symmetry = wholeOf(scene, "symmetry", 1, kMostSymmetry, 1);
    flame.mirrored = scene.param("mirrored", 0.0) >= 0.5;
    return flame;
}

void keep(Scene& scene, const Flame& flame) {
    for (int i = 0; i < kMostMoves; ++i) {
        const Move& move = flame.moves[i];
        scene.params[moveId(i, "a")] = move.a;
        scene.params[moveId(i, "b")] = move.b;
        scene.params[moveId(i, "c")] = move.c;
        scene.params[moveId(i, "d")] = move.d;
        scene.params[moveId(i, "e")] = move.e;
        scene.params[moveId(i, "f")] = move.f;
        scene.params[moveId(i, "chance")] = move.chance;
        scene.params[moveId(i, "colour")] = move.colour;
        scene.params[moveId(i, "first")] = move.first;
        scene.params[moveId(i, "second")] = move.second;
        scene.params[moveId(i, "mix")] = move.mix;
    }
}

// The plain part of a move as the picture has it, turned by the flame's turn (see readied): the
// three corners of its triangle, which are where it puts (0, 0), (1, 0) and (0, 1).
struct Triangle {
    double x[3], y[3];
};
Triangle triangleOf(const Move& move, double turn) {
    const double angle = turn * kPi / 180.0, cosine = std::cos(angle), sine = std::sin(angle);
    const double a = move.a * cosine + move.b * sine, b = -move.a * sine + move.b * cosine;
    const double c = move.c * cosine + move.d * sine, d = -move.c * sine + move.d * cosine;
    return {{move.e, move.e + a, move.e + b}, {move.f, move.f + c, move.f + d}};
}
// ...and the move that has that triangle, the other way about. Every number is kept within what
// a scene may hold.
void shapeTo(Move& move, const Triangle& t, double turn) {
    const double angle = turn * kPi / 180.0, cosine = std::cos(angle), sine = std::sin(angle);
    const double a = t.x[1] - t.x[0], b = t.x[2] - t.x[0], c = t.y[1] - t.y[0], d = t.y[2] - t.y[0];
    const auto kept = [](double value) { return std::min(std::max(value, -kWidest), kWidest); };
    move.a = kept(a * cosine - b * sine);
    move.b = kept(a * sine + b * cosine);
    move.c = kept(c * cosine - d * sine);
    move.d = kept(c * sine + d * cosine);
    move.e = kept(t.x[0]);
    move.f = kept(t.y[0]);
}

// Whether the moves' triangles are out to be taken hold of. (Not while the flame turns by itself:
// they would be pulled out from under the pointer.)
bool shaping(const Scene& scene) {
    return scene.param("shaping", 0.0) >= 0.5 && scene.param("turning", 0.0) < 0.5;
}

// The moves that are in the flame, in order: the triangles there are. (A chance too small for
// the card's single precision is no chance: see readied.)
std::vector<int> movesIn(const Flame& flame) {
    std::vector<int> in;
    for (int i = 0; i < kMostMoves; ++i)
        if (static_cast<float>(flame.moves[i].chance) > 0.0f) in.push_back(i);
    return in;
}

// The number nearest to `wanted` for which k1 * number + c1 and k2 * number + c2 are both
// within what a scene may hold (kWidest either side of 0); `was` if there is none.
double keptWithin(double wanted, double was, double k1, double c1, double k2, double c2) {
    double lowest = -1e300, highest = 1e300;
    const auto narrow = [&](double k, double c) {
        if (std::fabs(k) < 1e-12) return;
        const double p = (-kWidest - c) / k, q = (kWidest - c) / k;
        lowest = std::max(lowest, std::min(p, q));
        highest = std::min(highest, std::max(p, q));
    };
    narrow(k1, c1);
    narrow(k2, c2);
    if (lowest > highest) return was;
    return std::min(std::max(wanted, lowest), highest);
}

// A measured flame's box as it is taken to be while the flame is shaped by hand: no further
// out than kShapedReach, and with the triangles in it (they are what is being looked at).
Measured withTriangles(Measured m, const Flame& flame) {
    if (!m.finite || !(m.right >= m.left) || !(m.top >= m.bottom)) {
        m.finite = true;
        m.left = m.bottom = 0.0;
        m.right = m.top = 1.0;
    }
    const auto reached = [](double value) { return std::min(std::max(value, -kShapedReach), kShapedReach); };
    m.left = reached(m.left), m.right = reached(m.right), m.bottom = reached(m.bottom), m.top = reached(m.top);
    const auto holds = [&](double x, double y) {
        m.left = std::min(m.left, x), m.right = std::max(m.right, x);
        m.bottom = std::min(m.bottom, y), m.top = std::max(m.top, y);
    };
    holds(0.0, 0.0), holds(1.0, 0.0), holds(0.0, 1.0);
    for (const int i : movesIn(flame)) {
        const Triangle t = triangleOf(flame.moves[i], flame.turn);
        for (int c = 0; c < 3; ++c) holds(reached(t.x[c]), reached(t.y[c]));
    }
    return m;
}

RuleConstants ruleOf(const Flame& ready) {
    RuleConstants rule{};
    for (int i = 0; i < kMostMoves; ++i) {
        const Move& move = ready.moves[i];
        rule.turns[i][0] = static_cast<float>(move.a);
        rule.turns[i][1] = static_cast<float>(move.b);
        rule.turns[i][2] = static_cast<float>(move.c);
        rule.turns[i][3] = static_cast<float>(move.d);
        rule.shifts[i][0] = static_cast<float>(move.e);
        rule.shifts[i][1] = static_cast<float>(move.f);
        rule.shifts[i][2] = static_cast<float>(move.chance);
        rule.shifts[i][3] = static_cast<float>(move.colour);
        rule.bends[i][0] = static_cast<float>(move.first);
        rule.bends[i][1] = static_cast<float>(move.second);
        rule.bends[i][2] = static_cast<float>(move.mix);
    }
    rule.bend = static_cast<float>(ready.bend);
    rule.symmetry = static_cast<uint32_t>(ready.symmetry);
    rule.mirrored = ready.mirrored ? 1u : 0u;
    return rule;
}

class FlamesModule final : public Module {
public:
    FlamesModule() { buildParams(); }

    const ModuleInfo& info() const override { return info_; }
    std::string note(const Scene&) const override { return "flames"; }
    const std::vector<ParamSpec>& params() const override { return params_; }

    Scene defaultScene() const override {
        Scene scene;
        scene.module = info_.id;
        for (const ParamSpec& spec : params_)
            if (spec.kind != ParamSpec::Kind::Button) scene.params[spec.id] = spec.start;
        scene.colour.palette = "Electric";
        scene.view = openingView(scene);
        return scene;
    }

    // The flame's box, with a little room round it. (For a flame kept turning, a box that serves it
    // all the way round: so the opening view stays where it is as the flame turns.)
    View2D openingView(const Scene& scene) const override {
        // (Shaped by hand, the box has the triangles in it, and stops short of points sent flying.)
        const Fitted view = fitted(shaping(scene) ? withTriangles(measured(scene), flameOf(scene)) : measured(scene));
        return {view.x, view.y, view.height};
    }

    double shortestView(RenderContext&, const Scene& scene, int pictureHeight) const override {
        const Measured m = shaping(scene) ? withTriangles(measured(scene), flameOf(scene)) : measured(scene);
        const double size = m.finite ? std::max({m.right - m.left, m.top - m.bottom, 0.5}) : 2.0;
        // (Not as close as a plainer count may be looked at: the wisps need their share of points,
        // as they do in the whole picture.)
        return std::max(pictureHeight, 1) * CountCanvas::smallestPixel(size, kDimension) * std::sqrt(kExposure);
    }

    // A count of points is as smooth as a picture gets: nothing is gained by drawing it larger.
    bool smoothsItself() const override { return true; }
    bool coloursInBands() const override { return false; }

    // The same moves, bent as much, turned as far and with the same symmetry, are the same picture.
    bool samePicture(const Scene& p, const Scene& q) const override { return same(readied(flameOf(p)), readied(flameOf(q))); }

    // A move added by hand makes it another picture, but one to be seen from where the view
    // already is: the user is in the middle of shaping it.
    View2D firstView(const Scene& scene) const override {
        if (shaping(scene) && scene.param("stay", 0.0) >= 0.5) return scene.view;
        return openingView(scene);
    }

    // ---- Shaped by hand: each move's plain part a triangle, its three corners handles ----
    std::vector<Handle> handles(const Scene& scene) const override {
        std::vector<Handle> corners;
        if (!shaping(scene)) return corners;
        const Flame flame = flameOf(scene);
        std::vector<Triangle> triangles;
        for (const int i : movesIn(flame)) triangles.push_back(triangleOf(flame.moves[i], flame.turn));
        // A lesser corner that lies on a corner with a place already (its own triangle's first,
        // when the triangle is squeezed flat, or another triangle's corner, where triangles
        // meet) could not be told from it, nor taken hold of: it is shown a little way off.
        // Dragged, it goes where the pointer takes it.
        const double height = std::isfinite(scene.view.height) && scene.view.height > 0.0 ? scene.view.height : 1.0;
        const double tooNear = kCornersApart * 0.6 * height, apart = kCornersApart * height;
        std::vector<Point2D> placed;  // every first corner, and each lesser one as it is given its place
        for (const Triangle& t : triangles) placed.push_back({t.x[0], t.y[0]});
        const auto crowded = [&](double px, double py) {
            for (const Point2D& other : placed)
                if (std::hypot(other.x - px, other.y - py) < tooNear) return true;
            return false;
        };
        for (const Triangle& t : triangles) {
            corners.push_back({t.x[0], t.y[0], false, false});
            for (int c = 1; c < 3; ++c) {
                double x = t.x[c], y = t.y[c];
                if (crowded(x, y)) {
                    const double sideX = x - t.x[0], sideY = y - t.y[0], side = std::hypot(sideX, sideY);
                    // (Which way its side runs; to the right or upwards if it has none to speak of.)
                    double outX = side > 1e-9 * height ? sideX / side : (c == 1 ? 1.0 : 0.0);
                    double outY = side > 1e-9 * height ? sideY / side : (c == 1 ? 0.0 : 1.0);
                    if (side < tooNear) {
                        // On its own first corner: out along its side, and a quarter turn on from
                        // there for as long as something else has that place.
                        for (int turn = 0; turn < 4; ++turn) {
                            x = t.x[0] + outX * apart;
                            y = t.y[0] + outY * apart;
                            if (!crowded(x, y)) break;
                            const double was = outX;
                            outX = -outY;
                            outY = was;
                        }
                    } else {
                        // On another triangle's corner: back along its own side, no further than
                        // half of it.
                        for (int steps = 1; steps <= 3; ++steps) {
                            const double back = std::fmin(apart * steps, side * 0.5);
                            x = t.x[c] - outX * back;
                            y = t.y[c] - outY * back;
                            if (!crowded(x, y)) break;
                        }
                    }
                }
                placed.push_back({x, y});
                corners.push_back({x, y, false, true});
            }
        }
        return corners;
    }

    // The triangles themselves, each in its move's colour (the one whose settings are in the
    // panel the boldest), and faintly the triangle they are all copies of.
    void traces(const Scene& scene, Traces& out) const override {
        out = Traces{};
        if (!shaping(scene)) return;
        const Flame flame = flameOf(scene);
        Trace whole;
        whole.points = {{0.0, 0.0}, {1.0, 0.0}, {0.0, 1.0}, {0.0, 0.0}};
        whole.fades = false;
        whole.strength = 0.3f;
        out.lines.push_back(whole);
        const int chosen = wholeOf(scene, "move", 0, kMostMoves - 1, 0);
        for (const int i : movesIn(flame)) {
            const Triangle t = triangleOf(flame.moves[i], flame.turn);
            Trace edge;
            edge.points = {{t.x[0], t.y[0]}, {t.x[1], t.y[1]}, {t.x[2], t.y[2]}, {t.x[0], t.y[0]}};
            edge.fades = false;
            edge.strength = i == chosen ? 1.0f : 0.6f;
            edge.red = kTriangleColours[i][0];
            edge.green = kTriangleColours[i][1];
            edge.blue = kTriangleColours[i][2];
            out.lines.push_back(edge);
        }
    }

    // A corner dragged: the first of a triangle's three takes the whole triangle with it, the
    // others reshape it. Each stops where a number of the move's would be more than a scene may
    // hold, without the other corners being moved by that.
    void handleMoved(Scene& scene, int which, double x, double y) const override {
        if (!shaping(scene) || !std::isfinite(x) || !std::isfinite(y)) return;
        Flame flame = flameOf(scene);
        const std::vector<int> in = movesIn(flame);
        if (which < 0 || which >= 3 * static_cast<int>(in.size())) return;
        Move& move = flame.moves[in[static_cast<size_t>(which / 3)]];
        Triangle t = triangleOf(move, flame.turn);
        const int corner = which % 3;
        // (Held still, there is nothing to do: and no rounding to creep in frame after frame.)
        const double hair = 1e-12 * std::max({1.0, std::fabs(x), std::fabs(y)});
        if (std::fabs(x - t.x[corner]) <= hair && std::fabs(y - t.y[corner]) <= hair) return;
        if (corner == 0) {
            const double byX = std::min(std::max(x, -kWidest), kWidest) - t.x[0], byY = std::min(std::max(y, -kWidest), kWidest) - t.y[0];
            for (int c = 0; c < 3; ++c) {
                t.x[c] += byX;
                t.y[c] += byY;
            }
        } else {
            // The move's numbers as they are kept are the triangle's sides turned back by the
            // flame's turn, which mixes the two sides: so how far this side may go depends on
            // where the other is.
            const double angle = flame.turn * kPi / 180.0, cosine = std::cos(angle), sine = std::sin(angle);
            const int other = 3 - corner;
            const double restX = t.x[other] - t.x[0], restY = t.y[other] - t.y[0];
            const double wasX = t.x[corner] - t.x[0], wasY = t.y[corner] - t.y[0];
            double sideX = x - t.x[0], sideY = y - t.y[0];
            if (corner == 1) {
                sideX = keptWithin(sideX, wasX, cosine, -restX * sine, sine, restX * cosine);
                sideY = keptWithin(sideY, wasY, cosine, -restY * sine, sine, restY * cosine);
            } else {
                sideX = keptWithin(sideX, wasX, -sine, restX * cosine, cosine, restX * sine);
                sideY = keptWithin(sideY, wasY, -sine, restY * cosine, cosine, restY * sine);
            }
            t.x[corner] = t.x[0] + sideX;
            t.y[corner] = t.y[0] + sideY;
        }
        shapeTo(move, t, flame.turn);
        keep(scene, flame);
    }

    // The wheel rolled over a corner: its triangle grows or shrinks about its first corner (the
    // corner that shifts it), or with Shift turns about it. Where that would take one of the
    // move's numbers past what a scene may hold, or the triangle to next to nothing, it stays
    // as it is.
    bool handleRolled(Scene& scene, int which, double notches, bool turning) const override {
        if (!shaping(scene) || !std::isfinite(notches)) return false;
        Flame flame = flameOf(scene);
        const std::vector<int> in = movesIn(flame);
        if (which < 0 || which >= 3 * static_cast<int>(in.size())) return false;
        Move& move = flame.moves[in[static_cast<size_t>(which / 3)]];
        const Triangle t = triangleOf(move, flame.turn);
        const double by = turning ? 1.0 : std::pow(kRollGrows, notches), angle = turning ? notches * kRollTurns * kPi / 180.0 : 0.0;
        const double cosine = std::cos(angle), sine = std::sin(angle);
        Triangle rolled = t;
        double longest = 0.0;
        for (int c = 1; c < 3; ++c) {
            const double sideX = t.x[c] - t.x[0], sideY = t.y[c] - t.y[0];
            rolled.x[c] = t.x[0] + (sideX * cosine - sideY * sine) * by;
            rolled.y[c] = t.y[0] + (sideX * sine + sideY * cosine) * by;
            longest = std::max(longest, std::hypot(rolled.x[c] - t.x[0], rolled.y[c] - t.y[0]));
        }
        if (by < 1.0 && longest < kSmallestSide) return true;
        Move shaped = move;
        shapeTo(shaped, rolled, flame.turn);
        // (shapeTo keeps each number within bounds by itself, which would bend the triangle.)
        const Triangle got = triangleOf(shaped, flame.turn);
        for (int c = 1; c < 3; ++c)
            if (std::hypot(got.x[c] - rolled.x[c], got.y[c] - rolled.y[c]) > 1e-9 * std::max(1.0, longest)) return true;
        move = shaped;
        keep(scene, flame);
        return true;
    }

    // A corner clicked: its move's settings are the ones in the panel.
    bool handleClicked(Scene& scene, int which) const override {
        if (!shaping(scene)) return false;
        const std::vector<int> in = movesIn(flameOf(scene));
        if (which < 0 || which >= 3 * static_cast<int>(in.size())) return false;
        const int move = in[static_cast<size_t>(which / 3)];
        if (wholeOf(scene, "move", 0, kMostMoves - 1, 0) == move) return false;
        scene.params["move"] = move;
        return true;
    }

    // A corner right-clicked: its move is taken out of the flame, unless it is the last one.
    bool handleRemoved(Scene& scene, int which) const override {
        if (!shaping(scene)) return false;
        const std::vector<int> in = movesIn(flameOf(scene));
        if (which < 0 || which >= 3 * static_cast<int>(in.size()) || in.size() <= 1) return false;
        scene.params[moveId(in[static_cast<size_t>(which / 3)], "chance")] = 0.0;
        return true;
    }

    void pressed(Scene& scene, const std::string& button) const override {
        if (button == "add") {
            // The first move that is not in the flame is put in it: a small upright triangle in
            // the middle of the view, straight, made as often as the others are on the whole.
            if (!shaping(scene)) return;
            Flame flame = flameOf(scene);
            const std::vector<int> in = movesIn(flame);
            if (in.size() >= static_cast<size_t>(kMostMoves)) return;
            int added = 0;
            while (flame.moves[added].chance > 0.0) ++added;
            double chances = 0.0;
            for (const int i : in) chances += flame.moves[i].chance;
            const Point2D middle = centreOf(scene.view);
            const double height = std::isfinite(scene.view.height) && scene.view.height > 0.0 ? scene.view.height : 1.0;
            const double side = std::min(std::max(kAddedShare * height, kAddedLeast), kAddedMost);
            double x = std::isfinite(middle.x) ? middle.x - side / 3.0 : 0.0, y = std::isfinite(middle.y) ? middle.y - side / 3.0 : 0.0;
            // (No further out than a move may be. If that is not where the view is, the view
            // goes to the flame, where the new triangle can be found.)
            const double furthest = kWidest - side;
            const bool inSight = std::fabs(x) <= furthest && std::fabs(y) <= furthest;
            x = std::min(std::max(x, -furthest), furthest);
            y = std::min(std::max(y, -furthest), furthest);
            // Not on top of a triangle that is there already (the last one added, say): a
            // little down and to the right of it.
            for (int tries = 0; tries < kMostMoves; ++tries) {
                bool taken = false;
                for (const int i : in) {
                    const Triangle t = triangleOf(flame.moves[i], flame.turn);
                    taken = taken || std::hypot(t.x[0] - x, t.y[0] - y) < side * 0.2;
                }
                if (!taken) break;
                x = std::min(x + side * 0.3, furthest);
                y = std::max(y - side * 0.3, -furthest);
            }
            Move& move = flame.moves[added];
            shapeTo(move, Triangle{{x, x + side, x}, {y, y, y + side}}, flame.turn);
            move.chance = in.empty() ? 0.5 : std::min(std::max(chances / static_cast<double>(in.size()), 0.05), 1.0);
            move.first = move.second = 0;
            move.mix = 0.0;
            keep(scene, flame);
            scene.params["move"] = added;
            scene.params["stay"] = inSight ? 1.0 : 0.0;  // (see firstView)
            return;
        }
        if (button != "surprise") return;
        scene.params["stay"] = 0.0;  // a made-up flame is shown whole
        const double made = std::fmod(std::max(scene.param("made", 0.0), 0.0) + 1.0, 1e9);
        scene.params["made"] = made;
        keep(scene, surprise(static_cast<int>(made)));
        // A made-up flame is shown as it was made: bent all the way, and not turned.
        scene.params["bend"] = 1.0;
        scene.params["turn"] = 0.0;
        scene.params["move"] = 0.0;
    }

    // Kept turning, the flame's clock is its Turn.
    bool animate(Scene& scene, double seconds) override {
        if (scene.param("turning", 0.0) < 0.5 || !(seconds > 0.0)) return false;
        later(scene, std::min(seconds, 0.1));
        return true;
    }
    void later(Scene& scene, double seconds) const override {
        if (scene.param("turning", 0.0) < 0.5) return;
        const double turn = within(scene.param("turn", 0.0), 0.0, 360.0, 0.0) + std::max(seconds, 0.0) * kDegreesASecond;
        scene.params["turn"] = turn - 360.0 * std::floor(turn / 360.0);
    }

    Readout readout(const Scene& scene) const override {
        Readout readout;
        const Flame flame = flameOf(scene);
        const int count = moveCount(flame);
        double total = 0.0;
        for (const Move& move : flame.moves) total += std::max(move.chance, 0.0);
        readout.lines.push_back(count == 0 ? "No moves: nothing to draw." : (count == 1 ? "1 move." : std::to_string(count) + " moves."));
        for (int i = 0; i < kMostMoves; ++i) {
            const Move& move = flame.moves[i];
            if (!(move.chance > 0.0)) continue;
            char start[64];
            std::snprintf(start, sizeof(start), "Move %d, %.0f goes in 100: ", i + 1, 100.0 * move.chance / total);
            std::string line = start;
            const bool both = move.mix > 0.0 && move.mix < 1.0 && move.second != move.first;
            line += variationInfo(move.mix >= 1.0 ? move.second : move.first).inWords;
            if (both) line += std::string(" and ") + variationInfo(move.second).inWords;
            readout.lines.push_back(line + ".");
        }
        const CountCanvas& canvas = canvases_[0];
        if (canvas.points() > 0.0)
            readout.lines.push_back(plainNumber(canvas.points()) + (canvas.points() < canvas.wanted() ? " points so far." : " points."));
        if (scene.param("shaping", 0.0) >= 0.5)
            readout.lines.push_back(
                shaping(scene)
                    ? "Each triangle is a move: where its plain part puts the faint white triangle. Drag a larger corner "
                      "to shift it, a smaller one to turn, stretch or lean it. Roll the wheel over a corner (or hold + or -) to make "
                      "the triangle larger or smaller, and with Shift held to turn it. Click a corner for that move's "
                      "settings; right-click one to take the move out."
                    : "The triangles are put away while the flame is kept turning.");
        return readout;
    }

    Drawn render(RenderContext& context, const Scene& scene, const Frame& frame) override {
        RuleConstants rule{};
        const int surface = frame.surface >= 0 && frame.surface < Frame::kSurfaces ? frame.surface : 0;
        const CountJob job = jobFor(context, scene, rule, surface);
        return canvases_[surface].render(context, job, scene.view, scene.colour, frame);
    }

    // For the tests: how busy each pixel is, against an even spread of the points over the part of
    // its box that the flame fills, once the picture is finished.
    bool renderField(RenderContext& context, const Scene& scene, int width, int height, std::vector<float>& field, int) override {
        RuleConstants rule{};
        const CountJob job = jobFor(context, scene, rule, Frame::kExportSurface);
        return canvases_[Frame::kExportSurface].field(context, job, scene.view, width, height, field);
    }

private:
    // What playing a flame for a while says about it (how big its picture is, above all). Kept from
    // one frame to the next, since a slider held still asks every frame; and the last few are kept,
    // since the window and a picture being saved may be of different flames, and ask turn about.
    // A flame kept turning is measured once for the whole round (measureRound), whatever its turn
    // is just now: a measure of its own every frame would make the brightness flicker, and the
    // opening view wander, as it turned.
    const Measured& measured(const Scene& scene) const {
        Flame flame = flameOf(scene);
        const bool round = scene.param("turning", 0.0) >= 0.5;
        if (round) flame.turn = 0.0;
        const Flame ready = readied(flame);
        for (const Kept& kept : measured_)
            if (kept.any && kept.round == round && same(kept.flame, ready)) return kept.measured;
        Kept& kept = measured_[nextMeasured_];
        nextMeasured_ = (nextMeasured_ + 1) % measured_.size();
        kept.measured = round ? measureRound(ready) : measure(ready);
        kept.flame = ready;
        kept.round = round;
        kept.any = true;
        return kept.measured;
    }

    // The picture of a scene, as CountCanvas is asked for it. `rule` is filled in and must outlive the job.
    CountJob jobFor(RenderContext& context, const Scene& scene, RuleConstants& rule, int surface) {
        if (library_ != &context.shaders) {  // first use: fetch the shader
            library_ = &context.shaders;
            step_ = context.shaders.pixel("modules/flames/step.hlsl");
        }
        const Flame flame = flameOf(scene);
        const Flame ready = readied(flame);
        rule = ruleOf(ready);
        CountJob job;
        job.step = step_;
        job.rule = &rule;
        job.ruleBytes = sizeof(rule);
        job.settlingPasses = kSettlingGoes;
        job.boxArea = countedArea(measured(scene));
        job.tagUnit = 1.0;  // the point's colour runs from 0 to 1 already
        job.brightness = within(scene.param("brightness", 1.0), 0.1, 10.0, 1.0);
        job.colourByTag = wholeOf(scene, "colourBy", 0, 1, 0) == 0;
        // Kept turning, each frame's flame is the last one turned a little further: its points can
        // be carried on. (Only then: after Surprise me, say, the points are where another flame
        // left them, and must be placed afresh.)
        Flame& last = last_[surface];
        const double turned = std::fabs(flame.turn - last.turn), least = std::min(turned, 360.0 - turned);
        Flame lastTurned = last;
        lastTurned.turn = flame.turn;
        job.carriesOn = scene.param("turning", 0.0) >= 0.5 && least <= kCarriedTurn && same(lastTurned, flame);
        last = flame;
        return job;
    }

    void buildParams() {
        const Flame& opening = openingFlame();

        ParamSpec surprise;
        surprise.id = "surprise";
        surprise.label = "Surprise me";
        surprise.help =
            "Makes up a new flame by throwing dice for every move, keeps trying until one is worth looking at, and fits the "
            "view to it.";
        surprise.kind = ParamSpec::Kind::Button;
        params_.push_back(surprise);

        ParamSpec bend;
        bend.id = "bend";
        bend.label = "Bend";
        bend.help =
            "How much of each move's bend is used. At 0 the moves are plain and this is the chaos game; at 1 they are bent all "
            "the way.";
        bend.lowest = 0.0;
        bend.highest = 1.0;
        bend.start = 1.0;
        params_.push_back(bend);

        ParamSpec turn;
        turn.id = "turn";
        turn.label = "Turn";
        turn.help =
            "Turns the plain part of every move by this many degrees. The flame changes shape all the way round, and is "
            "itself again at 360.";
        turn.lowest = 0.0;
        turn.highest = 360.0;
        turn.start = 0.0;
        params_.push_back(turn);

        ParamSpec turning;
        turning.id = "turning";
        turning.label = "Keep turning";
        turning.help =
            "Lets the flame turn by itself, once round in a minute, changing shape as it goes. The view steps back to "
            "hold it most of the way round, and a video saved then is of the flame turning.";
        turning.kind = ParamSpec::Kind::Toggle;
        turning.resetsView = true;  // (the opening view of a flame kept turning is another one)
        params_.push_back(turning);

        ParamSpec symmetry;
        symmetry.id = "symmetry";
        symmetry.label = "Symmetry";
        symmetry.help =
            "Makes the picture the same when it is turned by this share of once round: 3 gives it three arms. 1 leaves it "
            "alone.";
        symmetry.kind = ParamSpec::Kind::Whole;
        symmetry.lowest = 1.0;
        symmetry.highest = kMostSymmetry;
        symmetry.start = 1.0;
        params_.push_back(symmetry);

        ParamSpec mirrored;
        mirrored.id = "mirrored";
        mirrored.label = "Mirrored";
        mirrored.help = "Makes the left half the mirror image of the right.";
        mirrored.kind = ParamSpec::Kind::Toggle;
        params_.push_back(mirrored);

        ParamSpec brightness;
        brightness.id = "brightness";
        brightness.label = "Brightness";
        brightness.help = "How bright the places are that the point seldom visits. The busiest are bright whatever this is.";
        brightness.lowest = 0.1;
        brightness.highest = 10.0;
        brightness.start = 1.0;
        brightness.logarithmic = true;
        params_.push_back(brightness);

        ParamSpec colourBy;
        colourBy.id = "colourBy";
        colourBy.label = "Colour by";
        colourBy.help =
            "What the colours show. The moves it took: every move pulls the point's colour half-way to its own, so each "
            "place is coloured by the moves that lead there. How often: the palette runs from the places seldom "
            "visited to the busiest.";
        colourBy.kind = ParamSpec::Kind::Choice;
        colourBy.choices = {"The moves it took", "How often"};
        colourBy.highest = 1.0;
        params_.push_back(colourBy);

        ParamSpec shaped;
        shaped.id = "shaping";
        shaped.label = "Shape it by hand";
        shaped.help =
            "Shows the plain part of each move as a triangle to take hold of: where the move puts the faint white one, "
            "before it is bent. Drag the corners and the flame follows.";
        shaped.kind = ParamSpec::Kind::Toggle;
        params_.push_back(shaped);

        ParamSpec add;
        add.id = "add";
        add.label = "Add a move";
        add.help =
            "Puts one more move in the flame (it can have five): a small triangle in the middle of the view, straight to "
            "begin with.";
        add.kind = ParamSpec::Kind::Button;
        add.showWith = "shaping";
        add.showWithValue = 1;
        add.showAlso = "turning";  // (the triangles are put away while the flame turns)
        add.showAlsoValue = 0;
        params_.push_back(add);

        // One move at a time has its settings in the panel.
        ParamSpec move;
        move.id = "move";
        move.label = "Change";
        move.help =
            "Which of the flame's moves the settings below belong to. A flame has up to five; one that is never made is not "
            "in it.";
        move.kind = ParamSpec::Kind::Choice;
        for (int i = 0; i < kMostMoves; ++i) move.choices.push_back("Move " + std::to_string(i + 1));
        move.highest = kMostMoves - 1;
        params_.push_back(move);

        std::vector<std::string> names;
        for (int kind = 0; kind < kVariations; ++kind) names.push_back(variationInfo(kind).name);
        for (int i = 0; i < kMostMoves; ++i) {
            const Move& start = opening.moves[i];
            const std::string which = "Move " + std::to_string(i + 1);

            ParamSpec chance;
            chance.id = moveId(i, "chance");
            chance.label = "How often";
            chance.help = "How often this move is made, against the others. At 0 it is never made, and is not in the flame.";
            chance.lowest = 0.0;
            chance.highest = 1.0;
            chance.start = start.chance;
            chance.showWith = "move";
            chance.showWithValue = i;
            params_.push_back(chance);

            ParamSpec first;
            first.id = moveId(i, "first");
            first.label = "Bent like";
            first.help =
                "The way this move bends the plane, after its plain part has shrunk, turned and shifted it. Straight is no "
                "bend at all.";
            first.kind = ParamSpec::Kind::Choice;
            first.choices = names;
            first.highest = kVariations - 1;
            first.start = start.first;
            first.showWith = "move";
            first.showWithValue = i;
            params_.push_back(first);

            ParamSpec second;
            second.id = moveId(i, "second");
            second.label = "And like";
            second.help = "A second way this move bends the plane, mixed with the first.";
            second.kind = ParamSpec::Kind::Choice;
            second.choices = names;
            second.highest = kVariations - 1;
            second.start = start.second;
            second.showWith = "move";
            second.showWithValue = i;
            params_.push_back(second);

            ParamSpec mix;
            mix.id = moveId(i, "mix");
            mix.label = "Mix";
            mix.help = "How much of the second bend is mixed with the first: 0, none of it; 1, nothing else.";
            mix.lowest = 0.0;
            mix.highest = 1.0;
            mix.start = start.mix;
            mix.showWith = "move";
            mix.showWithValue = i;
            params_.push_back(mix);

            ParamSpec colour;
            colour.id = moveId(i, "colour");
            colour.label = "Its colour";
            colour.help = "Where along the palette this move pulls the point's colour.";
            colour.lowest = 0.0;
            colour.highest = 1.0;
            colour.start = start.colour;
            colour.showWith = "move";
            colour.showWithValue = i;
            params_.push_back(colour);

            // The plain part of the move: the point (x, y) goes to (a x + b y + e, c x + d y + f).
            // Kept in the scene, with no controls of their own: Surprise me sets them, and so
            // does dragging the move's triangle.
            static const char* const kLetters[6] = {"a", "b", "c", "d", "e", "f"};
            const double starts[6] = {start.a, start.b, start.c, start.d, start.e, start.f};
            for (int n = 0; n < 6; ++n) {
                ParamSpec number;
                number.id = moveId(i, kLetters[n]);
                number.label = which + ": " + kLetters[n];
                number.lowest = -kWidest;
                number.highest = kWidest;
                number.start = starts[n];
                number.hidden = true;
                params_.push_back(number);
            }
        }

        // Set when a move is added by hand, so that the view stays where it is (see firstView).
        ParamSpec stay;
        stay.id = "stay";
        stay.label = "Keep the view";
        stay.kind = ParamSpec::Kind::Toggle;
        stay.hidden = true;
        stay.aboutView = true;
        params_.push_back(stay);

        // How many times Surprise me has been pressed, which is what makes each press give a
        // different flame.
        ParamSpec made;
        made.id = "made";
        made.label = "Surprises so far";
        made.kind = ParamSpec::Kind::Whole;
        made.highest = 1e9;
        made.hidden = true;
        params_.push_back(made);
    }

    ModuleInfo info_{"flames", "Fractal flames", "The chaos game with its moves bent, and a colour that remembers the way the point came."};
    std::vector<ParamSpec> params_;

    struct Kept {
        bool any = false;
        bool round = false;  // measured for the whole round, for a flame kept turning
        Flame flame;
        Measured measured;
    };
    mutable std::array<Kept, 6> measured_;
    mutable size_t nextMeasured_ = 0;

    CountCanvas canvases_[Frame::kSurfaces];
    Flame last_[Frame::kSurfaces];  // the flame each was last asked for
    const ShaderLibrary* library_ = nullptr;
    PixelShader* step_ = nullptr;
};

}  // namespace
}  // namespace uc::modules::flames

namespace uc::modules {

void register_flames(ModuleRegistry& registry) {
    registry.add(std::make_unique<flames::FlamesModule>());
}

}  // namespace uc::modules
