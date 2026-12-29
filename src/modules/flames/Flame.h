// Fractal flames: the chaos game with its moves bent. A point is moved, over and over, by one of a
// few moves picked by throwing dice. In the chaos game every move is plain: it shrinks the plane,
// and may turn, lean or shift it. Here each move goes on to bend the plane as well (to fold it into
// waves, turn it inside out, wind it into a spiral), and the point carries a colour that every move
// pulls towards its own. Where the point lands builds up into the picture.
//
// The bends ("variations") are the ones Scott Draves gave them, worked as his program flam3 works
// them (variations.c). Plain arithmetic, so the tests can run it on the processor and compare it
// with what the shader does.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace uc::modules::flames {

const int kMostMoves = 5;
const double kPi = 3.14159265358979323846;
// Added to what is divided by, so that the very middle of the plane is not divided by nothing.
const double kTiny = 1e-10;
// A point further from the middle than this has flown off: it is put back and starts again.
const double kFarthest = 1e10;

// ---- The bends ----------------------------------------------------------------------------------

enum Variation {
    kLinear = 0,
    kSinusoidal,
    kSpherical,
    kSwirl,
    kHorseshoe,
    kPolar,
    kHandkerchief,
    kHeart,
    kDisc,
    kSpiral,
    kHyperbolic,
    kDiamond,
    kEx,
    kJulia,
    kBent,
    kFisheye,
    kExponential,
    kCosine,
    kEyefish,
    kBubble,
    kCylinder,
    kTangent,
    kCross,
    kVariations
};

struct VariationInfo {
    const char* name;     // as the panel has it
    const char* inWords;  // as a sentence has it: "a swirl"
};

inline const VariationInfo& variationInfo(int kind) {
    static const VariationInfo kInfo[kVariations] = {
        {"Straight", "straight"},
        {"Sinusoidal", "sinusoidal"},
        {"Spherical", "spherical"},
        {"Swirl", "swirl"},
        {"Horseshoe", "horseshoe"},
        {"Polar", "polar"},
        {"Handkerchief", "handkerchief"},
        {"Heart", "heart"},
        {"Disc", "disc"},
        {"Spiral", "spiral"},
        {"Hyperbolic", "hyperbolic"},
        {"Diamond", "diamond"},
        {"Ex", "ex"},
        {"Julia", "julia"},
        {"Bent", "bent"},
        {"Fisheye", "fisheye"},
        {"Exponential", "exponential"},
        {"Cosine", "cosine"},
        {"Eyefish", "eyefish"},
        {"Bubble", "bubble"},
        {"Cylinder", "cylinder"},
        {"Tangent", "tangent"},
        {"Cross", "cross"},
    };
    return kInfo[kind >= 0 && kind < kVariations ? kind : 0];
}

