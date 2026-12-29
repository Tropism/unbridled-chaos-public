// The chaos game: a point is moved, over and over, by one of a few simple moves picked by throwing
// dice, and where it lands builds up into a picture. In the game as it is usually told the moves are
// "jump half-way to one of three corners", and the picture is Sierpinski's triangle. With other
// moves (each shrinks the whole plane, and may turn, lean or shift it) the same game draws a fern, a
// dragon, a snowflake's edge.
//
// Plain arithmetic, so the tests can run it on the processor and compare it with what the shader does.
#pragma once
#include <cmath>
#include <cstdint>

namespace uc::modules::chaosgame {

// The most moves a game can have (the Corners game: ten corners, the middles of ten sides and the centre).
const int kMostMoves = 24;
const int kMostCorners = 10;

// One move: the point (x, y) goes to (a x + b y + e, c x + d y + f). It is picked `chance` times in
// every (the chances' total).
struct Move {
    double a = 0.0, b = 0.0, c = 0.0, d = 0.0, e = 0.0, f = 0.0;
    double chance = 1.0;
};

struct Game {
    Move moves[kMostMoves];
    int count = 0;
    // The first `corners` moves are jumps towards the corners of a polygon, in order round it, and
    // `barred` says which of them may not follow which: bit k set means that after a jump towards
    // one corner the next may not be towards the corner k places further round (anticlockwise).
    // Moves that are not corners can always follow, and be followed by, anything.
    int corners = 0;
    uint32_t barred = 0;
};

inline void applyMove(const Move& m, double& x, double& y) {
    const double nx = m.a * x + m.b * y + m.e;
    const double ny = m.c * x + m.d * y + m.f;
    x = nx;
    y = ny;
}

// Whether move `next` may follow move `last` (-1: there was none).
inline bool mayFollow(const Game& game, int last, int next) {
    if (last < 0 || last >= game.corners || next >= game.corners) return true;
    const int round = (next - last + game.corners) % game.corners;
    return ((game.barred >> round) & 1u) == 0;
}

// The move a throw of the dice picks: `throwOf` is a number from 0 up to (not including) 1. Each move
// that may follow the last has its chance's share of that range, in order.
inline int choose(const Game& game, int last, double throwOf) {
    double total = 0.0;
    for (int i = 0; i < game.count; ++i)
        if (mayFollow(game, last, i)) total += game.moves[i].chance;
    const double wanted = throwOf * total;
    double sofar = 0.0;
    int chosen = last >= 0 ? last : 0;
    for (int i = 0; i < game.count; ++i) {
        if (!mayFollow(game, last, i)) continue;
        chosen = i;
        sofar += game.moves[i].chance;
        if (wanted < sofar) break;
    }
    return chosen;
}

// ---- A game of your own -------------------------------------------------------------------------
// Any game's moves can be taken over and changed by hand. Each move is then shown as a frame: where
// it puts a box drawn round the whole picture. Three of the frame's corners say all there is to
// say about the move, and are what is dragged.

const int kMostOwnMoves = 8;
const int kFewestOwnMoves = 2;
// No move may stretch anything by more than this (a move that does not shrink gives no picture).
const double kMostStretch = 0.95;
// A frame keeps at least this share of the box's area: one squeezed to nothing is still a move
// that can be found and pulled out again, and the stem of the fern is exactly that.
const double kLeastChance = 0.01;

// The box the frames are copies of.
struct Box {
    double left = -1.0, bottom = -1.0, right = 1.0, top = 1.0;
};

// A frame: where a move puts the box's bottom left corner, its bottom right and its top left.
struct Frame3 {
    double x[3] = {0.0, 0.0, 0.0};
    double y[3] = {0.0, 0.0, 0.0};
};

inline Frame3 frameOf(const Move& m, const Box& box) {
    const double px[3] = {box.left, box.right, box.left}, py[3] = {box.bottom, box.bottom, box.top};
    Frame3 frame;
    for (int i = 0; i < 3; ++i) {
        frame.x[i] = px[i];
        frame.y[i] = py[i];
        applyMove(m, frame.x[i], frame.y[i]);
    }
    return frame;
}

// The move that puts the box where the frame is. (Its chance is left as it comes.)
inline Move moveOnto(const Frame3& frame, const Box& box) {
    const double wide = box.right - box.left, tall = box.top - box.bottom;
    Move m;
    m.a = (frame.x[1] - frame.x[0]) / wide;
    m.c = (frame.y[1] - frame.y[0]) / wide;
    m.b = (frame.x[2] - frame.x[0]) / tall;
    m.d = (frame.y[2] - frame.y[0]) / tall;
    m.e = frame.x[0] - (m.a * box.left + m.b * box.bottom);
    m.f = frame.y[0] - (m.c * box.left + m.d * box.bottom);
    return m;
}

// The most a move stretches anything (the larger stretch of its four numbers).
inline double stretchOf(const Move& m) {
    const double sum = m.a * m.a + m.b * m.b + m.c * m.c + m.d * m.d, det = m.a * m.d - m.b * m.c;
    return std::sqrt((sum + std::sqrt(std::fmax(sum * sum - 4.0 * det * det, 0.0))) * 0.5);
}

// How often a move should be picked for the picture to come out evenly lit: by the share of the
// whole that its copy covers, but never so seldom that a thin copy does not show.
inline double chanceBySize(const Move& m) {
    return std::fmax(std::fabs(m.a * m.d - m.b * m.c), kLeastChance);
}

// A move with nothing in it: what an unused place in a game of the user's own holds.
inline Move noMove() {
    Move m;
    m.chance = 0.0;
    return m;
}

// A new frame for a game that has these already: half the box's size, upright, and set at
// whichever of sixteen places round the box's middle is furthest from the first corners of the
// frames there are, so that it is never laid on top of one (they would be taken hold of as one).
inline Move addedMove(const Box& box, const Move* moves, int count) {
    const double cx = (box.left + box.right) * 0.5, cy = (box.bottom + box.top) * 0.5;
    const double wide = box.right - box.left, tall = box.top - box.bottom;
    double bestX = cx, bestY = cy, bestRoom = -1.0;
    for (int k = 0; k < 16; ++k) {
        const double angle = 2.399963229728653 * (count + k);  // (the golden angle: evenly round, in any number)
        const double px = cx + 0.2 * wide * std::cos(angle), py = cy + 0.2 * tall * std::sin(angle);
        // (The new frame's first corner is half way from (px, py) to the box's bottom left.)
        const double cornerX = px - 0.25 * wide, cornerY = py - 0.25 * tall;
        double room = 1e300;
        for (int i = 0; i < count; ++i) {
            double x = box.left, y = box.bottom;
            applyMove(moves[i], x, y);
            room = std::fmin(room, std::hypot((x - cornerX) / wide, (y - cornerY) / tall));
        }
        if (room > bestRoom + 1e-9) {
            bestRoom = room;
            bestX = px;
            bestY = py;
        }
    }
    Move m;
    m.a = 0.5;
    m.d = 0.5;
    m.e = bestX - 0.5 * cx;
    m.f = bestY - 0.5 * cy;
    return m;
}

// A move that stretches more than a move may (out of a scene written by hand), made smaller
// until it does not. Its shift is left alone.
inline Move withinStretch(Move m) {
    const double stretch = stretchOf(m);
    if (stretch > kMostStretch * (1.0 + 1e-6)) {
        const double by = kMostStretch / stretch;
        m.a *= by;
        m.b *= by;
        m.c *= by;
        m.d *= by;
    }
    return m;
}

// The frame with one corner taken to (x, y). The first corner carries the whole frame with it;
// the other two move alone, and reshape it. If the move that results would stretch too much, the
// corner goes to the place nearest (x, y) that it may: it slides along the limit after the pointer.
//
// (With the frame's other side u fixed, the side v being dragged may be anywhere in an ellipse
// round the first corner: as long as the limit s across u, and only the square root of
// s squared - |u| squared along it. A side at the limit leaves the other no room but straight
// across.)
inline Frame3 frameDragged(const Frame3& frame, const Box& box, int corner, double x, double y) {
    if (corner < 0 || corner > 2 || !std::isfinite(x) || !std::isfinite(y)) return frame;
    Frame3 moved = frame;
    if (corner == 0) {
        const double dx = x - frame.x[0], dy = y - frame.y[0];
        for (int i = 0; i < 3; ++i) {
            moved.x[i] += dx;
            moved.y[i] += dy;
        }
        return moved;
    }
    moved.x[corner] = x;
    moved.y[corner] = y;
    if (stretchOf(moveOnto(moved, box)) <= kMostStretch) return moved;
    // Both sides in the move's own units (a side of the box is 1).
    const double mine = corner == 1 ? box.right - box.left : box.top - box.bottom;
    const double other = corner == 1 ? box.top - box.bottom : box.right - box.left;
    const double vx = (x - frame.x[0]) / mine, vy = (y - frame.y[0]) / mine;
    const double ux = (frame.x[3 - corner] - frame.x[0]) / other, uy = (frame.y[3 - corner] - frame.y[0]) / other;
    const double limit = kMostStretch * (1.0 - 1e-9), length = std::hypot(ux, uy);
    // Along u, and across it.
    const double alongX = length > 1e-12 ? ux / length : 1.0, alongY = length > 1e-12 ? uy / length : 0.0;
    const double wanted = vx * alongX + vy * alongY, wantedAcross = -vx * alongY + vy * alongX;
    const double room = std::sqrt(std::fmax(limit * limit - length * length, 0.0));
    // The nearest place on the ellipse's edge: the best of many round it, then closed in on.
    const auto away = [&](double turn) { return std::hypot(room * std::cos(turn) - wanted, limit * std::sin(turn) - wantedAcross); };
    const int kTried = 256;
    const double step = 6.283185307179586 / kTried;
    double best = 0.0, bestAway = 1e300;
    for (int n = 0; n < kTried; ++n) {
        const double here = away(n * step);
        if (here < bestAway) {
            bestAway = here;
            best = n * step;
        }
    }
    double low = best - step, high = best + step;
    for (int n = 0; n < 60; ++n) {
        const double first = low + (high - low) / 3.0, second = high - (high - low) / 3.0;
        if (away(first) < away(second))
            high = second;
        else
            low = first;
    }
    const double turn = (low + high) * 0.5, along = room * std::cos(turn), across = limit * std::sin(turn);
    moved.x[corner] = frame.x[0] + (along * alongX - across * alongY) * mine;
    moved.y[corner] = frame.y[0] + (along * alongY + across * alongX) * mine;
    return moved;
}

// ---- The games ----------------------------------------------------------------------------------

enum GameKind { kCornersGame = 0, kFern, kDragon, kLevy, kKoch, kOwnGame, kOwnCurve, kGames };

// A curve of your own: a line from (0, 0) to (1, 0) with bends in it, each stretch of which is
// a small copy of the whole curve. The most and fewest bends (there is one more stretch than
// bends), and how short and how long a stretch may be dragged: long enough to be seen, and
// short enough to be a move that shrinks things, with a little to spare.
const int kMostBends = 7;
const int kFewestBends = 1;
const double kShortestStretch = 0.02;
const double kLongestStretch = 0.94;

// The nearest place to (x, y) where a bend may be, given the points before and after it on
// the line: no nearer either than the shortest stretch, and no further than the longest. That
// place is (x, y) itself if it will do; or (x, y) brought within reach of one of the two,
// straight towards it or away; or a place where a limit about one crosses a limit about the
// other. False, and (x, y) left alone, if there is no place at all (the two points are too
// close together or too far apart).
inline bool bendWithinReach(double beforeX, double beforeY, double afterX, double afterY, double& x, double& y) {
    // (A little inside the limits, so that rounding to a float afterwards leaves it within them.)
    const double least = kShortestStretch + 1e-5, most = kLongestStretch - 1e-5;
    const auto fits = [&](double px, double py) {
        const double first = std::hypot(px - beforeX, py - beforeY), second = std::hypot(px - afterX, py - afterY);
        // (With a hair's allowance: the places tried lie right on the limits.)
        return first >= least - 1e-9 && first <= most + 1e-9 && second >= least - 1e-9 && second <= most + 1e-9;
    };
    if (fits(x, y)) return true;
    double bestX = 0.0, bestY = 0.0, best = -1.0;
    const auto offer = [&](double px, double py) {
        if (!fits(px, py)) return;
        const double away = std::hypot(px - x, py - y);
        if (best < 0.0 || away < best) best = away, bestX = px, bestY = py;
    };
    const auto reined = [&](double fromX, double fromY) {
        const double dx = x - fromX, dy = y - fromY, length = std::hypot(dx, dy);
        const double wanted = length < least ? least : (length > most ? most : length);
        // (Right on the point there is no way to go but some way: to the right.)
        offer(fromX + (length > 1e-12 ? dx / length : 1.0) * wanted, fromY + (length > 1e-12 ? dy / length : 0.0) * wanted);
    };
    reined(beforeX, beforeY);
    reined(afterX, afterY);
    const double gapX = afterX - beforeX, gapY = afterY - beforeY, gap = std::hypot(gapX, gapY);
    const double limits[2] = {least, most};
    if (gap > 1e-12)
        for (const double fromBefore : limits)
            for (const double fromAfter : limits) {
                const double along = (gap * gap + fromBefore * fromBefore - fromAfter * fromAfter) / (2.0 * gap);
                const double across = std::sqrt(std::fmax(fromBefore * fromBefore - along * along, 0.0));
                const double footX = beforeX + gapX / gap * along, footY = beforeY + gapY / gap * along;
                offer(footX - gapY / gap * across, footY + gapX / gap * across);
                offer(footX + gapY / gap * across, footY - gapX / gap * across);
            }
    if (best < 0.0) return false;
    x = bestX, y = bestY;
    return true;
}

// What may follow what, in the Corners game.
enum Rule { kAnyCorner = 0, kNotTheSame, kNotTheNext, kNotTwoRound, kNotANeighbour, kRules };
// Places to aim for besides the corners.
enum Extras { kNoExtras = 0, kTheCentre, kSideMiddles, kCentreAndSideMiddles, kExtrasChoices };

struct Settings {
    int kind = kCornersGame;
    // The Corners game
    int corners = 3;
    double jump = 0.5;   // the share of the way to the corner that the point goes
    double twist = 0.0;  // and how far it is swung round the corner as it goes, in degrees
    int rule = kAnyCorner;
    int extras = kNoExtras;
    // Where the corners are, if they have been put somewhere by hand: otherwise they stand in
    // a ring (cornerPlace).
    bool placed = false;
    double cornerX[kMostCorners] = {}, cornerY[kMostCorners] = {};
    // The others: the one number each can be changed by
    double fernCurl = 0.04;
    double dragonAngle = 45.0;
    double levyAngle = 45.0;
    double kochAngle = 60.0;
    // A game of your own: its moves.
    int ownCount = 0;
    Move own[kMostOwnMoves];
    // A curve of your own: the bends in its line, in order from (0, 0) to (1, 0). To begin
    // with they are Koch's: a tent on the middle third. (The places past the third are where
    // bends would be if a scene written by hand asked for more and did not say where.)
    int bends = 3;
    double bendX[kMostBends] = {1.0 / 3.0, 0.5, 2.0 / 3.0, 0.75, 0.8, 0.85, 0.9};
    double bendY[kMostBends] = {0.0, 0.28867513459481287, 0.0, 0.1, -0.1, 0.1, -0.1};
};

// How many stretches the curve's line has: one more than its bends.
inline int stretchesOf(const Settings& s) {
    return (s.bends < kFewestBends ? kFewestBends : (s.bends > kMostBends ? kMostBends : s.bends)) + 1;
}

// Point `i` of the curve's line: 0 is its start, then its bends in order, then its end.
inline void curvePoint(const Settings& s, int i, double& x, double& y) {
    if (i <= 0) {
        x = 0.0, y = 0.0;
    } else if (i >= stretchesOf(s)) {
        x = 1.0, y = 0.0;
    } else {
        x = s.bendX[i - 1], y = s.bendY[i - 1];
    }
}

// How long stretch `i` of the line is (as a move it is no longer than a move may stretch things).
inline double stretchLength(const Settings& s, int i) {
    double px = 0.0, py = 0.0, qx = 0.0, qy = 0.0;
    curvePoint(s, i, px, py);
    curvePoint(s, i + 1, qx, qy);
    return std::fmin(std::hypot(qx - px, qy - py), kMostStretch);
}

// The curve is one copy of itself on each stretch, as much smaller as the stretch is shorter
// than the whole line. If the copies keep clear of each other, its dimension is the number D
// for which the stretches' lengths, each raised to the power D, add up to 1 (Moran's equation).
// If they overlap the true dimension is no more than this, and never more than a plane's 2.
inline double curveDimension(const Settings& s) {
    const int count = stretchesOf(s);
    const auto sum = [&](double d) {
        double total = 0.0;
        for (int i = 0; i < count; ++i) total += std::pow(stretchLength(s, i), d);
        return total;
    };
    double low = 0.0, high = 1.0;
    while (sum(high) > 1.0 && high < 1e6) high *= 2.0;
    for (int n = 0; n < 80; ++n) {
        const double middle = 0.5 * (low + high);
        (sum(middle) > 1.0 ? low : high) = middle;
    }
    return 0.5 * (low + high);
}

const double kPi = 3.14159265358979323846;

// The place of corner `k` of `corners`: on a circle of radius 1 about the middle, in order
// anticlockwise, turned so that the polygon stands on a flat side.
inline void cornerPlace(int corners, int k, double& x, double& y) {
    const double angle = (-90.0 + 180.0 / corners + k * 360.0 / corners) * kPi / 180.0;
    x = std::cos(angle);
    y = std::sin(angle);
}

// Where corner `k` of the Corners game's `corners` is: where it was put, or its place in the
// ring.
inline void cornerOf(const Settings& s, int corners, int k, double& x, double& y) {
    if (s.placed) {
        x = s.cornerX[k];
        y = s.cornerY[k];
    } else {
        cornerPlace(corners, k, x, y);
    }
}

// A jump of `jump` of the way towards (tx, ty), swung `twist` degrees round it.
inline Move jumpTowards(double tx, double ty, double jump, double twist) {
    const double keep = 1.0 - jump, turn = twist * kPi / 180.0;
    Move m;
    m.a = keep * std::cos(turn);
    m.b = -keep * std::sin(turn);
    m.c = keep * std::sin(turn);
    m.d = keep * std::cos(turn);
    m.e = tx - (m.a * tx + m.b * ty);
    m.f = ty - (m.c * tx + m.d * ty);
    return m;
}

// The move that takes the stretch from (0, 0) to (1, 0) on to the stretch from (px, py) to (qx, qy).
inline Move ontoStretch(double px, double py, double qx, double qy) {
    Move m;
    m.a = qx - px;
    m.b = -(qy - py);
    m.c = qy - py;
    m.d = qx - px;
    m.e = px;
    m.f = py;
    return m;
}

// Which corners the rule bars, for this many of them. A rule that would leave fewer than two corners
// to choose from is not applied (the point would only walk into a corner and stay there).
inline uint32_t barredBy(int rule, int corners) {
    uint32_t barred = 0;
    switch (rule) {
    case kNotTheSame:
        barred = 1u;
        break;
    case kNotTheNext:
        barred = 1u << 1;
        break;
    case kNotTwoRound:
        barred = 1u << (2 % corners);
        break;
    case kNotANeighbour:
        barred = (1u << 1) | (1u << (corners - 1));
        break;
    default:
        break;
    }
    int left = 0;
    for (int k = 0; k < corners; ++k)
        if (((barred >> k) & 1u) == 0) ++left;
    return left >= 2 ? barred : 0u;
}

inline Game gameFor(const Settings& s) {
    Game game;
    switch (s.kind) {
    case kFern: {
        // Barnsley's fern: the stem, the fern itself made a little smaller (each frond becomes the
        // next one up), and the lowest frond on either side. The curl is how far each frond is
        // turned from the one below.
        const Move stem{0.0, 0.0, 0.0, 0.16, 0.0, 0.0, 0.01};
        const Move smaller{0.85, s.fernCurl, -s.fernCurl, 0.85, 0.0, 1.6, 0.85};
        const Move left{0.2, -0.26, 0.23, 0.22, 0.0, 1.6, 0.07};
        const Move right{-0.15, 0.28, 0.26, 0.24, 0.0, 0.44, 0.07};
        game.moves[0] = stem;
        game.moves[1] = smaller;
        game.moves[2] = left;
        game.moves[3] = right;
        game.count = 4;
        break;
    }
    case kDragon:
    case kLevy: {
        // Two copies of the whole, each standing on one of the two equal sides of a triangle raised
        // on the stretch from (0, 0) to (1, 0). In Lévy's curve both run forwards; in the dragon the
        // second runs backwards.
        const double angle = (s.kind == kDragon ? s.dragonAngle : s.levyAngle) * kPi / 180.0;
        const double px = 0.5, py = 0.5 * std::tan(angle);  // the top of the triangle
        game.moves[0] = ontoStretch(0.0, 0.0, px, py);
        game.moves[1] = s.kind == kDragon ? ontoStretch(1.0, 0.0, px, py) : ontoStretch(px, py, 1.0, 0.0);
        game.count = 2;
        break;
    }
    case kKoch: {
        // Four copies of the whole: the stretch from (0, 0) to (1, 0) with a tent raised on its
        // middle, whose sides rise at the angle.
        const double angle = s.kochAngle * kPi / 180.0;
        const double side = 1.0 / (2.0 + 2.0 * std::cos(angle));  // the length of each of the four
        const double tx = 0.5, ty = side * std::sin(angle);       // the top of the tent
        game.moves[0] = ontoStretch(0.0, 0.0, side, 0.0);
        game.moves[1] = ontoStretch(side, 0.0, tx, ty);
        game.moves[2] = ontoStretch(tx, ty, 1.0 - side, 0.0);
        game.moves[3] = ontoStretch(1.0 - side, 0.0, 1.0, 0.0);
        game.count = 4;
        break;
    }
    case kOwnCurve: {
        // One copy of the whole on each stretch of the line, the same way round. A copy is
        // landed in as often as its share of the curve, which is its length to the power of
        // the curve's dimension: so the whole curve is drawn evenly, long stretches and short.
        const int count = stretchesOf(s);
        const double dimension = std::fmin(curveDimension(s), 2.0);
        for (int i = 0; i < count; ++i) {
            double px = 0.0, py = 0.0, qx = 0.0, qy = 0.0;
            curvePoint(s, i, px, py);
            curvePoint(s, i + 1, qx, qy);
            game.moves[i] = withinStretch(ontoStretch(px, py, qx, qy));
            // (Not none at all, for a stretch of no length in a scene written by hand.)
            game.moves[i].chance = std::fmax(std::pow(stretchLength(s, i), dimension), 1e-6);
        }
        game.count = count;
        break;
    }
    case kOwnGame: {
        game.count = s.ownCount < 0 ? 0 : (s.ownCount > kMostOwnMoves ? kMostOwnMoves : s.ownCount);
        for (int i = 0; i < game.count; ++i) {
            game.moves[i] = s.own[i];
            // (A chance that is not one, in a scene written by hand, is made up from the move's
            // size.)
            if (!(s.own[i].chance > 0.0)) game.moves[i].chance = chanceBySize(s.own[i]);
        }
        break;
    }
    case kCornersGame:
    default: {
        const int corners = s.corners < 3 ? 3 : (s.corners > kMostCorners ? kMostCorners : s.corners);
        double x[kMostCorners], y[kMostCorners];
        // The middle: of the ring, or of corners put by hand (the average of them).
        double middleX = 0.0, middleY = 0.0;
        for (int k = 0; k < corners; ++k) {
            cornerOf(s, corners, k, x[k], y[k]);
            game.moves[game.count++] = jumpTowards(x[k], y[k], s.jump, s.twist);
            if (s.placed) {
                middleX += x[k] / corners;
                middleY += y[k] / corners;
            }
        }
        game.corners = corners;
        game.barred = barredBy(s.rule, corners);
        if (s.extras == kSideMiddles || s.extras == kCentreAndSideMiddles)
            for (int k = 0; k < corners; ++k) {
                const int next = (k + 1) % corners;
                game.moves[game.count++] = jumpTowards((x[k] + x[next]) * 0.5, (y[k] + y[next]) * 0.5, s.jump, s.twist);
            }
        if (s.extras == kTheCentre || s.extras == kCentreAndSideMiddles)
            game.moves[game.count++] = jumpTowards(middleX, middleY, s.jump, s.twist);
        break;
    }
    }
    return game;
}

// ---- Playing it on the processor ----------------------------------------------------------------

// A well-mixed number from 0 up to (not including) 1, from a counter.
inline double mixedShare(uint64_t n) {
    n += 0x9E3779B97F4A7C15ull;
    n = (n ^ (n >> 30)) * 0xBF58476D1CE4E5B9ull;
    n = (n ^ (n >> 27)) * 0x94D049BB133111EBull;
    n ^= n >> 31;
    return static_cast<double>(n >> 11) * (1.0 / 9007199254740992.0);
}

// One player: where the point is, and the move it last made.
struct Player {
    double x = 0.0, y = 0.0;
    int last = -1;
    uint64_t throws = 0;  // how many times the dice have been thrown: the same count gives the same throw
};

inline void play(const Game& game, Player& player) {
    if (game.count <= 0) return;
    player.last = choose(game, player.last, mixedShare(player.throws++));
    applyMove(game.moves[player.last], player.x, player.y);
}

// What playing for a while says about a game: the box its picture fits in, and the share of a 48 x 48
// grid laid over that box that the point visits (a thin curve visits little of it).
struct Measured {
    bool finite = true;
    double left = 0.0, right = 0.0, bottom = 0.0, top = 0.0;
    double fill = 1.0;
};

inline Measured measure(const Game& game, int steps = 20000) {
    Measured m;
    Player player;
    for (int i = 0; i < 200; ++i) play(game, player);
    m.left = m.right = player.x;
    m.bottom = m.top = player.y;
    const Player from = player;
    for (int i = 0; i < steps; ++i) {
        play(game, player);
        if (!std::isfinite(player.x) || !std::isfinite(player.y)) {
            m.finite = false;
            return m;
        }
        m.left = std::fmin(m.left, player.x);
        m.right = std::fmax(m.right, player.x);
        m.bottom = std::fmin(m.bottom, player.y);
        m.top = std::fmax(m.top, player.y);
    }
    const double wide = std::fmax(m.right - m.left, 1e-9), tall = std::fmax(m.top - m.bottom, 1e-9);
    bool seen[48 * 48] = {};
    int count = 0;
    player = from;
    for (int i = 0; i < steps; ++i) {
        play(game, player);
        const int cx = static_cast<int>(std::fmin(47.0, std::fmax(0.0, (player.x - m.left) / wide * 48.0)));
        const int cy = static_cast<int>(std::fmin(47.0, std::fmax(0.0, (player.y - m.bottom) / tall * 48.0)));
        if (!seen[cy * 48 + cx]) {
            seen[cy * 48 + cx] = true;
            ++count;
        }
    }
    m.fill = count / (48.0 * 48.0);
    return m;
}

// How thin a picture is, judged from the share of that grid it touches: 2 for one that fills its
// box, 1 for a plain line, between for a fractal. (Rough: a box 48 squares across is touched by
// about 48 to the power of the dimension of them. Sierpinski's triangle, whose dimension is 1.585,
// comes out near 1.7.)
inline double dimensionFrom(double fill) {
    if (!(fill > 0.0)) return 1.0;
    const double dimension = 2.0 + std::log(fill) / std::log(48.0);
    return dimension < 1.0 ? 1.0 : (dimension > 2.0 ? 2.0 : dimension);
}

// How much nearer two points are brought by the move that shrinks least: under 1 means the game
// draws the same picture wherever the point starts. (The larger stretch of the move's four numbers.)
inline double leastShrink(const Game& game) {
    double most = 0.0;
    for (int i = 0; i < game.count; ++i) {
        const Move& m = game.moves[i];
        const double sum = m.a * m.a + m.b * m.b + m.c * m.c + m.d * m.d, det = m.a * m.d - m.b * m.c;
        const double root = std::sqrt(std::fmax(sum * sum - 4.0 * det * det, 0.0));
        most = std::fmax(most, std::sqrt((sum + root) * 0.5));
    }
    return most;
}

}  // namespace uc::modules::chaosgame