// Where the bend `kind` takes the point (x, y). `coin` is a tossed coin, for the one bend that
// needs one (julia: a square root has two answers). r is how far the point is from the middle and
// theta its angle, measured the way flam3 measures it: from the y axis, towards the x axis.
inline void vary(int kind, double x, double y, bool coin, double& toX, double& toY) {
    const double r2 = x * x + y * y, r = std::sqrt(r2), theta = std::atan2(x, y);
    switch (kind) {
    default:
    case kLinear:
        toX = x;
        toY = y;
        break;
    case kSinusoidal:
        toX = std::sin(x);
        toY = std::sin(y);
        break;
    case kSpherical:
        toX = x / (r2 + kTiny);
        toY = y / (r2 + kTiny);
        break;
    case kSwirl:
        toX = x * std::sin(r2) - y * std::cos(r2);
        toY = x * std::cos(r2) + y * std::sin(r2);
        break;
    case kHorseshoe:
        toX = (x - y) * (x + y) / (r + kTiny);
        toY = 2.0 * x * y / (r + kTiny);
        break;
    case kPolar:
        toX = theta / kPi;
        toY = r - 1.0;
        break;
    case kHandkerchief:
        toX = r * std::sin(theta + r);
        toY = r * std::cos(theta - r);
        break;
    case kHeart:
        toX = r * std::sin(theta * r);
        toY = -r * std::cos(theta * r);
        break;
    case kDisc:
        toX = theta / kPi * std::sin(kPi * r);
        toY = theta / kPi * std::cos(kPi * r);
        break;
    case kSpiral:
        toX = (std::cos(theta) + std::sin(r)) / (r + kTiny);
        toY = (std::sin(theta) - std::cos(r)) / (r + kTiny);
        break;
    case kHyperbolic:
        toX = std::sin(theta) / (r + kTiny);
        toY = std::cos(theta) * (r + kTiny);
        break;
    case kDiamond:
        toX = std::sin(theta) * std::cos(r);
        toY = std::cos(theta) * std::sin(r);
        break;
    case kEx: {
        const double n0 = std::sin(theta + r), n1 = std::cos(theta - r);
        const double m0 = n0 * n0 * n0 * r, m1 = n1 * n1 * n1 * r;
        toX = m0 + m1;
        toY = m0 - m1;
        break;
    }
    case kJulia: {
        const double a = 0.5 * theta + (coin ? kPi : 0.0), root = std::sqrt(r);
        toX = root * std::cos(a);
        toY = root * std::sin(a);
        break;
    }
    case kBent:
        toX = x < 0.0 ? 2.0 * x : x;
        toY = y < 0.0 ? 0.5 * y : y;
        break;
    case kFisheye:
        toX = 2.0 / (r + 1.0) * y;
        toY = 2.0 / (r + 1.0) * x;
        break;
    case kExponential:
        toX = std::exp(x - 1.0) * std::cos(kPi * y);
        toY = std::exp(x - 1.0) * std::sin(kPi * y);
        break;
    case kCosine:
        toX = std::cos(kPi * x) * std::cosh(y);
        toY = -std::sin(kPi * x) * std::sinh(y);
        break;
    case kEyefish:
        toX = 2.0 / (r + 1.0) * x;
        toY = 2.0 / (r + 1.0) * y;
        break;
    case kBubble:
        toX = x / (0.25 * r2 + 1.0);
        toY = y / (0.25 * r2 + 1.0);
        break;
    case kCylinder:
        toX = std::sin(x);
        toY = y;
        break;
    case kTangent:
        toX = std::sin(x) / std::cos(y);
        toY = std::tan(y);
        break;
    case kCross: {
        const double s = x * x - y * y, scale = std::sqrt(1.0 / (s * s + kTiny));
        toX = x * scale;
        toY = y * scale;
        break;
    }
    }
}

// ---- A flame ------------------------------------------------------------------------------------

// One move. First the plain part: the point (x, y) goes to (a x + b y + e, c x + d y + f). Then the
// bend: the place that gave is bent two ways, `first` and `second`, and the two are mixed (`mix` of
// the second, the rest of the first). It is picked `chance` times in every (the chances' total); a
// move with no chance is not in the flame. `colour` is where along the palette it pulls the point's
// colour (0 to 1).
struct Move {
    double a = 1.0, b = 0.0, c = 0.0, d = 1.0, e = 0.0, f = 0.0;
    double chance = 0.0;
    double colour = 0.0;
    int first = kLinear, second = kLinear;
    double mix = 0.0;
};

struct Flame {
    Move moves[kMostMoves];
    // How much of the bend is used: 0, none (the plain chaos game); 1, all of it.
    double bend = 1.0;
    // Every move's plain part is turned by this many degrees before it is used.
    double turn = 0.0;
    // The picture is made the same when turned by a whole share of once round: after every move the
    // point is turned by a random number of such shares. 1: left alone.
    int symmetry = 1;
    // ...and the same in a mirror: after every move the point is, or is not, put across the y axis.
    bool mirrored = false;
};

inline bool same(const Move& p, const Move& q) {
    return p.a == q.a && p.b == q.b && p.c == q.c && p.d == q.d && p.e == q.e && p.f == q.f && p.chance == q.chance &&
           p.colour == q.colour && p.first == q.first && p.second == q.second && p.mix == q.mix;
}
inline bool same(const Flame& p, const Flame& q) {
    for (int i = 0; i < kMostMoves; ++i)
        if (!same(p.moves[i], q.moves[i])) return false;
    return p.bend == q.bend && p.turn == q.turn && p.symmetry == q.symmetry && p.mirrored == q.mirrored;
}

inline int moveCount(const Flame& flame) {
    int count = 0;
    for (const Move& move : flame.moves) count += move.chance > 0.0 ? 1 : 0;
    return count;
}

// The flame as it is played: every move's plain part turned by the flame's turn, and every number
// rounded to a float, since floats are what the graphics card is given. (So the card and the
// processor play with the very same numbers.)
inline Flame readied(const Flame& flame) {
    Flame ready = flame;
    const double angle = flame.turn * kPi / 180.0, cosine = std::cos(angle), sine = std::sin(angle);
    for (Move& move : ready.moves) {
        const double a = move.a * cosine + move.b * sine, b = -move.a * sine + move.b * cosine;
        const double c = move.c * cosine + move.d * sine, d = -move.c * sine + move.d * cosine;
        move.a = static_cast<float>(a);
        move.b = static_cast<float>(b);
        move.c = static_cast<float>(c);
        move.d = static_cast<float>(d);
        move.e = static_cast<float>(move.e);
        move.f = static_cast<float>(move.f);
        move.chance = static_cast<float>(std::max(move.chance, 0.0));
        move.colour = static_cast<float>(move.colour);
        move.mix = static_cast<float>(move.mix);
    }
    ready.bend = static_cast<float>(flame.bend);
    ready.turn = 0.0;
    return ready;
}

// The move a throw of the dice picks: `throwOf` is a number from 0 up to (not including) 1. Each
// move has its chance's share of that range, in order.
inline int choose(const Flame& flame, double throwOf) {
    double total = 0.0;
    for (const Move& move : flame.moves) total += move.chance;
    const double wanted = throwOf * total;
    double sofar = 0.0;
    int chosen = 0;
    for (int i = 0; i < kMostMoves; ++i) {
        if (!(flame.moves[i].chance > 0.0)) continue;
        chosen = i;
        sofar += flame.moves[i].chance;
        if (wanted < sofar) break;
    }
    return chosen;
}

// Where move `index` of a readied flame takes a point, and what it makes of its colour.
inline void applyMove(const Flame& flame, int index, bool coin, double& x, double& y, double& colour) {
    const Move& move = flame.moves[index];
    const double px = move.a * x + move.b * y + move.e, py = move.c * x + move.d * y + move.f;
    double firstX = 0.0, firstY = 0.0, secondX = 0.0, secondY = 0.0;
    vary(move.first, px, py, coin, firstX, firstY);
    vary(move.second, px, py, coin, secondX, secondY);
    const double bentX = firstX + (secondX - firstX) * move.mix, bentY = firstY + (secondY - firstY) * move.mix;
    x = px + (bentX - px) * flame.bend;
    y = py + (bentY - py) * flame.bend;
    colour = 0.5 * (colour + move.colour);
}

// The point turned by `shares` of the flame's symmetry, and put across the y axis if `across`.
inline void applySymmetry(const Flame& flame, int shares, bool across, double& x, double& y) {
    if (flame.symmetry > 1 && shares % flame.symmetry != 0) {
        const double angle = 2.0 * kPi * (shares % flame.symmetry) / flame.symmetry;
        const double cosine = std::cos(angle), sine = std::sin(angle);
        const double nx = x * cosine - y * sine, ny = x * sine + y * cosine;
        x = nx;
        y = ny;
    }
    if (flame.mirrored && across) x = -x;
}

// ---- Playing it on the processor ----------------------------------------------------------------

// Dice: well-mixed numbers, the same every time from the same seed. (The seed is mixed before it
// is used: two seeds next to each other give throws that have nothing to do with each other.)
struct Dice {
    uint64_t state;
    explicit Dice(uint64_t seed = 1) : state(seed) { state = bits() ^ 0x2545f4914f6cdd1dULL; }
    uint64_t bits() {
        state += 0x9e3779b97f4a7c15ULL;
        uint64_t z = state;
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        return z ^ (z >> 31);
    }
    // From 0 up to (not including) 1.
    double next() { return static_cast<double>(bits() >> 11) * (1.0 / 9007199254740992.0); }
};

struct Player {
    double x = 0.1, y = -0.07, colour = 0.5;
    int last = 0;        // the move just made
    long long lost = 0;  // how many times it flew off and was put back
};

// One go: a move picked by the dice and made, then the flame's symmetry. A point that flies off is
// put back near the middle. `flame` must be readied. (A flame with no moves leaves the point be.)
inline void play(const Flame& flame, Player& player, Dice& dice) {
    const int chosen = choose(flame, dice.next());
    const uint64_t bits = dice.bits();
    if (!(flame.moves[chosen].chance > 0.0)) return;
    applyMove(flame, chosen, (bits & 1) != 0, player.x, player.y, player.colour);
    applySymmetry(flame, static_cast<int>((bits >> 8) % static_cast<uint64_t>(std::max(flame.symmetry, 1))), (bits & 2) != 0, player.x,
                  player.y);
    player.last = chosen;
    if (!(std::fabs(player.x) < kFarthest) || !(std::fabs(player.y) < kFarthest)) {
        player.x = dice.next() * 2.0 - 1.0;
        player.y = dice.next() * 2.0 - 1.0;
        ++player.lost;
    }
}

// What playing for a while says about a flame.
struct Measured {
    bool finite = false;
    // The box nearly all of the picture is in: all but the furthest hundredth of the landings each
    // way, with a little room. (A bend can throw the odd point as far as it likes; the whole of it
    // has no edge.)
    double left = -1.0, right = 1.0, bottom = -1.0, top = 1.0;
    double fill = 1.0;     // the share of a 48 x 48 grid over that box that is landed in
    double busiest = 0.0;  // the largest share of the landings that one square of the grid gets
    double lost = 0.0;     // the share of goes that ended with the point flown off
    double inside = 0.0;   // the share of the landings that are in the box
};

// The flame is played the way the graphics card plays it: many points, each started somewhere in
// the square from -1 to 1 and moved on kSettlingGoes times before any landing counts, and then as
// many times again (about as long as the card plays them for a picture). For a flame that
// settles, as nearly all do, that comes to the same as one point played for long. One that never
// settles (moves that do not bring points together: "bent" after a move that only halves, say)
// has no picture of its own, only how far its points have wandered so far; this is then how far
// they have when the card draws them.
const int kSettlingGoes = 40;
inline Measured measure(const Flame& flame, int runs = 500, uint64_t seed = 7) {
    Measured m;
    const Flame ready = readied(flame);
    const int each = 40, steps = runs * each;
    if (moveCount(ready) == 0 || runs < 1) return m;
    Dice dice(seed);
    long long lost = 0;
    std::vector<double> xs(static_cast<size_t>(steps)), ys(static_cast<size_t>(steps));
    for (int run = 0; run < runs; ++run) {
        Player player;
        player.x = dice.next() * 2.0 - 1.0;
        player.y = dice.next() * 2.0 - 1.0;
        for (int i = 0; i < kSettlingGoes; ++i) play(ready, player, dice);
        player.lost = 0;
        for (int i = 0; i < each; ++i) {
            play(ready, player, dice);
            xs[static_cast<size_t>(run * each + i)] = player.x;
            ys[static_cast<size_t>(run * each + i)] = player.y;
        }
        lost += player.lost;
    }
    m.lost = static_cast<double>(lost) / steps;
    const auto span = [steps](std::vector<double> values, double& low, double& high) {
        const size_t cut = static_cast<size_t>(steps / 100);
        std::nth_element(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(cut), values.end());
        low = values[cut];
        std::nth_element(values.begin(), values.end() - 1 - static_cast<std::ptrdiff_t>(cut), values.end());
        high = values[values.size() - 1 - cut];
    };
    span(xs, m.left, m.right);
    span(ys, m.bottom, m.top);
    if (!(m.right - m.left < kFarthest) || !(m.top - m.bottom < kFarthest)) return m;
    const double roomX = 0.04 * (m.right - m.left) + 1e-6, roomY = 0.04 * (m.top - m.bottom) + 1e-6;
    m.left -= roomX;
    m.right += roomX;
    m.bottom -= roomY;
    m.top += roomY;
    const double wide = m.right - m.left, tall = m.top - m.bottom;
    std::vector<int> landed(48 * 48, 0);
    int inside = 0;
    for (int i = 0; i < steps; ++i) {
        const double u = (xs[static_cast<size_t>(i)] - m.left) / wide, v = (ys[static_cast<size_t>(i)] - m.bottom) / tall;
        if (!(u >= 0.0 && u < 1.0 && v >= 0.0 && v < 1.0)) continue;
        ++landed[static_cast<size_t>(static_cast<int>(v * 48.0) * 48 + static_cast<int>(u * 48.0))];
        ++inside;
    }
    int squares = 0, most = 0;
    for (int count : landed) {
        squares += count > 0 ? 1 : 0;
        most = std::max(most, count);
    }
    m.fill = squares / (48.0 * 48.0);
    m.busiest = inside > 0 ? static_cast<double>(most) / inside : 1.0;
    m.inside = static_cast<double>(inside) / steps;
    m.finite = true;
    return m;
}

// The area that "spread evenly" is measured over, for how bright the picture is: the part of its
// box that the flame fills.
inline double areaOf(const Measured& m) {
    if (!m.finite) return 4.0;
    return std::max(m.right - m.left, 0.05) * std::max(m.top - m.bottom, 0.05) * std::min(std::max(m.fill, 0.05), 1.0);
}

// A flame is mostly wisps, far fainter than its bright core, and they are what is looked at. So it
// is counted as if its box were this many times bigger than it is: the canvas that counts then
// throws that many times the points before it calls the picture done, and shows every place that
// much brighter, which is the same as lifting the faint parts without lifting their grain.
const double kExposure = 4.0;
inline double countedArea(const Measured& m) {
    return kExposure * areaOf(m);
}

// A flame kept turning changes size as it goes: several times over, some of them. This is the one
// measure that serves it all the way round, so that neither the view nor the brightness jumps
// about as it turns. The flame is measured at twelve turns, evenly round. The box is one that
// holds ten of the twelve boxes at each of its edges (at its widest the flame runs off the edges
// for a moment, which is better than being small all the rest of the time); and the fill is set
// so that the area (areaOf) is the middle one of the twelve. The flame's own turn makes no difference.
inline Measured measureRound(const Flame& flame) {
    const int turns = 12;
    Flame turned = flame;
    std::vector<double> lefts, rights, bottoms, tops, areas;
    double lost = 0.0, busiest = 0.0, inside = 0.0;
    for (int i = 0; i < turns; ++i) {
        turned.turn = 360.0 * i / turns;
        const Measured m = measure(turned);
        if (!m.finite) return m;
        lefts.push_back(m.left);
        rights.push_back(m.right);
        bottoms.push_back(m.bottom);
        tops.push_back(m.top);
        areas.push_back(areaOf(m));
        lost = std::max(lost, m.lost);
        busiest = std::max(busiest, m.busiest);
        inside += m.inside / turns;
    }
    for (std::vector<double>* values : {&lefts, &rights, &bottoms, &tops, &areas}) std::sort(values->begin(), values->end());
    Measured round;
    round.finite = true;
    round.left = lefts[2];
    round.right = rights[turns - 3];
    round.bottom = bottoms[2];
    round.top = tops[turns - 3];
    const double wide = std::max(round.right - round.left, 0.05), tall = std::max(round.top - round.bottom, 0.05);
    round.fill = std::min(std::max(0.5 * (areas[turns / 2 - 1] + areas[turns / 2]) / (wide * tall), 0.05), 1.0);
    round.lost = lost;
    round.busiest = busiest;
    round.inside = inside;
    return round;
}

// The view a measured flame opens in: its box with a little room above and below, and across no
// more than a share of the picture's width, which leaves the panels at the sides clear of it.
// (Fitted for a picture 16 wide and 9 tall; a picture of another shape keeps its width.)
struct Fitted {
    double x = 0.0, y = 0.0, height = 4.0;
};
inline Fitted fitted(const Measured& m) {
    const double room = 1.2, widthUsed = 0.66;
    const double wide = m.right - m.left, tall = m.top - m.bottom;
    if (!m.finite || !(wide >= 0.0) || !(tall >= 0.0)) return {};
    return {(m.left + m.right) * 0.5, (m.bottom + m.top) * 0.5, std::max({tall * room, wide * 9.0 / 16.0 / widthUsed, 0.25})};
}

// ---- Making one up ------------------------------------------------------------------------------

// Whether a flame is worth looking at: it stays where it can be seen, it is spread over a fair part
// of its box and not gathered into a blot or a few specks, and its box is a shape a picture can hold.
inline bool worthLooking(const Measured& m) {
    if (!m.finite || m.lost > 0.002) return false;
    const double wide = m.right - m.left, tall = m.top - m.bottom;
    if (wide < 0.3 || tall < 0.3 || wide > 40.0 || tall > 40.0) return false;
    if (wide > 5.0 * tall || tall > 5.0 * wide) return false;
    return m.fill > 0.22 && m.fill < 0.75 && m.busiest < 0.05;
}

// The bends a made-up flame is given: those that give shapely pictures more often than not.
inline int shapelyBend(uint64_t pick) {
    static const int kShapely[] = {kSinusoidal, kSpherical, kSwirl, kHorseshoe, kPolar,   kHandkerchief, kHeart,  kDisc,   kSpiral,
                                   kHyperbolic, kDiamond,   kEx,    kJulia,     kFisheye, kEyefish,      kBubble, kCosine, kExponential};
    return kShapely[pick % (sizeof(kShapely) / sizeof(kShapely[0]))];
}

// A flame made up by throwing dice for everything, whatever comes of it. Every number is rounded
// to three places, so that what a scene keeps is exactly what was made.
inline Flame madeUp(uint64_t seed) {
    Dice dice(seed);
    const auto rounded = [](double value) { return std::round(value * 1000.0) / 1000.0; };
    Flame flame;
    const int count = 2 + static_cast<int>(dice.bits() % 3);  // two, three or four moves
    int order[kMostMoves] = {0, 1, 2, 3, 4};
    for (int i = count - 1; i > 0; --i) std::swap(order[i], order[static_cast<int>(dice.bits() % static_cast<uint64_t>(i + 1))]);
    for (int i = 0; i < count; ++i) {
        Move& move = flame.moves[i];
        // The plain part: a turn, a stretch that shrinks (one way more than the other), another turn.
        const double turn = dice.next() * 2.0 * kPi, lean = dice.next() * 2.0 * kPi;
        const double longer = 0.4 + 0.55 * dice.next(), shorter = longer * (0.55 + 0.45 * dice.next());
        const double c1 = std::cos(turn), s1 = std::sin(turn), c2 = std::cos(lean), s2 = std::sin(lean);
        move.a = rounded(c1 * longer * c2 - s1 * shorter * s2);
        move.b = rounded(-c1 * longer * s2 - s1 * shorter * c2);
        move.c = rounded(s1 * longer * c2 + c1 * shorter * s2);
        move.d = rounded(-s1 * longer * s2 + c1 * shorter * c2);
        move.e = rounded(dice.next() * 2.4 - 1.2);
        move.f = rounded(dice.next() * 2.4 - 1.2);
        move.chance = rounded(0.4 + 0.6 * dice.next());
        move.colour = rounded(count > 1 ? static_cast<double>(order[i]) / (count - 1) : 0.5);
        move.first = shapelyBend(dice.bits());
        // As often as not the second way is no bend at all, which keeps some of the plain move.
        move.second = dice.bits() % 2 == 0 ? static_cast<int>(kLinear) : shapelyBend(dice.bits());
        move.mix = rounded(move.second == move.first ? 0.0 : 0.15 + 0.4 * dice.next());
    }
    return flame;
}

// The `turn`-th made-up flame that is worth looking at: the same turn always gives the same flame.
inline Flame surprise(int turn) {
    for (uint64_t attempt = 0; attempt < 400; ++attempt) {
        const Flame flame = madeUp(static_cast<uint64_t>(turn) * 1000 + attempt);
        if (worthLooking(measure(flame))) return flame;
    }
    return madeUp(static_cast<uint64_t>(turn) * 1000);
}

// The flame the module opens with: one that Surprise me made, kept here number for number so that
// it stays the same whatever becomes of the dice.
inline const Flame& openingFlame() {
    static const Flame flame = [] {
        Flame made;
        //                a       b       c       d       e       f      chance colour first        second    mix
        made.moves[0] = {-0.631, 0.337, -0.647, -0.446, -0.968, -0.195, 0.976, 0.5, kHyperbolic, kDiamond, 0.212};
        made.moves[1] = {0.516, 0.277, -0.038, 0.837, 0.308, -0.066, 0.404, 1.0, kBubble, kLinear, 0.26};
        made.moves[2] = {0.623, -0.663, 0.612, 0.652, 0.113, -0.505, 0.708, 0.0, kHandkerchief, kLinear, 0.289};
        return made;
    }();
    return flame;
}

}  // namespace uc::modules::flames
