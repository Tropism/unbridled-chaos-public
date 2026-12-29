// The chaos game: the moves' sums, the dice and the rules about which corner may follow which, facts
// known about the pictures, and the picture the graphics card builds up against the same game played
// on the processor.
#include "FieldCheck.h"
#include "Heavy.h"
#include "chaosgame/Games.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <string>
#include <vector>

using namespace uc::modules::chaosgame;

namespace {

Settings cornersGame(int corners, double jump = 0.5, int rule = kAnyCorner, int extras = kNoExtras, double twist = 0.0) {
    Settings s;
    s.kind = kCornersGame;
    s.corners = corners;
    s.jump = jump;
    s.rule = rule;
    s.extras = extras;
    s.twist = twist;
    return s;
}

Settings ofKind(int kind) {
    Settings s;
    s.kind = kind;
    if (kind == kOwnGame) {  // as the module starts one: with the fern's moves
        Settings fern;
        fern.kind = kFern;
        const Game game = gameFor(fern);
        s.ownCount = game.count;
        for (int i = 0; i < game.count; ++i) s.own[i] = game.moves[i];
    }
    return s;
}

uc::Module* chaosGame(uc::ModuleRegistry& registry) {
    uc::registerAllModules(registry);
    uc::Module* module = registry.find("chaosgame");
    REQUIRE(module != nullptr);
    return module;
}

}  // namespace

TEST_CASE("chaos game: a jump, worked out by hand") {
    // Half-way from (0, 0) towards (1, 0).
    double x = 0.0, y = 0.0;
    applyMove(jumpTowards(1.0, 0.0, 0.5, 0.0), x, y);
    CHECK(x == doctest::Approx(0.5));
    CHECK(y == doctest::Approx(0.0));
    // A third of the way from (3, 3) towards (0, -3).
    x = 3.0, y = 3.0;
    applyMove(jumpTowards(0.0, -3.0, 1.0 / 3.0, 0.0), x, y);
    CHECK(x == doctest::Approx(2.0));
    CHECK(y == doctest::Approx(1.0));
    // Half-way towards (1, 0) and swung a quarter turn anticlockwise round it: the point was one to
    // the left of the corner, and ends half below it.
    x = 0.0, y = 0.0;
    applyMove(jumpTowards(1.0, 0.0, 0.5, 90.0), x, y);
    CHECK(x == doctest::Approx(1.0));
    CHECK(y == doctest::Approx(-0.5));
    // Past the corner: one and a half times the way.
    x = 0.0, y = 0.0;
    applyMove(jumpTowards(1.0, 2.0, 1.5, 0.0), x, y);
    CHECK(x == doctest::Approx(1.5));
    CHECK(y == doctest::Approx(3.0));
    // The corner itself stays where it is, whatever the jump and the twist.
    x = 0.3, y = -0.7;
    applyMove(jumpTowards(0.3, -0.7, 0.62, 37.0), x, y);
    CHECK(x == doctest::Approx(0.3));
    CHECK(y == doctest::Approx(-0.7));
    // Any move: (2, 3) by a = 1, b = 2, c = 3, d = 4, e = 5, f = 6.
    x = 2.0, y = 3.0;
    applyMove(Move{1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 1.0}, x, y);
    CHECK(x == doctest::Approx(13.0));
    CHECK(y == doctest::Approx(24.0));
}

TEST_CASE("chaos game: the corners are evenly round a circle, and the polygon stands on a side") {
    double x = 0.0, y = 0.0;
    // A triangle: two corners at the bottom, the third straight above the middle.
    cornerPlace(3, 0, x, y);
    CHECK(x == doctest::Approx(std::sqrt(3.0) / 2.0));
    CHECK(y == doctest::Approx(-0.5));
    cornerPlace(3, 1, x, y);
    CHECK(x == doctest::Approx(0.0).epsilon(1e-9));
    CHECK(y == doctest::Approx(1.0));
    cornerPlace(3, 2, x, y);
    CHECK(x == doctest::Approx(-std::sqrt(3.0) / 2.0));
    CHECK(y == doctest::Approx(-0.5));
    // A square with level sides.
    cornerPlace(4, 0, x, y);
    CHECK(x == doctest::Approx(std::sqrt(0.5)));
    CHECK(y == doctest::Approx(-std::sqrt(0.5)));
    cornerPlace(4, 1, x, y);
    CHECK(x == doctest::Approx(std::sqrt(0.5)));
    CHECK(y == doctest::Approx(std::sqrt(0.5)));
    for (int corners = 3; corners <= kMostCorners; ++corners) {
        CAPTURE(corners);
        double lowest = 2.0;
        int atLowest = 0;
        for (int k = 0; k < corners; ++k) {
            cornerPlace(corners, k, x, y);
            CHECK(std::hypot(x, y) == doctest::Approx(1.0));
            if (y < lowest - 1e-9) {
                lowest = y;
                atLowest = 1;
            } else if (std::fabs(y - lowest) < 1e-9) {
                ++atLowest;
            }
        }
        CHECK(atLowest == 2);  // it stands on a side, not on a point
    }
}

TEST_CASE("chaos game: the games' moves") {
    // Corners: one move a corner, then the middles of the sides, then the centre.
    Game game = gameFor(cornersGame(3));
    CHECK(game.count == 3);
    CHECK(game.corners == 3);
    CHECK(game.barred == 0u);
    game = gameFor(cornersGame(4, 2.0 / 3.0, kAnyCorner, kSideMiddles));
    CHECK(game.count == 8);
    CHECK(game.corners == 4);
    game = gameFor(cornersGame(4, 2.0 / 3.0, kAnyCorner, kTheCentre));
    CHECK(game.count == 5);
    game = gameFor(cornersGame(kMostCorners, 0.5, kAnyCorner, kCentreAndSideMiddles));
    CHECK(game.count == 2 * kMostCorners + 1);
    CHECK(game.count <= kMostMoves);
    // A side's middle is where its move leaves the point alone.
    game = gameFor(cornersGame(4, 0.5, kAnyCorner, kSideMiddles));
    double x = std::sqrt(0.5), y = 0.0;  // the middle of the side from corner 0 to corner 1
    applyMove(game.moves[4], x, y);
    CHECK(x == doctest::Approx(std::sqrt(0.5)));
    CHECK(y == doctest::Approx(0.0));

    // Barnsley's fern, as he gave it.
    game = gameFor(ofKind(kFern));
    REQUIRE(game.count == 4);
    CHECK(game.moves[0].d == doctest::Approx(0.16));
    CHECK(game.moves[1].a == doctest::Approx(0.85));
    CHECK(game.moves[1].b == doctest::Approx(0.04));
    CHECK(game.moves[1].c == doctest::Approx(-0.04));
    CHECK(game.moves[1].f == doctest::Approx(1.6));
    CHECK(game.moves[2].b == doctest::Approx(-0.26));
    CHECK(game.moves[3].f == doctest::Approx(0.44));
    CHECK(game.moves[0].chance + game.moves[1].chance + game.moves[2].chance + game.moves[3].chance == doctest::Approx(1.0));

    // The dragon and Lévy's curve: two halves that meet above the middle; the dragon's second runs backwards.
    const auto image = [](const Move& m, double px, double py, double& qx, double& qy) {
        qx = px, qy = py;
        applyMove(m, qx, qy);
    };
    double ax, ay, bx, by;
    game = gameFor(ofKind(kDragon));
    REQUIRE(game.count == 2);
    image(game.moves[0], 0.0, 0.0, ax, ay);
    image(game.moves[0], 1.0, 0.0, bx, by);
    CHECK(std::hypot(ax, ay) < 1e-12);
    CHECK(bx == doctest::Approx(0.5));
    CHECK(by == doctest::Approx(0.5));
    image(game.moves[1], 0.0, 0.0, ax, ay);
    image(game.moves[1], 1.0, 0.0, bx, by);
    CHECK(ax == doctest::Approx(1.0));
    CHECK(std::fabs(ay) < 1e-12);
    CHECK(bx == doctest::Approx(0.5));
    CHECK(by == doctest::Approx(0.5));
    game = gameFor(ofKind(kLevy));
    image(game.moves[1], 0.0, 0.0, ax, ay);
    image(game.moves[1], 1.0, 0.0, bx, by);
    CHECK(ax == doctest::Approx(0.5));
    CHECK(ay == doctest::Approx(0.5));
    CHECK(bx == doctest::Approx(1.0));
    CHECK(std::fabs(by) < 1e-12);

    // Koch's curve: four pieces a third as long, end to end, the middle two a tent with sides at 60 degrees.
    game = gameFor(ofKind(kKoch));
    REQUIRE(game.count == 4);
    double endX = 0.0, endY = 0.0;
    for (int i = 0; i < 4; ++i) {
        CAPTURE(i);
        image(game.moves[i], 0.0, 0.0, ax, ay);
        image(game.moves[i], 1.0, 0.0, bx, by);
        CHECK(ax == doctest::Approx(endX).epsilon(1e-9));
        CHECK(std::fabs(ay - endY) < 1e-12);
        CHECK(std::hypot(bx - ax, by - ay) == doctest::Approx(1.0 / 3.0));
        endX = bx, endY = by;
    }
    CHECK(endX == doctest::Approx(1.0));
    CHECK(std::fabs(endY) < 1e-12);
    image(game.moves[1], 1.0, 0.0, bx, by);
    CHECK(bx == doctest::Approx(0.5));
    CHECK(by == doctest::Approx(std::sqrt(3.0) / 6.0));
}

TEST_CASE("chaos game: every move brings points nearer, at either end of every slider") {
    for (int corners = 3; corners <= kMostCorners; ++corners)
        for (double jump : {0.1, 0.5, 1.0, 1.9})
            for (double twist : {-180.0, 0.0, 77.0})
                CHECK(leastShrink(gameFor(cornersGame(corners, jump, kAnyCorner, kCentreAndSideMiddles, twist))) ==
                      doctest::Approx(std::fabs(1.0 - jump)).epsilon(1e-9));
    for (double curl : {-0.3, 0.04, 0.3}) {
        Settings s = ofKind(kFern);
        s.fernCurl = curl;
        CHECK(leastShrink(gameFor(s)) < 0.95);
    }
    for (double angle : {5.0, 45.0, 58.0}) {
        Settings s = ofKind(kDragon);
        s.dragonAngle = angle;
        CHECK(leastShrink(gameFor(s)) < 0.95);
        s = ofKind(kLevy);
        s.levyAngle = angle;
        CHECK(leastShrink(gameFor(s)) < 0.95);
        if (angle == 45.0) CHECK(leastShrink(gameFor(s)) == doctest::Approx(std::sqrt(0.5)));
    }
    for (double angle : {5.0, 60.0, 88.0}) {
        Settings s = ofKind(kKoch);
        s.kochAngle = angle;
        CHECK(leastShrink(gameFor(s)) < 0.5);
        if (angle == 60.0) CHECK(leastShrink(gameFor(s)) == doctest::Approx(1.0 / 3.0));
    }
}

TEST_CASE("chaos game: the dice") {
    // Three corners with equal chances: each has a third of the throws, in order.
    const Game triangle = gameFor(cornersGame(3));
    CHECK(choose(triangle, -1, 0.0) == 0);
    CHECK(choose(triangle, -1, 0.33) == 0);
    CHECK(choose(triangle, -1, 0.34) == 1);
    CHECK(choose(triangle, -1, 0.67) == 2);
    CHECK(choose(triangle, -1, 0.999999) == 2);
    CHECK(choose(triangle, 2, 0.5) == 1);  // what went before makes no difference without a rule

    // The fern's four moves come up as often as their chances say.
    const Game fern = gameFor(ofKind(kFern));
    int counts[4] = {};
    const int throws = 400000;
    for (int i = 0; i < throws; ++i) ++counts[choose(fern, -1, mixedShare(static_cast<uint64_t>(i)))];
    CHECK(counts[0] / static_cast<double>(throws) == doctest::Approx(0.01).epsilon(0.1));
    CHECK(counts[1] / static_cast<double>(throws) == doctest::Approx(0.85).epsilon(0.01));
    CHECK(counts[2] / static_cast<double>(throws) == doctest::Approx(0.07).epsilon(0.05));
    CHECK(counts[3] / static_cast<double>(throws) == doctest::Approx(0.07).epsilon(0.05));

    // The throws themselves: from 0 up to 1, and evenly spread.
    double total = 0.0;
    for (int i = 0; i < 100000; ++i) {
        const double share = mixedShare(static_cast<uint64_t>(i));
        REQUIRE(share >= 0.0);
        REQUIRE(share < 1.0);
        total += share;
    }
    CHECK(total / 100000 == doctest::Approx(0.5).epsilon(0.01));
}

TEST_CASE("chaos game: the rules about which corner may follow which") {
    CHECK(barredBy(kAnyCorner, 4) == 0u);
    CHECK(barredBy(kNotTheSame, 4) == 1u);
    CHECK(barredBy(kNotTheNext, 4) == 2u);
    CHECK(barredBy(kNotTwoRound, 4) == 4u);
    CHECK(barredBy(kNotANeighbour, 4) == 10u);
    CHECK(barredBy(kNotANeighbour, 5) == 18u);
    // With three corners, barring both neighbours would leave only the corner just picked: not applied.
    CHECK(barredBy(kNotANeighbour, 3) == 0u);
    CHECK(barredBy(kNotTheSame, 3) == 1u);
    CHECK(barredBy(kNotTwoRound, 3) == 4u);  // two round a triangle is the one before

    for (int rule = 0; rule < kRules; ++rule)
        for (int corners = 3; corners <= kMostCorners; ++corners) {
            CAPTURE(rule);
            CAPTURE(corners);
            const Game game = gameFor(cornersGame(corners, 0.5, rule, kCentreAndSideMiddles));
            // Played for a while, the rule is never broken, and every move still comes up.
            Player player;
            std::vector<int> seen(static_cast<size_t>(game.count), 0);
            for (int i = 0; i < 20000; ++i) {
                const int before = player.last;
                play(game, player);
                REQUIRE(player.last >= 0);
                REQUIRE(player.last < game.count);
                ++seen[static_cast<size_t>(player.last)];
                if (before < 0 || before >= corners || player.last >= corners) continue;
                const int round = (player.last - before + corners) % corners;
                if (rule == kNotTheSame) REQUIRE(round != 0);
                if (rule == kNotTheNext) REQUIRE(round != 1);
                if (rule == kNotTwoRound) REQUIRE(round != 2 % corners);
                if (rule == kNotANeighbour && corners > 3) REQUIRE((round != 1 && round != corners - 1));
            }
            for (int count : seen) CHECK(count > 0);
        }

    // After a corner, with "not the same one twice", the other two corners share the throws.
    Game game = gameFor(cornersGame(3, 0.5, kNotTheSame));
    CHECK(choose(game, 0, 0.0) == 1);
    CHECK(choose(game, 0, 0.49) == 1);
    CHECK(choose(game, 0, 0.51) == 2);
    CHECK(choose(game, 1, 0.49) == 0);
    CHECK(choose(game, 1, 0.51) == 2);
    CHECK(choose(game, -1, 0.5) == 1);  // the first jump may be towards any
    // Places that are not corners may always be picked, and anything may follow them.
    game = gameFor(cornersGame(4, 0.5, kNotTheSame, kTheCentre));
    CHECK(choose(game, 4, 0.99) == 4);
    CHECK(choose(game, 4, 0.0) == 0);
    CHECK(choose(game, 0, 0.99) == 4);
    CHECK(choose(game, 0, 0.0) == 1);
}

TEST_CASE("chaos game: what is known about the pictures") {
    // Sierpinski's triangle: three corners, jumps of half-way. Once the point is on the picture it is
    // never again in the middle triangle (the one whose corners are the middles of the sides), nor
    // in the middle of any of the three smaller triangles round it.
    {
        const Game game = gameFor(cornersGame(3));
        Player player;
        for (int i = 0; i < 100; ++i) play(game, player);
        double cx[3], cy[3];
        for (int k = 0; k < 3; ++k) cornerPlace(3, k, cx[k], cy[k]);
        // Inside the triangle whose corners are (ax, ay)..., by more than a hair.
        const auto inside = [](double px, double py, const double* tx, const double* ty) {
            double least = 1e9;
            for (int k = 0; k < 3; ++k) {
                const int n = (k + 1) % 3;
                least = std::min(least, (tx[n] - tx[k]) * (py - ty[k]) - (ty[n] - ty[k]) * (px - tx[k]));
            }
            return least;
        };
        double mx[3], my[3];  // the middle triangle, corners in anticlockwise order
        for (int k = 0; k < 3; ++k) {
            mx[k] = (cx[k] + cx[(k + 1) % 3]) * 0.5;
            my[k] = (cy[k] + cy[(k + 1) % 3]) * 0.5;
        }
        int inHole = 0, outside = 0;
        for (int i = 0; i < 200000; ++i) {
            play(game, player);
            if (inside(player.x, player.y, mx, my) > 1e-9) ++inHole;
            if (inside(player.x, player.y, cx, cy) < -1e-9) ++outside;
        }
        CHECK(inHole == 0);
        CHECK(outside == 0);
        const Measured m = measure(game);
        CHECK(m.left == doctest::Approx(-std::sqrt(3.0) / 2.0).epsilon(0.01));
        CHECK(m.right == doctest::Approx(std::sqrt(3.0) / 2.0).epsilon(0.01));
        CHECK(m.bottom == doctest::Approx(-0.5).epsilon(0.01));
        CHECK(m.top == doctest::Approx(1.0).epsilon(0.01));
        CHECK(m.fill < 0.45);  // mostly holes
    }
    // Four corners and jumps of half-way give no picture at all: the point lands everywhere in the
    // square equally. (Which is why the square needs a rule, or another jump.)
    {
        const Measured m = measure(gameFor(cornersGame(4)), 200000);
        CHECK(m.fill > 0.99);
        const Measured ruled = measure(gameFor(cornersGame(4, 0.5, kNotTheSame)), 200000);
        CHECK(ruled.fill < 0.8);
    }
    // Barnsley's fern is about 4.8 wide and 10 tall, standing on the origin.
    {
        const Measured m = measure(gameFor(ofKind(kFern)), 400000);
        CHECK(m.left == doctest::Approx(-2.182).epsilon(0.02));
        CHECK(m.right == doctest::Approx(2.6558).epsilon(0.02));
        CHECK(m.bottom == doctest::Approx(0.0).epsilon(0.02));
        CHECK(m.top == doctest::Approx(9.9983).epsilon(0.02));
    }
    // Koch's curve runs from (0, 0) to (1, 0) and rises to the top of its tent.
    {
        const Measured m = measure(gameFor(ofKind(kKoch)), 200000);
        CHECK(m.left == doctest::Approx(0.0).epsilon(0.01));
        CHECK(m.right == doctest::Approx(1.0).epsilon(0.01));
        CHECK(m.bottom == doctest::Approx(0.0).epsilon(0.01));
        CHECK(m.top == doctest::Approx(std::sqrt(3.0) / 6.0).epsilon(0.01));
        CHECK(m.fill < 0.25);  // a curve
    }
    // The dragon between (0, 0) and (1, 0) reaches from -1/3 to 7/6 across and from -1/3 to 2/3 up.
    {
        const Measured m = measure(gameFor(ofKind(kDragon)), 400000);
        CHECK(m.left == doctest::Approx(-1.0 / 3.0).epsilon(0.02));
        CHECK(m.right == doctest::Approx(7.0 / 6.0).epsilon(0.02));
        CHECK(m.bottom == doctest::Approx(-1.0 / 3.0).epsilon(0.02));
        CHECK(m.top == doctest::Approx(2.0 / 3.0).epsilon(0.02));
    }
    // Lévy's curve is the same on either side of the line half-way between its ends.
    {
        const Measured m = measure(gameFor(ofKind(kLevy)), 400000);
        CHECK(m.left + m.right == doctest::Approx(1.0).epsilon(0.02));
        CHECK(m.right - m.left == doctest::Approx(2.0).epsilon(0.02));
        CHECK(m.top == doctest::Approx(1.0).epsilon(0.02));
        CHECK(m.bottom == doctest::Approx(-0.25).epsilon(0.03));
    }
}

TEST_CASE("chaos game: wherever the point starts, the same throws bring it to the same places") {
    for (int kind = 0; kind < kGames; ++kind) {
        CAPTURE(kind);
        const Game game = gameFor(ofKind(kind));
        Player one, other;
        one.x = 5.0, one.y = -3.0;
        other.x = -40.0, other.y = 17.0;
        for (int i = 0; i < 400; ++i) {
            play(game, one);
            play(game, other);
        }
        CHECK(one.last == other.last);
        CHECK(std::hypot(one.x - other.x, one.y - other.y) < 1e-9);
    }
}

TEST_CASE("chaos game: the picture the card builds up is the one the processor counts") {
    if (leftToAGraphicsCard()) return;
    // The card plays a million points at once with its own dice, in floats; here one point is played
    // four million times by Games.h, in doubles. No two such runs land in the same places in the same
    // order, but both fill in the same picture: the share of landings each part of it gets must agree.
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = chaosGame(registry);
    const int width = 64, height = 36;

    struct Case {
        std::string name;
        Settings settings;
    };
    Settings fernCurled = ofKind(kFern);
    fernCurled.fernCurl = -0.125;
    Settings kochSteep = ofKind(kKoch);
    kochSteep.kochAngle = 80.0;
    Settings dragonOpen = ofKind(kDragon);
    dragonOpen.dragonAngle = 30.0;
    // Games of the user's own: the fern as it is taken over, and with its frames pulled about (the
    // big one turned and shrunk, a frond's frame moved and stretched), their chances by their
    // sizes.
    const Box fernBox{-2.2, 0.0, 2.7, 10.0};
    Settings pulled = ofKind(kOwnGame);
    {
        Frame3 big = frameOf(pulled.own[1], fernBox);
        big = frameDragged(big, fernBox, 1, big.x[1] - 0.6, big.y[1] + 1.2);
        big = frameDragged(big, fernBox, 0, big.x[0] + 0.3, big.y[0] - 0.2);
        pulled.own[1] = moveOnto(big, fernBox);
        Frame3 frond = frameOf(pulled.own[2], fernBox);
        frond = frameDragged(frond, fernBox, 2, frond.x[2] - 1.0, frond.y[2] + 0.5);
        pulled.own[2] = moveOnto(frond, fernBox);
        for (int i = 0; i < pulled.ownCount; ++i) pulled.own[i].chance = chanceBySize(pulled.own[i]);
    }
    // Corners put by hand (at places a float holds exactly, as the module rounds them).
    Settings askew = cornersGame(3);
    askew.placed = true;
    const double askewAt[3][2] = {{-1.5, -0.75}, {1.25, -0.5}, {0.25, 1.5}};
    for (int k = 0; k < 3; ++k) askew.cornerX[k] = askewAt[k][0], askew.cornerY[k] = askewAt[k][1];
    Settings kite = cornersGame(4, 0.5, kNotTheSame, kTheCentre);
    kite.placed = true;
    const double kiteAt[4][2] = {{-1.0, -0.75}, {1.5, -1.0}, {0.75, 1.25}, {-0.5, 0.5}};
    for (int k = 0; k < 4; ++k) kite.cornerX[k] = kiteAt[k][0], kite.cornerY[k] = kiteAt[k][1];
    // A curve of one's own with stretches of four lengths (its bends at places a float holds).
    Settings lopsided = ofKind(kOwnCurve);
    const double bendsAt[3][2] = {{0.25, 0.25}, {0.5, -0.125}, {0.75, 0.375}};
    for (int i = 0; i < 3; ++i) lopsided.bendX[i] = bendsAt[i][0], lopsided.bendY[i] = bendsAt[i][1];
    const Case cases[] = {
        {"a curve of one's own: lopsided", lopsided},
        {"triangle, its corners put by hand", askew},
        {"four corners put by hand, never the same twice, and their middle", kite},
        {"a game of one's own: the fern", ofKind(kOwnGame)},
        {"a game of one's own: the fern pulled about", pulled},
        {"triangle", cornersGame(3)},
        {"square, not the same twice", cornersGame(4, 0.5, kNotTheSame)},
        {"square, not the next round", cornersGame(4, 0.5, kNotTheNext)},
        {"square, not two round", cornersGame(4, 0.5, kNotTwoRound)},
        {"pentagon, not a neighbour", cornersGame(5, 0.5, kNotANeighbour)},
        {"carpet", cornersGame(4, 0.6875, kAnyCorner, kSideMiddles)},
        {"hexagon with its centre, twisted", cornersGame(6, 0.625, kNotTheSame, kTheCentre, 20.0)},
        {"triangle, overshooting", cornersGame(3, 1.5, kAnyCorner, kCentreAndSideMiddles)},
        {"fern", ofKind(kFern)},
        {"fern, curled the other way", fernCurled},
        {"dragon", ofKind(kDragon)},
        {"dragon, opened", dragonOpen},
        {"Levy", ofKind(kLevy)},
        {"Koch", ofKind(kKoch)},
        {"Koch, steep", kochSteep},
    };
    for (const Case& c : cases) {
        CAPTURE(c.name);
        const Settings& s = c.settings;
        uc::Scene scene = module->defaultScene();
        scene.params["game"] = s.kind;
        scene.params["corners"] = s.corners;
        scene.params["jump"] = s.jump;
        scene.params["twist"] = s.twist;
        scene.params["rule"] = s.rule;
        scene.params["extras"] = s.extras;
        scene.params["fernCurl"] = s.fernCurl;
        scene.params["dragonAngle"] = s.dragonAngle;
        scene.params["levyAngle"] = s.levyAngle;
        scene.params["kochAngle"] = s.kochAngle;
        if (s.placed) {
            scene.params["placed"] = 1.0;
            scene.params["placedCount"] = s.corners;
            for (int k = 0; k < s.corners; ++k) {
                scene.params[std::string("k") + static_cast<char>('0' + k) + "x"] = s.cornerX[k];
                scene.params[std::string("k") + static_cast<char>('0' + k) + "y"] = s.cornerY[k];
            }
        }
        if (s.kind == kOwnCurve) {
            scene.params["bends"] = s.bends;
            for (int i = 0; i < s.bends; ++i) {
                scene.params[std::string("b") + static_cast<char>('0' + i) + "x"] = s.bendX[i];
                scene.params[std::string("b") + static_cast<char>('0' + i) + "y"] = s.bendY[i];
            }
        }
        if (s.kind == kOwnGame) {
            scene.params["ownCount"] = s.ownCount;
            for (int i = 0; i < s.ownCount; ++i) {
                const double numbers[] = {s.own[i].a, s.own[i].b, s.own[i].c, s.own[i].d, s.own[i].e, s.own[i].f, s.own[i].chance};
                for (int n = 0; n < 7; ++n) scene.params[std::string("o") + static_cast<char>('0' + i) + "abcdefg"[n]] = numbers[n];
            }
        }
        module->tidy(scene);
        scene.view = module->openingView(scene);
        std::vector<float> field;
        REQUIRE(module->renderField(context, scene, width, height, field, 1));
        REQUIRE(field.size() == static_cast<size_t>(width) * height);
        double total = 0.0;
        for (float v : field) total += v;
        REQUIRE(total > 0.0);

        const Game game = gameFor(s);
        std::vector<double> counted(field.size(), 0.0);
        Player player;
        for (int i = 0; i < 200; ++i) play(game, player);
        const int goes = 4000000;
        double inside = 0.0;
        for (int i = 0; i < goes; ++i) {
            play(game, player);
            const uc::Point2D at = uc::pixelFromPlane(scene.view, width, height, player.x, player.y);
            const int px = static_cast<int>(std::floor(at.x)), py = static_cast<int>(std::floor(at.y));
            if (px < 0 || px >= width || py < 0 || py >= height) continue;
            counted[static_cast<size_t>(py) * width + px] += 1.0;
            inside += 1.0;
        }
        CHECK(inside == goes);  // the opening view holds the whole picture
        double apart = 0.0, busiest = 0.0;
        for (size_t i = 0; i < field.size(); ++i) {
            apart += std::fabs(field[i] / total - counted[i] / inside);
            busiest = std::max(busiest, counted[i] / inside);
        }
        CAPTURE(apart);
        CHECK(apart < 0.03);   // the shares differ by under 3% of the whole, all told
        CHECK(busiest < 0.2);  // and it is a picture, not everything in one pixel
        MESSAGE(c.name << ": shares apart by " << apart << " in all");
    }
}

TEST_CASE("chaos game: the module's settings and its views") {
    uc::ModuleRegistry registry;
    uc::Module* module = chaosGame(registry);
    CHECK(module->smoothsItself());
    CHECK_FALSE(module->coloursInBands());
    CHECK(module->viewKind(module->defaultScene()) == uc::ViewKind::Plane);
    const uc::Scene scene = module->defaultScene();
    CHECK(module->note(scene) == "chaosgame");

    // The opening view holds the whole picture, for every game.
    static const char* const kPages[kGames] = {"chaosgame",  "barnsley-fern", "dragon-curve",     "levy-c-curve",
                                               "koch-curve", "collage",       "curve-of-your-own"};
    for (int kind = 0; kind < kGames; ++kind) {
        CAPTURE(kind);
        uc::Scene other = scene;
        other.params["game"] = kind;
        CHECK(module->note(other) == kPages[kind]);
        CHECK(module->samePicture(scene, other) == (kind == 0));
        const Measured m = measure(gameFor(ofKind(kind)), 100000);
        const uc::View2D opening = module->openingView(other);
        CHECK(opening.y + opening.height * 0.5 > m.top);
        CHECK(opening.y - opening.height * 0.5 < m.bottom);
        CHECK(opening.x + opening.height * 0.5 * 16.0 / 9.0 > m.right);
        CHECK(opening.x - opening.height * 0.5 * 16.0 / 9.0 < m.left);
        CHECK(opening.height < std::max((m.top - m.bottom) * 1.6, (m.right - m.left) * 1.2));
    }

    // Colours, brightness, hiding the picture and the jumps shown do not make it another picture; a
    // setting of the game does, but not one of a game that is not being played.
    uc::Scene looks = scene;
    looks.params["brightness"] = 3.0;
    looks.params["colourBy"] = 2.0;
    looks.params["picture"] = 0.0;
    looks.params["jumps"] = 100.0;
    CHECK(module->samePicture(scene, looks));
    uc::Scene nudged = scene;
    nudged.params["jump"] = 0.51;
    CHECK_FALSE(module->samePicture(scene, nudged));
    nudged = scene;
    nudged.params["corners"] = 5.0;
    CHECK_FALSE(module->samePicture(scene, nudged));
    nudged = scene;
    nudged.params["rule"] = kNotTheSame;
    CHECK_FALSE(module->samePicture(scene, nudged));
    nudged = scene;
    nudged.params["kochAngle"] = 70.0;
    CHECK(module->samePicture(scene, nudged));
    // (Three corners and "not a neighbour": the rule is not applied, so it is the plain triangle.)
    nudged = scene;
    nudged.params["rule"] = kNotANeighbour;
    CHECK(module->samePicture(scene, nudged));

    // A scene file can say anything: the module still has a game to play.
    uc::Scene wild = scene;
    wild.params["game"] = 99.0;
    wild.params["corners"] = -4.0;
    wild.params["jump"] = std::nan("");
    wild.params["twist"] = 1e30;
    // (Untidied too: a scene file can say anything, and not every caller tidies first.)
    for (bool tidied : {false, true}) {
        CAPTURE(tidied);
        uc::Scene asked = wild;
        if (tidied) module->tidy(asked);
        const uc::View2D view = module->openingView(asked);
        CHECK(std::isfinite(view.height));
        CHECK(view.height > 0.0);
        uc::Overlay over;
        module->overlay(asked, uc::Probe{0.2, 0.1, false}, over);
        for (const uc::Point2D& p : over.path) CHECK((std::isfinite(p.x) && std::isfinite(p.y)));
        CHECK(module->samePicture(asked, wild));
    }

    // A twist of minus nought is no twist: the same picture, not another one.
    uc::Scene plain = module->defaultScene(), minus = plain;
    plain.params["corners"] = 4.0;
    minus.params["corners"] = 4.0;
    plain.params["twist"] = 0.0;
    minus.params["twist"] = -0.0;
    CHECK(module->samePicture(plain, minus));

    // A taller picture has finer pixels, so it cannot be zoomed as far.
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    CHECK(module->shortestView(context, scene, 1440) > 0.0);
    CHECK(module->shortestView(context, scene, 4961) > module->shortestView(context, scene, 1440) * 3.0);
}

TEST_CASE("chaos game: one point's jumps, drawn over the picture") {
    uc::ModuleRegistry registry;
    uc::Module* module = chaosGame(registry);
    uc::Scene scene = module->defaultScene();
    CHECK_FALSE(module->probeTools(scene).overlay.empty());
    CHECK_FALSE(module->probeTools(scene).overlayNow);

    // Twelve jumps from the start: all of them joined, newest first, ending where the point began.
    uc::Overlay over;
    module->overlay(scene, uc::Probe{0.2, 0.1, false}, over);
    REQUIRE(over.path.size() == 13);
    CHECK(over.dots.empty());
    CHECK(over.path.back().x == doctest::Approx(0.2));
    CHECK(over.path.back().y == doctest::Approx(0.1));
    // The point's own mark, and the three corners.
    REQUIRE(over.marks.size() == 4);
    CHECK(over.marks[0].x == doctest::Approx(0.2));
    double x = 0.0, y = 0.0;
    cornerPlace(3, 1, x, y);
    CHECK(over.marks[2].x == doctest::Approx(x).epsilon(1e-6));
    CHECK(over.marks[2].y == doctest::Approx(y).epsilon(1e-6));
    // Each jump is half-way from the place before to one of the corners.
    for (size_t i = 0; i + 1 < over.path.size(); ++i) {
        const uc::Point2D to = over.path[i], from = over.path[i + 1];
        int towards = 0;
        for (size_t k = 1; k < over.marks.size(); ++k)
            if (std::hypot((from.x + over.marks[k].x) * 0.5 - to.x, (from.y + over.marks[k].y) * 0.5 - to.y) < 1e-6) ++towards;
        CHECK(towards == 1);
    }

    // More jumps: only the latest few joined, the rest as dots, none lost and none twice.
    scene.params["jumps"] = 30.0;
    module->overlay(scene, uc::Probe{0.2, 0.1, false}, over);
    CHECK(over.path.size() == 13);
    CHECK(over.dots.size() == 30 - 13);
    scene.params["jumps"] = 300.0;
    module->overlay(scene, uc::Probe{0.2, 0.1, false}, over);
    CHECK(over.path.size() == 3);
    CHECK(over.dots.size() == 300 - 3);
    // From another starting place the same throws end in the same place.
    uc::Overlay other;
    module->overlay(scene, uc::Probe{-3.0, 7.0, true}, other);
    REQUIRE(other.path.size() == 3);
    CHECK(std::hypot(over.path[0].x - other.path[0].x, over.path[0].y - other.path[0].y) < 1e-9);
    // None at all: only the point.
    scene.params["jumps"] = 0.0;
    module->overlay(scene, uc::Probe{0.2, 0.1, false}, over);
    CHECK(over.path.size() == 1);
    CHECK(over.dots.empty());

    // The square with the middles of its sides and its centre has nine places to aim for; the fern none.
    scene.params["corners"] = 4.0;
    scene.params["extras"] = kCentreAndSideMiddles;
    module->overlay(scene, uc::Probe{0.2, 0.1, false}, over);
    CHECK(over.marks.size() == 10);
    scene.params["game"] = kFern;
    module->overlay(scene, uc::Probe{0.2, 0.1, false}, over);
    CHECK(over.marks.size() == 1);
}

TEST_CASE("chaos game: played slowly") {
    uc::ModuleRegistry registry;
    uc::Module* module = chaosGame(registry);
    uc::Scene scene = module->defaultScene();
    CHECK_FALSE(module->animate(scene, 0.016));  // nothing moves until it is asked to

    module->pressed(scene, "play");
    CHECK(scene.param("playing", 0.0) == 1.0);
    CHECK(scene.param("jumps", -1.0) == 0.0);
    CHECK(scene.param("picture", 1.0) == 0.0);  // on the dark
    CHECK(module->probeTools(scene).overlayNow);
    CHECK(module->samePicture(scene, module->defaultScene()));

    // It starts in the middle of where the picture will be, wherever the pointer is; or from a held point.
    scene.params["jumps"] = 3.0;
    uc::Overlay played;
    module->overlay(scene, uc::Probe{55.0, -40.0, false}, played);
    REQUIRE(played.path.size() == 4);
    CHECK(std::fabs(played.path.back().x) < 0.01);
    CHECK(played.path.back().y == doctest::Approx(0.25).epsilon(0.01));
    CHECK(played.marks[0].x == played.path.back().x);
    module->overlay(scene, uc::Probe{0.5, 0.4, true}, played);
    CHECK(played.path.back().x == doctest::Approx(0.5));
    scene.params["jumps"] = 0.0;

    // A jump at a time at first: about two in the first second, a dozen within four.
    double clock = 0.0;
    const auto run = [&](double until) {
        while (clock < until) {
            CHECK(module->animate(scene, 1.0 / 60.0));
            clock += 1.0 / 60.0;
            if (scene.param("playing", 0.0) < 0.5) break;
        }
    };
    double before = 0.0;
    run(1.0);
    CHECK(scene.param("jumps", 0.0) >= 2.0);
    CHECK(scene.param("jumps", 0.0) <= 3.0);
    before = scene.param("jumps", 0.0);
    run(4.0);
    CHECK(scene.param("jumps", 0.0) > before);
    CHECK(scene.param("jumps", 0.0) >= 12.0);
    CHECK(scene.param("jumps", 0.0) <= 20.0);
    CHECK(scene.param("jumps", 0.0) == std::floor(scene.param("jumps", 0.0)));

    // The slider moved meanwhile: it carries on from there.
    scene.params["jumps"] = 100.0;
    CHECK(module->animate(scene, 1.0 / 60.0));
    CHECK(scene.param("jumps", 0.0) >= 100.0);
    CHECK(scene.param("jumps", 0.0) <= 101.0);

    // In well under a minute it is over, and the picture is shown.
    run(40.0);
    CHECK(clock < 30.0);
    CHECK(scene.param("playing", 1.0) == 0.0);
    CHECK(scene.param("picture", 0.0) == 1.0);
    CHECK(scene.param("jumps", 0.0) == 2000.0);
    CHECK_FALSE(module->probeTools(scene).overlayNow);
    CHECK_FALSE(module->animate(scene, 1.0 / 60.0));

    // Pressed while it plays, the button stops it and shows the picture.
    module->pressed(scene, "play");
    run(clock + 1.0);
    module->pressed(scene, "play");
    CHECK(scene.param("playing", 1.0) == 0.0);
    CHECK(scene.param("picture", 0.0) == 1.0);
    module->tidy(scene);
    CHECK(scene.param("picture", 0.0) == 1.0);

    // A window that was held up for a while does not make the game leap ahead.
    module->pressed(scene, "play");
    CHECK(module->animate(scene, 30.0));
    CHECK(scene.param("jumps", 99.0) <= 1.0);
}

TEST_CASE("chaos game: a frame says all there is to say about a move") {
    const Box box{-2.0, 0.0, 3.0, 10.0};
    const Game fern = gameFor(ofKind(kFern));
    for (int i = 0; i < fern.count; ++i) {
        CAPTURE(i);
        // The frame is where the move puts three corners of the box, and gives the move back.
        const Frame3 frame = frameOf(fern.moves[i], box);
        double x = box.right, y = box.bottom;
        applyMove(fern.moves[i], x, y);
        CHECK(frame.x[1] == doctest::Approx(x));
        CHECK(frame.y[1] == doctest::Approx(y));
        const Move back = moveOnto(frame, box);
        CHECK(back.a == doctest::Approx(fern.moves[i].a).epsilon(1e-12));
        CHECK(back.b == doctest::Approx(fern.moves[i].b).epsilon(1e-12));
        CHECK(back.c == doctest::Approx(fern.moves[i].c).epsilon(1e-12));
        CHECK(back.d == doctest::Approx(fern.moves[i].d).epsilon(1e-12));
        CHECK(back.e == doctest::Approx(fern.moves[i].e).epsilon(1e-12));
        CHECK(back.f == doctest::Approx(fern.moves[i].f).epsilon(1e-12));
        CHECK(stretchOf(fern.moves[i]) < kMostStretch);

        // Dragged by its first corner the frame goes whole: the move turns and shrinks as it did,
        // and only shifts.
        const Frame3 shifted = frameDragged(frame, box, 0, frame.x[0] + 0.7, frame.y[0] - 1.1);
        const Move moved = moveOnto(shifted, box);
        CHECK(moved.a == doctest::Approx(fern.moves[i].a).epsilon(1e-12));
        CHECK(moved.d == doctest::Approx(fern.moves[i].d).epsilon(1e-12));
        CHECK(moved.e == doctest::Approx(fern.moves[i].e + 0.7));
        CHECK(moved.f == doctest::Approx(fern.moves[i].f - 1.1));
        // By either of the others, that corner alone moves.
        for (int corner = 1; corner <= 2; ++corner) {
            const Frame3 reshaped = frameDragged(frame, box, corner, frame.x[corner] + 0.2, frame.y[corner] + 0.3);
            CHECK(reshaped.x[corner] == doctest::Approx(frame.x[corner] + 0.2));
            CHECK(reshaped.y[corner] == doctest::Approx(frame.y[corner] + 0.3));
            CHECK(reshaped.x[0] == frame.x[0]);
            CHECK(reshaped.y[3 - corner] == frame.y[3 - corner]);
        }
        // A corner pulled far out stops where the move would no longer shrink: at the place
        // nearest to where it was pulled that it may be.
        const double pulledX = frame.x[1] + 40.0, pulledY = frame.y[1] + 25.0;
        const Frame3 far3 = frameDragged(frame, box, 1, pulledX, pulledY);
        const Move most = moveOnto(far3, box);
        CHECK(stretchOf(most) <= kMostStretch);
        CHECK(stretchOf(most) > kMostStretch - 1e-6);
        CHECK(far3.x[0] == frame.x[0]);
        CHECK(far3.y[2] == frame.y[2]);
        const double reached = std::hypot(far3.x[1] - pulledX, far3.y[1] - pulledY);
        std::mt19937_64 dice(40 + static_cast<unsigned>(i));
        std::uniform_real_distribution<double> anywhere(-1.0, 1.0);
        int allowed = 0;
        for (int n = 0; n < 4000; ++n) {
            Frame3 other = frame;
            other.x[1] = frame.x[0] + anywhere(dice) * (box.right - box.left);
            other.y[1] = frame.y[0] + anywhere(dice) * (box.right - box.left);
            if (stretchOf(moveOnto(other, box)) > kMostStretch) continue;
            ++allowed;
            CHECK(std::hypot(other.x[1] - pulledX, other.y[1] - pulledY) > reached - 1e-6);
        }
        CHECK(allowed > 100);
        // Nowhere, and no such corner: the frame as it was.
        CHECK(frameDragged(frame, box, 1, std::nan(""), 0.0).x[1] == frame.x[1]);
        CHECK(frameDragged(frame, box, 3, 0.0, 0.0).y[2] == frame.y[2]);
    }
    // Chances by size: the copy's share of the whole, and never so small that it does not show.
    CHECK(chanceBySize(fern.moves[1]) == doctest::Approx(0.85 * 0.85 + 0.04 * 0.04));
    CHECK(chanceBySize(fern.moves[0]) == kLeastChance);
    // New frames: half the size, inside the box, and not on top of one another.
    // (Whatever is there already: the first corner of a new frame is clear of every other's.)
    Move there[kMostOwnMoves];
    for (int i = 0; i < fern.count; ++i) there[i] = fern.moves[i];
    for (int count = fern.count; count < kMostOwnMoves; ++count) {
        const Move a = addedMove(box, there, count);
        CHECK(stretchOf(a) == doctest::Approx(0.5));
        const Frame3 frame = frameOf(a, box);
        CHECK(frame.x[0] >= box.left);
        CHECK(frame.y[0] >= box.bottom);
        CHECK(frame.x[1] <= box.right);
        CHECK(frame.y[2] <= box.top);
        for (int i = 0; i < count; ++i) {
            const Frame3 old = frameOf(there[i], box);
            const double apart =
                std::hypot((old.x[0] - frame.x[0]) / (box.right - box.left), (old.y[0] - frame.y[0]) / (box.top - box.bottom));
            CHECK(apart > 0.05);
        }
        there[count] = a;
    }
    // One taken away and another added: not where the one added before still is.
    {
        Move some[kMostOwnMoves];
        for (int i = 0; i < 4; ++i) some[i] = fern.moves[i];
        some[4] = addedMove(box, some, 4);
        some[0] = some[4];  // (the stem taken away, and the new one moved up into a place)
        const Move again = addedMove(box, some, 4);
        CHECK(std::hypot(again.e - some[0].e, again.f - some[0].f) > 0.05 * (box.right - box.left));
    }
    // A move that does not shrink is made to, and one that does is left alone.
    Move big;
    big.a = big.d = 0.97;
    big.e = 0.3;
    CHECK(stretchOf(withinStretch(big)) == doctest::Approx(kMostStretch));
    CHECK(withinStretch(big).e == 0.3);
    CHECK(withinStretch(fern.moves[1]).a == fern.moves[1].a);
    CHECK(noMove().chance == 0.0);
}

TEST_CASE("chaos game: a frame's corner at the limit slides along it") {
    // (Found by the review: with one side as long as a side may be, the other corner would not
    // move at all, since the way straight to the pointer was barred from its first step.)
    const Box box;  // two wide, two tall
    Move half;
    half.a = half.d = 0.5;
    Frame3 frame = frameOf(half, box);
    frame = frameDragged(frame, box, 1, frame.x[1] + 50.0, frame.y[1]);
    Move at = moveOnto(frame, box);
    CHECK(at.a == doctest::Approx(kMostStretch).epsilon(1e-6));
    CHECK(std::fabs(at.c) < 1e-6);
    // The other corner pulled sideways and down: it cannot go sideways, and goes down.
    const Frame3 pulled = frameDragged(frame, box, 2, frame.x[2] + 0.2, frame.y[2] - 0.2);
    at = moveOnto(pulled, box);
    CHECK(stretchOf(at) <= kMostStretch);
    CHECK(at.d == doctest::Approx(0.4).epsilon(1e-3));
    CHECK(std::fabs(at.b) < 1e-3);
    CHECK(at.a == doctest::Approx(kMostStretch).epsilon(1e-6));
    // Straight up it goes as far as a side may, and no further.
    at = moveOnto(frameDragged(frame, box, 2, frame.x[2], frame.y[2] + 30.0), box);
    CHECK(at.d == doctest::Approx(kMostStretch).epsilon(1e-6));
    CHECK(stretchOf(at) <= kMostStretch);
    // With the first corner brought back in a little, the second has room sideways again.
    Frame3 eased = frameDragged(frame, box, 1, frame.x[1] - 0.2, frame.y[1]);
    eased = frameDragged(eased, box, 2, eased.x[2] + 0.2, eased.y[2] - 0.2);
    at = moveOnto(eased, box);
    CHECK(at.b == doctest::Approx(0.1));
    CHECK(at.d == doctest::Approx(0.4));
    // Wherever a corner is pulled from wherever, the move still shrinks and the rest stays put.
    std::mt19937_64 dice(77);
    std::uniform_real_distribution<double> part(-0.6, 0.6), pull(-6.0, 6.0);
    for (int n = 0; n < 2000; ++n) {
        Move m;
        m.a = part(dice);
        m.b = part(dice);
        m.c = part(dice);
        m.d = part(dice);
        if (stretchOf(m) > kMostStretch) continue;
        const Frame3 from = frameOf(m, box);
        const int corner = 1 + n % 2;
        const Frame3 to = frameDragged(from, box, corner, pull(dice), pull(dice));
        CHECK(stretchOf(moveOnto(to, box)) <= kMostStretch);
        CHECK(to.x[0] == from.x[0]);
        CHECK(to.x[3 - corner] == from.x[3 - corner]);
        CHECK(to.y[3 - corner] == from.y[3 - corner]);
    }
}

TEST_CASE("chaos game: a game taken over, and its frames dragged, added and taken away") {
    uc::ModuleRegistry registry;
    uc::Module* module = chaosGame(registry);
    uc::Scene fern = module->defaultScene();
    fern.params["game"] = kFern;
    module->tidy(fern);
    fern.view = module->openingView(fern);
    const auto number = [](const uc::Scene& scene, int move, char which) {
        return scene.param(std::string("o") + static_cast<char>('0' + move) + which, -99.0);
    };

    // No game but one's own has frames; and "One of your own", picked from the list, is the fern
    // to begin with.
    CHECK(module->handles(fern).empty());
    uc::Traces none;
    module->traces(fern, none);
    CHECK(none.lines.empty());
    uc::Scene listed = module->defaultScene();
    listed.params["game"] = kOwnGame;
    module->tidy(listed);
    CHECK(module->samePicture(fern, listed));
    CHECK(module->note(listed) == "collage");
    CHECK(module->handles(listed).size() == 12);

    // "Make it my own": the same picture, with a frame for each move. (The shell then shows it
    // from its opening view, which has room for the frames.)
    uc::Scene scene = fern;
    module->pressed(scene, "own");
    module->tidy(scene);
    CHECK(scene.param("game", 0.0) == kOwnGame);
    CHECK(scene.param("ownCount", 0.0) == 4.0);
    CHECK(module->samePicture(fern, scene));
    CHECK(module->firstView(scene) == module->openingView(scene));
    CHECK(module->openingView(scene).height > module->openingView(fern).height * 1.1);
    std::vector<uc::Handle> corners = module->handles(scene);
    REQUIRE(corners.size() == 12);
    for (size_t i = 0; i < corners.size(); ++i) CHECK(corners[i].minor == (i % 3 != 0));
    // The big frame (the move that makes the fern smaller) is nearly the size of the box round
    // the fern.
    const Measured box = measure(gameFor(ofKind(kFern)), 100000);
    CHECK(corners[3].x == doctest::Approx(0.85 * box.left + 0.04 * box.bottom).epsilon(0.05));
    CHECK(corners[4].x - corners[3].x == doctest::Approx(0.85 * (box.right - box.left)).epsilon(0.05));
    CHECK(corners[5].y - corners[3].y == doctest::Approx(0.85 * (box.top - box.bottom)).epsilon(0.05));
    uc::Traces frames;
    module->traces(scene, frames);
    REQUIRE(frames.lines.size() == 5);  // the box, and the four frames
    for (const uc::Trace& line : frames.lines) {
        CHECK(line.points.size() == 5);
        CHECK(line.points.front().x == line.points.back().x);
        CHECK_FALSE(line.fades);
        CHECK_FALSE(line.head);
    }
    CHECK(frames.lines[2].points[0].x == corners[3].x);
    CHECK(frames.lines[2].points[1].y == corners[4].y);
    CHECK(frames.lines[2].points[3].x == corners[5].x);
    // (The fourth corner, which has no handle: across from the first.)
    CHECK(frames.lines[2].points[2].x == doctest::Approx(corners[4].x + corners[5].x - corners[3].x));
    CHECK(frames.lines[2].points[2].y == doctest::Approx(corners[4].y + corners[5].y - corners[3].y));
    // Pressed again it does nothing; and a game with a rule, or with too many moves, cannot be
    // taken over.
    const uc::Scene once = scene;
    module->pressed(scene, "own");
    CHECK(scene.params == once.params);
    uc::Scene ruled = module->defaultScene();
    ruled.params["corners"] = 4.0;
    ruled.params["rule"] = kNotTheSame;
    module->tidy(ruled);
    const uc::Scene ruledBefore = ruled;
    module->pressed(ruled, "own");
    CHECK(ruled.params == ruledBefore.params);
    CHECK(module->readout(ruled).lines.back().find("Make it my own needs") == 0);
    uc::Scene crowded = module->defaultScene();
    crowded.params["corners"] = 9.0;
    module->tidy(crowded);
    module->pressed(crowded, "own");
    CHECK(crowded.param("game", 0.0) == kCornersGame);
    // Every other game as it opens can be: and is then the same picture.
    for (int kind = 0; kind < kOwnGame; ++kind) {
        CAPTURE(kind);
        uc::Scene other = module->defaultScene();
        other.params["game"] = kind;
        module->tidy(other);
        uc::Scene taken = other;
        module->pressed(taken, "own");
        module->tidy(taken);
        CHECK(taken.param("game", 0.0) == kOwnGame);
        CHECK(module->samePicture(other, taken));
        CHECK(module->handles(taken).size() == 3 * static_cast<size_t>(taken.param("ownCount", 0.0)));
    }
    // And with their settings anywhere but where they open.
    const struct {
        int kind;
        const char* setting;
        double value;
        const char* second;
        double secondValue;
    } changed[] = {{kCornersGame, "jump", 1.9, "corners", 3.0},         {kCornersGame, "jump", 0.62, "twist", 20.0},
                   {kCornersGame, "corners", 5.0, "extras", 1.0},       {kCornersGame, "corners", 7.0, "jump", 0.7},
                   {kFern, "fernCurl", 0.3, "fernCurl", 0.3},           {kFern, "fernCurl", -0.3, "fernCurl", -0.3},
                   {kDragon, "dragonAngle", 58.0, "dragonAngle", 58.0}, {kLevy, "levyAngle", 20.0, "levyAngle", 20.0},
                   {kKoch, "kochAngle", 85.0, "kochAngle", 85.0}};
    for (const auto& c : changed) {
        CAPTURE(std::string(c.setting));
        CAPTURE(c.value);
        uc::Scene other = module->defaultScene();
        other.params["game"] = c.kind;
        other.params[c.setting] = c.value;
        other.params[c.second] = c.secondValue;
        module->tidy(other);
        uc::Scene taken = other;
        module->pressed(taken, "own");
        module->tidy(taken);
        REQUIRE(taken.param("game", 0.0) == kOwnGame);
        CHECK(module->samePicture(other, taken));
        // Each reshaping corner can be told from every frame's first corner.
        taken.view = module->openingView(taken);
        const std::vector<uc::Handle> all = module->handles(taken);
        for (size_t i = 0; i < all.size(); ++i)
            for (size_t j = 0; j < all.size(); j += 3)
                if (i % 3 != 0) CHECK(std::hypot(all[i].x - all[j].x, all[i].y - all[j].y) > 0.008 * taken.view.height);
    }

    // The stem is a frame squeezed flat, with its second corner on its first. The second is
    // shown a little to the right, so that either can be taken hold of; the third is where it is.
    {
        const Game fernGame = gameFor(ofKind(kFern));
        const double height = scene.view.height;
        const double shown = std::hypot(corners[1].x - corners[0].x, corners[1].y - corners[0].y);
        CHECK(shown > 0.015 * height);
        CHECK(shown < 0.03 * height);
        // (and clear of the other frames' first corners too: a frond starts close by)
        for (size_t j = 0; j < corners.size(); j += 3)
            CHECK(std::hypot(corners[1].x - corners[j].x, corners[1].y - corners[j].y) > 0.012 * height);
        double topX = scene.param("ownLeft", 0.0), topY = scene.param("ownTop", 0.0);
        applyMove(fernGame.moves[0], topX, topY);
        CHECK(corners[2].x == doctest::Approx(topX));
        CHECK(corners[2].y == doctest::Approx(topY));
        // Taken by its first corner it goes whole, and Barnsley's chances stay.
        uc::Scene stem = scene;
        module->handleMoved(stem, 0, corners[0].x + 0.5, corners[0].y + 0.2);
        module->tidy(stem);
        CHECK(number(stem, 0, 'a') == 0.0);
        CHECK(number(stem, 0, 'e') == doctest::Approx(0.5));
        CHECK(number(stem, 1, 'g') == doctest::Approx(0.85));
        // Taken by its second it opens out, to where the pointer is.
        stem = scene;
        module->handleMoved(stem, 1, corners[1].x + 0.6, corners[1].y);
        module->tidy(stem);
        const double wide = scene.param("ownRight", 0.0) - scene.param("ownLeft", 0.0);
        CHECK(number(stem, 0, 'a') == doctest::Approx((corners[1].x + 0.6 - corners[0].x) / wide).epsilon(1e-5));
        CHECK(module->handles(stem)[1].x == doctest::Approx(corners[1].x + 0.6).epsilon(1e-5));
    }

    // A frame dragged whole: only its shift changes, and the chances stay as the fern had them.
    const double chanceBefore = number(scene, 1, 'g');
    CHECK(chanceBefore == doctest::Approx(0.85));
    module->handleMoved(scene, 3, corners[3].x + 0.5, corners[3].y + 0.25);
    module->tidy(scene);
    CHECK(number(scene, 1, 'a') == doctest::Approx(0.85));
    CHECK(number(scene, 1, 'e') == doctest::Approx(0.5).epsilon(1e-6));
    CHECK(number(scene, 1, 'f') == doctest::Approx(1.85).epsilon(1e-6));
    CHECK(number(scene, 1, 'g') == chanceBefore);
    CHECK_FALSE(module->samePicture(fern, scene));
    CHECK(module->handles(scene)[3].x == doctest::Approx(corners[3].x + 0.5));
    CHECK(module->handles(scene)[4].x == doctest::Approx(corners[4].x + 0.5));
    CHECK(module->handles(scene)[0].x == corners[0].x);
    // Reshaped: that corner goes where it is put, the other two stay, and every chance is now
    // by its frame's size.
    corners = module->handles(scene);
    module->handleMoved(scene, 4, corners[4].x - 0.8, corners[4].y + 1.0);
    module->tidy(scene);
    std::vector<uc::Handle> now = module->handles(scene);
    CHECK(now[4].x == doctest::Approx(corners[4].x - 0.8).epsilon(1e-5));
    CHECK(now[4].y == doctest::Approx(corners[4].y + 1.0).epsilon(1e-5));
    CHECK(now[3].x == doctest::Approx(corners[3].x).epsilon(1e-5));
    CHECK(now[5].y == doctest::Approx(corners[5].y).epsilon(1e-5));
    const double det = number(scene, 1, 'a') * number(scene, 1, 'd') - number(scene, 1, 'b') * number(scene, 1, 'c');
    CHECK(number(scene, 1, 'g') == doctest::Approx(std::fabs(det)));
    CHECK(number(scene, 0, 'g') == kLeastChance);  // the stem, squeezed flat
    // Pulled out as far as can be, the move still shrinks; pulled away as far as can be, the
    // frame is still within reach.
    module->handleMoved(scene, 4, 500.0, 300.0);
    module->handleMoved(scene, 5, -400.0, 900.0);
    module->handleMoved(scene, 3, 1e9, -1e9);
    module->tidy(scene);
    {
        Move m;
        m.a = number(scene, 1, 'a');
        m.b = number(scene, 1, 'b');
        m.c = number(scene, 1, 'c');
        m.d = number(scene, 1, 'd');
        CHECK(stretchOf(m) <= kMostStretch + 1e-6);
        CHECK(stretchOf(m) > 0.9);
        CHECK(std::fabs(module->handles(scene)[3].x) < 30.0);
        CHECK(std::fabs(module->handles(scene)[3].y) < 60.0);
        // It is still a picture that can be measured and shown.
        const uc::View2D opening = module->openingView(scene);
        CHECK(std::isfinite(opening.height));
        CHECK(opening.height > 0.0);
    }
    // Nothing happens for a corner that is not there, or a place that is nowhere.
    const uc::Scene steady = scene;
    module->handleMoved(scene, 12, 0.0, 0.0);
    module->handleMoved(scene, -1, 0.0, 0.0);
    module->handleMoved(scene, 4, std::nan(""), 1.0);
    CHECK(scene.params == steady.params);

    // "Add a frame", up to eight; the view stays where it is for each.
    scene.view = {0.3, 4.0, 2.0};
    for (int i = 0; i < 6; ++i) {
        module->pressed(scene, "frame");
        module->tidy(scene);
        CHECK(module->firstView(scene) == scene.view);
    }
    CHECK(scene.param("ownCount", 0.0) == kMostOwnMoves);
    CHECK(module->handles(scene).size() == 3 * static_cast<size_t>(kMostOwnMoves));
    CHECK(number(scene, 7, 'a') == 0.5);
    CHECK(number(scene, 7, 'g') == doctest::Approx(0.25));
    // No two frames start on the same spot: each can be taken hold of.
    {
        const std::vector<uc::Handle> all = module->handles(scene);
        const double wide = scene.param("ownRight", 0.0) - scene.param("ownLeft", 0.0);
        for (size_t i = 12; i < all.size(); i += 3)
            for (size_t j = 12; j < i; j += 3) CHECK(std::hypot(all[i].x - all[j].x, all[i].y - all[j].y) > 0.05 * wide);
    }
    // ...but a game picked afresh from the list starts at its opening view. (The shell forgets
    // what is about the view when the game changes.)
    uc::Scene afresh = scene;
    afresh.params["ownStay"] = 0.0;
    CHECK(module->firstView(afresh) == module->openingView(afresh));
    // A right-click on any corner of a frame takes the frame away, and those after it move up;
    // the last two stay.
    const double sixthE = number(scene, 6, 'e');
    REQUIRE(module->handleRemoved(scene, 3 * 5 + 2));
    module->tidy(scene);
    CHECK(scene.param("ownCount", 0.0) == kMostOwnMoves - 1);
    CHECK(number(scene, 5, 'e') == doctest::Approx(sixthE));
    CHECK(number(scene, 7, 'g') == 0.0);           // (the place left empty is as an unused one starts)
    for (int i = 0; i < kMostOwnMoves - 1; ++i) {  // and the chances are by size, of those left
        const double size = std::fabs(number(scene, i, 'a') * number(scene, i, 'd') - number(scene, i, 'b') * number(scene, i, 'c'));
        CHECK(number(scene, i, 'g') == doctest::Approx(std::max(size, kLeastChance)));
    }
    // One more added now is not laid on the one added before, which has moved up a place.
    {
        module->pressed(scene, "frame");
        module->tidy(scene);
        const std::vector<uc::Handle> all = module->handles(scene);
        const double wide = scene.param("ownRight", 0.0) - scene.param("ownLeft", 0.0);
        for (size_t j = 0; j + 3 < all.size(); j += 3)
            CHECK(std::hypot(all[all.size() - 3].x - all[j].x, all[all.size() - 3].y - all[j].y) > 0.05 * wide);
        REQUIRE(module->handleRemoved(scene, static_cast<int>(all.size()) - 1));
        module->tidy(scene);
    }
    while (scene.param("ownCount", 0.0) > kFewestOwnMoves) {
        REQUIRE(module->handleRemoved(scene, 0));
        module->tidy(scene);
    }
    CHECK_FALSE(module->handleRemoved(scene, 0));
    CHECK(module->handles(scene).size() == 6);
    CHECK_FALSE(module->handleRemoved(fern, 0));
    CHECK_FALSE(module->handleClicked(scene, 0));

    // A scene of nonsense still gives a game that can be played and measured.
    uc::Scene wild = module->defaultScene();
    wild.params["game"] = kOwnGame;
    wild.params["ownCount"] = 99.0;
    wild.params["o0a"] = std::nan("");
    wild.params["o1e"] = 1e30;
    wild.params["o2g"] = -5.0;
    wild.params["ownLeft"] = 5.0;
    wild.params["ownRight"] = -5.0;
    module->tidy(wild);
    CHECK(module->handles(wild).size() == 3 * static_cast<size_t>(kMostOwnMoves));
    for (const uc::Handle& corner : module->handles(wild)) {
        CHECK(std::isfinite(corner.x));
        CHECK(std::isfinite(corner.y));
    }
    CHECK(std::isfinite(module->openingView(wild).height));

    // A scene written by hand with a frame that does not shrink: the frame is made to, and can
    // then be reshaped like any other. (Found by the review: it could not be moved at all.)
    uc::Scene swollen = module->defaultScene();
    swollen.params["game"] = kOwnGame;
    module->tidy(swollen);
    swollen.params["ownCount"] = 2.0;
    swollen.params["ownLeft"] = swollen.params["ownBottom"] = -1.0;
    swollen.params["ownRight"] = swollen.params["ownTop"] = 1.0;
    for (const char which : {'a', 'b', 'c', 'd', 'e', 'f'})
        swollen.params[std::string("o0") + which] = which == 'a' || which == 'd' ? 0.97 : 0.0;
    for (const char which : {'a', 'b', 'c', 'd', 'e', 'f'})
        swollen.params[std::string("o1") + which] = which == 'a' || which == 'd' ? 0.3 : 5.0;
    swollen.params["o1b"] = swollen.params["o1c"] = 0.0;
    module->tidy(swollen);
    swollen.view = {0.0, 0.0, 4.0};
    const std::vector<uc::Handle> held = module->handles(swollen);
    REQUIRE(held.size() == 6);
    CHECK(held[1].x - held[0].x == doctest::Approx(2.0 * kMostStretch).epsilon(1e-5));
    CHECK(held[2].y - held[0].y == doctest::Approx(2.0 * kMostStretch).epsilon(1e-5));
    CHECK(std::isfinite(module->openingView(swollen).height));
    module->handleMoved(swollen, 1, held[1].x - 0.5, held[1].y);
    module->tidy(swollen);
    CHECK(number(swollen, 0, 'a') == doctest::Approx(kMostStretch - 0.25).epsilon(1e-5));
    CHECK(number(swollen, 0, 'd') == doctest::Approx(kMostStretch).epsilon(1e-5));
}

TEST_CASE("chaos game: the wheel over a frame's corner makes the frame larger or smaller, and with Shift turns it") {
    uc::ModuleRegistry registry;
    uc::Module* module = chaosGame(registry);
    uc::Scene fern = module->defaultScene();
    fern.params["game"] = kFern;
    module->tidy(fern);
    fern.view = module->openingView(fern);
    // Not a game of one's own: the wheel is the view's.
    CHECK_FALSE(module->handleRolled(fern, 3, 1.0, false));
    uc::Scene scene = fern;
    module->pressed(scene, "own");
    module->tidy(scene);
    scene.view = module->openingView(scene);
    const uc::Scene before = scene;
    const std::vector<uc::Handle> was = module->handles(before);
    REQUIRE(was.size() == 12);

    // One notch forward over any corner of the big frame: its two sides are 1.08 as long, from
    // the same first corner. The other frames stay where they are.
    for (const int corner : {3, 4, 5}) {
        CAPTURE(corner);
        scene = before;
        REQUIRE(module->handleRolled(scene, corner, 1.0, false));
        module->tidy(scene);
        const std::vector<uc::Handle> now = module->handles(scene);
        REQUIRE(now.size() == 12);
        CHECK(now[3].x == doctest::Approx(was[3].x).epsilon(1e-6));
        CHECK(now[3].y == doctest::Approx(was[3].y).epsilon(1e-6));
        for (const size_t c : {size_t{4}, size_t{5}}) {
            CHECK(now[c].x - now[3].x == doctest::Approx((was[c].x - was[3].x) * 1.08).epsilon(1e-5));
            CHECK(now[c].y - now[3].y == doctest::Approx((was[c].y - was[3].y) * 1.08).epsilon(1e-5));
        }
        for (const size_t other : {size_t{6}, size_t{7}, size_t{8}, size_t{9}, size_t{10}, size_t{11}}) {
            CHECK(now[other].x == doctest::Approx(was[other].x).epsilon(1e-6));
            CHECK(now[other].y == doctest::Approx(was[other].y).epsilon(1e-6));
        }
        CHECK_FALSE(module->samePicture(before, scene));
        REQUIRE(module->handleRolled(scene, corner, -1.0, false));
        module->tidy(scene);
        CHECK(module->handles(scene)[4].x == doctest::Approx(was[4].x).epsilon(1e-6));
        CHECK(module->handles(scene)[5].y == doctest::Approx(was[5].y).epsilon(1e-6));
    }

    // With Shift, eighteen notches are a quarter turn anticlockwise about the first corner, and
    // the frame is as large as it was (so the moves' chances, which go by size, are left alone).
    scene = before;
    REQUIRE(module->handleRolled(scene, 4, 18.0, true));
    module->tidy(scene);
    std::vector<uc::Handle> now = module->handles(scene);
    CHECK(now[3].x == doctest::Approx(was[3].x).epsilon(1e-6));
    for (const size_t c : {size_t{4}, size_t{5}}) {
        CHECK(now[c].x - now[3].x == doctest::Approx(-(was[c].y - was[3].y)).epsilon(1e-5));
        CHECK(now[c].y - now[3].y == doctest::Approx(was[c].x - was[3].x).epsilon(1e-5));
    }
    for (const char* id : {"o0g", "o1g", "o2g", "o3g"}) CHECK(scene.param(id, -1.0) == before.param(id, -2.0));

    // A frame dragged by its first corner as far out as a frame may go has its other corners
    // further out still. The wheel can bring those in (smaller), and will not take them further.
    scene = before;
    module->handleMoved(scene, 3, 1e6, was[3].y);
    module->tidy(scene);
    const uc::Scene farOut = scene;
    const std::vector<uc::Handle> out = module->handles(farOut);
    REQUIRE(out[4].x > out[3].x);
    CHECK(module->handleRolled(scene, 3, 1.0, false));
    CHECK(scene.params == farOut.params);
    CHECK(module->handleRolled(scene, 3, -1.0, false));
    module->tidy(scene);
    now = module->handles(scene);
    CHECK(now[3].x == doctest::Approx(out[3].x).epsilon(1e-6));
    CHECK(now[4].x - now[3].x == doctest::Approx((out[4].x - out[3].x) / 1.08).epsilon(1e-5));

    // Limits: rolled forward for ever the frame stops at the size a move may be, and rolled back
    // for ever while it can still be seen, its shape kept both times. The wheel stays the frame's.
    scene = before;
    const double leaning = std::atan2(was[5].y - was[3].y, was[5].x - was[3].x) - std::atan2(was[4].y - was[3].y, was[4].x - was[3].x);
    for (int i = 0; i < 200; ++i) CHECK(module->handleRolled(scene, 3, 1.0, false));
    module->tidy(scene);
    now = module->handles(scene);
    const double grown = std::hypot(now[4].x - now[3].x, now[4].y - now[3].y), began = std::hypot(was[4].x - was[3].x, was[4].y - was[3].y);
    // (The fern's big frame is 0.851 of the box already, and a move may stretch things 0.95.)
    CHECK(grown == doctest::Approx(began * 0.95 / std::hypot(0.85, 0.04)).epsilon(1e-4));
    CHECK(std::remainder(
              std::atan2(now[5].y - now[3].y, now[5].x - now[3].x) - std::atan2(now[4].y - now[3].y, now[4].x - now[3].x) - leaning,
              2.0 * kPi) == doctest::Approx(0.0).epsilon(1e-4));
    for (int i = 0; i < 800; ++i) CHECK(module->handleRolled(scene, 3, -1.0, false));
    module->tidy(scene);
    // (Seen from close to, where the corners of so small a frame are apart on the screen.)
    scene.view.height = 0.01;
    now = module->handles(scene);
    const double shrunk =
        std::max(std::hypot(now[4].x - now[3].x, now[4].y - now[3].y), std::hypot(now[5].x - now[3].x, now[5].y - now[3].y));
    CHECK(shrunk > 0.0);
    CHECK(shrunk < began * 0.05);

    // Nonsense, and corners there are not, are not the frame's.
    scene = before;
    CHECK_FALSE(module->handleRolled(scene, 12, 1.0, false));
    CHECK_FALSE(module->handleRolled(scene, -1, 1.0, false));
    CHECK_FALSE(module->handleRolled(scene, 3, std::nan(""), false));
    CHECK(scene.params == before.params);
}

TEST_CASE("chaos game: a curve of one's own, in the sums") {
    const auto sameMoves = [](const Game& a, const Game& b) {
        REQUIRE(a.count == b.count);
        for (int i = 0; i < a.count; ++i) {
            CAPTURE(i);
            CHECK(a.moves[i].a == doctest::Approx(b.moves[i].a).epsilon(1e-9));
            CHECK(a.moves[i].b == doctest::Approx(b.moves[i].b).epsilon(1e-9));
            CHECK(a.moves[i].c == doctest::Approx(b.moves[i].c).epsilon(1e-9));
            CHECK(a.moves[i].d == doctest::Approx(b.moves[i].d).epsilon(1e-9));
            CHECK(a.moves[i].e == doctest::Approx(b.moves[i].e).epsilon(1e-9));
            CHECK(a.moves[i].f == doctest::Approx(b.moves[i].f).epsilon(1e-9));
            // (Chances count only against each other.)
            CHECK(a.moves[i].chance / a.moves[0].chance == doctest::Approx(b.moves[i].chance / b.moves[0].chance).epsilon(1e-9));
        }
    };
    // As it starts, it is Koch's curve, move for move: four copies a third as long.
    const Settings start = ofKind(kOwnCurve);
    REQUIRE(stretchesOf(start) == 4);
    sameMoves(gameFor(start), gameFor(ofKind(kKoch)));
    CHECK(curveDimension(start) == doctest::Approx(std::log(4.0) / std::log(3.0)).epsilon(1e-9));

    // One bend, the corner of a right angle: Lévy's C curve, which fills an area.
    Settings angle = ofKind(kOwnCurve);
    angle.bends = 1;
    angle.bendX[0] = 0.5, angle.bendY[0] = 0.5;
    sameMoves(gameFor(angle), gameFor(ofKind(kLevy)));
    CHECK(curveDimension(angle) == doctest::Approx(2.0).epsilon(1e-9));

    // Eight stretches a quarter as long (Minkowski's sausage): one and a half.
    Settings sausage = ofKind(kOwnCurve);
    sausage.bends = 7;
    const double at[7][2] = {{0.25, 0.0}, {0.25, 0.25}, {0.5, 0.25}, {0.5, 0.0}, {0.5, -0.25}, {0.75, -0.25}, {0.75, 0.0}};
    for (int i = 0; i < 7; ++i) sausage.bendX[i] = at[i][0], sausage.bendY[i] = at[i][1];
    CHECK(curveDimension(sausage) == doctest::Approx(1.5).epsilon(1e-9));
    CHECK(gameFor(sausage).count == 8);
    // A straight line in three: a line's 1.
    Settings straight = ofKind(kOwnCurve);
    straight.bends = 2;
    straight.bendX[0] = 0.25, straight.bendY[0] = 0.0, straight.bendX[1] = 0.75, straight.bendY[1] = 0.0;
    CHECK(curveDimension(straight) == doctest::Approx(1.0).epsilon(1e-9));

    // Each move puts the whole line, from (0, 0) to (1, 0), on its own stretch, the same way
    // round; and a stretch is landed in as often as its share of the curve, shares that add
    // up to 1.
    Settings lopsided = ofKind(kOwnCurve);
    const double bendsAt[3][2] = {{0.25, 0.25}, {0.5, -0.125}, {0.75, 0.375}};
    for (int i = 0; i < 3; ++i) lopsided.bendX[i] = bendsAt[i][0], lopsided.bendY[i] = bendsAt[i][1];
    const Game game = gameFor(lopsided);
    REQUIRE(game.count == 4);
    double shares = 0.0;
    for (int i = 0; i < game.count; ++i) {
        CAPTURE(i);
        double fromX = 0.0, fromY = 0.0, toX = 1.0, toY = 0.0, px = 0.0, py = 0.0, qx = 0.0, qy = 0.0;
        applyMove(game.moves[i], fromX, fromY);
        applyMove(game.moves[i], toX, toY);
        curvePoint(lopsided, i, px, py);
        curvePoint(lopsided, i + 1, qx, qy);
        CHECK(fromX == doctest::Approx(px));
        CHECK(fromY == doctest::Approx(py));
        CHECK(toX == doctest::Approx(qx));
        CHECK(toY == doctest::Approx(qy));
        CHECK(game.moves[i].a * game.moves[i].d - game.moves[i].b * game.moves[i].c > 0.0);
        CHECK(game.moves[i].chance == doctest::Approx(std::pow(std::hypot(qx - px, qy - py), curveDimension(lopsided))));
        shares += game.moves[i].chance;
    }
    CHECK(shares == doctest::Approx(1.0).epsilon(1e-9));
    CHECK(curveDimension(lopsided) > 1.5);
    CHECK(curveDimension(lopsided) < 2.0);
    // A very short stretch has its true share, however small: nothing is added to it.
    Settings crumb = ofKind(kOwnCurve);
    crumb.bends = 2;
    crumb.bendX[0] = 0.5, crumb.bendY[0] = 0.5, crumb.bendX[1] = 0.52, crumb.bendY[1] = 0.5;
    const Game crumbs = gameFor(crumb);
    REQUIRE(crumbs.count == 3);
    CHECK(crumbs.moves[1].chance == doctest::Approx(std::pow(0.02, curveDimension(crumb))).epsilon(1e-6));
    CHECK(crumbs.moves[1].chance < 0.001);
    CHECK(crumbs.moves[0].chance + crumbs.moves[1].chance + crumbs.moves[2].chance == doctest::Approx(1.0).epsilon(1e-9));

    // The nearest place a bend may be: within reach of both its neighbours, and where it
    // already is if that will do.
    double x = 0.4, y = 0.3;
    CHECK(bendWithinReach(0.0, 0.0, 1.0, 0.0, x, y));
    CHECK(x == 0.4);
    CHECK(y == 0.3);
    x = 0.5, y = 30.0;
    CHECK(bendWithinReach(0.0, 0.0, 1.0, 0.0, x, y));
    CHECK(x == doctest::Approx(0.5).epsilon(1e-3));
    CHECK(std::hypot(x, y) <= kLongestStretch);
    CHECK(std::hypot(x, y) > kLongestStretch - 1e-3);
    x = 0.0, y = 0.0;  // right on a neighbour
    CHECK(bendWithinReach(0.0, 0.0, 0.5, 0.3, x, y));
    CHECK(std::hypot(x, y) >= kShortestStretch);
    CHECK(std::hypot(x, y) < kShortestStretch + 1e-3);
    // (Right on one that is nearly out of the other's reach: as near it as the other allows.)
    x = 0.0, y = 0.0;
    CHECK(bendWithinReach(0.0, 0.0, 1.0, 0.0, x, y));
    CHECK(x == doctest::Approx(1.0 - kLongestStretch).epsilon(1e-3));
    CHECK(y == doctest::Approx(0.0));
    // (Neighbours too far apart for any place to be within reach of both.)
    x = 0.0, y = 0.0;
    CHECK_FALSE(bendWithinReach(-4.0, -4.0, 4.0, 4.0, x, y));

    // Nonsense, as a scene written by hand might hold: a stretch too long to be a move is cut
    // to what a move may be, stretches too long all round still give a game, and a number of
    // bends out of range is brought into it.
    Settings longOne = ofKind(kOwnCurve);
    longOne.bends = 1;
    longOne.bendX[0] = 0.99, longOne.bendY[0] = 0.0;
    CHECK(stretchOf(gameFor(longOne).moves[0]) <= kMostStretch * (1.0 + 1e-6));
    Settings wild = ofKind(kOwnCurve);
    wild.bends = 40;
    for (int i = 0; i < kMostBends; ++i) wild.bendX[i] = i % 2 == 0 ? 3.0 : -3.0, wild.bendY[i] = 2.0;
    const Game wildGame = gameFor(wild);
    CHECK(wildGame.count == kMostBends + 1);
    for (int i = 0; i < wildGame.count; ++i) {
        CHECK(stretchOf(wildGame.moves[i]) <= kMostStretch * (1.0 + 1e-6));
        CHECK(wildGame.moves[i].chance > 0.0);
    }
    CHECK(curveDimension(wild) > 2.0);
    wild.bends = -3;
    CHECK(gameFor(wild).count == kFewestBends + 1);
}

TEST_CASE("chaos game: the module's curve of one's own is bent by its bends, which are added and taken out") {
    uc::ModuleRegistry registry;
    uc::Module* module = chaosGame(registry);
    uc::Scene scene = module->defaultScene();
    scene.params["game"] = kOwnCurve;
    module->tidy(scene);
    scene.view = module->openingView(scene);
    const uc::Scene before = scene;
    CHECK(module->note(scene) == "curve-of-your-own");
    const auto said = [&](const uc::Scene& of) {
        std::string all;
        for (const std::string& line : module->readout(of).lines) all += line + "\n";
        return all;
    };
    const auto apart = [](const uc::Handle& a, const uc::Handle& b) { return std::hypot(a.x - b.x, a.y - b.y); };

    // It starts as Koch's curve: three bends to take hold of, a tent on the middle third; the
    // line through them drawn over the picture, from one fixed end to the other.
    std::vector<uc::Handle> bends = module->handles(scene);
    REQUIRE(bends.size() == 3);
    CHECK(bends[0].x == doctest::Approx(1.0 / 3.0));
    CHECK(bends[1].x == doctest::Approx(0.5));
    CHECK(bends[1].y == doctest::Approx(std::sqrt(3.0) / 6.0));
    CHECK(bends[2].y == doctest::Approx(0.0));
    uc::Traces drawn;
    module->traces(scene, drawn);
    REQUIRE(drawn.lines.size() == 1);
    REQUIRE(drawn.lines[0].points.size() == 5);
    CHECK(drawn.lines[0].points.front().x == 0.0);
    CHECK(drawn.lines[0].points.back().x == 1.0);
    CHECK(drawn.lines[0].points.back().y == 0.0);
    CHECK(drawn.lines[0].points[2].y == doctest::Approx(bends[1].y));
    CHECK_FALSE(drawn.lines[0].fades);
    CHECK(drawn.spots.size() == 2);
    CHECK(said(scene).find("4 stretches") != std::string::npos);
    CHECK(said(scene).find("1.26") != std::string::npos);
    CHECK(said(scene).find("a right-click takes it out") != std::string::npos);

    // A bend dragged goes where it is taken, and it is another picture.
    module->handleMoved(scene, 1, 0.5, 0.45);
    module->tidy(scene);
    bends = module->handles(scene);
    CHECK(bends[1].x == doctest::Approx(0.5));
    CHECK(bends[1].y == doctest::Approx(0.45));
    CHECK(bends[0].x == doctest::Approx(1.0 / 3.0));
    CHECK_FALSE(module->samePicture(before, scene));
    // Taken too far, it stops where the stretches that meet at it are as long as a move may
    // be; taken on to its neighbour, it stops a little short of it.
    module->handleMoved(scene, 1, 0.5, 50.0);
    bends = module->handles(scene);
    CHECK(bends[1].y > 0.45);
    CHECK(apart(bends[0], bends[1]) <= kLongestStretch + 1e-6);
    CHECK(apart(bends[0], bends[1]) > kLongestStretch - 0.01);
    scene = before;
    module->handleMoved(scene, 1, 1.0 / 3.0, 0.0);
    bends = module->handles(scene);
    CHECK(apart(bends[0], bends[1]) >= kShortestStretch - 1e-6);
    CHECK(apart(bends[0], bends[1]) < kShortestStretch + 0.01);
    // (The ends count too: the first bend cannot be laid on the start of the line.)
    scene = before;
    module->handleMoved(scene, 0, 0.0, 0.0);
    bends = module->handles(scene);
    CHECK(std::hypot(bends[0].x, bends[0].y) >= kShortestStretch - 1e-6);
    CHECK(std::hypot(bends[0].x, bends[0].y) < kShortestStretch + 0.01);
    // Held at its limit a bend still follows the pointer round, drag after drag: it is at the
    // nearest place it may be, and not stuck where it first stopped.
    scene = before;
    module->handleMoved(scene, 1, 0.5, 50.0);
    module->tidy(scene);
    const double topX = module->handles(scene)[1].x;
    module->handleMoved(scene, 1, 30.0, 50.0);
    module->tidy(scene);
    bends = module->handles(scene);
    CHECK(bends[1].x > topX + 0.05);
    CHECK(apart(bends[0], bends[1]) <= kLongestStretch);
    CHECK(apart(bends[2], bends[1]) <= kLongestStretch);
    CHECK(std::max(apart(bends[0], bends[1]), apart(bends[2], bends[1])) > kLongestStretch - 0.001);
    module->handleMoved(scene, 1, -30.0, 50.0);
    module->tidy(scene);
    CHECK(module->handles(scene)[1].x < topX - 0.05);
    // Nonsense moves nothing, nor does a bend there is not; and the wheel is the view's.
    scene = before;
    module->handleMoved(scene, 1, std::nan(""), 0.2);
    module->handleMoved(scene, 3, 0.5, 0.2);
    module->handleMoved(scene, -1, 0.5, 0.2);
    CHECK_FALSE(module->handleRolled(scene, 1, 1.0, false));
    CHECK(scene.params == before.params);

    // A right-click takes a bend out, and the line goes straight past where it was: with the
    // tent's top gone, three stretches in a line, which is a line and no more. Never the last
    // bend, though.
    REQUIRE(module->handleRemoved(scene, 1));
    module->tidy(scene);
    bends = module->handles(scene);
    REQUIRE(bends.size() == 2);
    CHECK(bends[0].x == doctest::Approx(1.0 / 3.0));
    CHECK(bends[1].x == doctest::Approx(2.0 / 3.0));
    CHECK(said(scene).find("3 stretches") != std::string::npos);
    CHECK(said(scene).find("1.00") != std::string::npos);
    // (A line pulled straight has no height to frame: "Make it my own" does nothing, and the
    // panel says why.)
    CHECK(said(scene).find("some width and some height") != std::string::npos);
    CHECK(said(before).find("some width and some height") == std::string::npos);
    {
        uc::Scene flat = scene;
        module->pressed(flat, "own");
        CHECK(flat.params == scene.params);
    }
    REQUIRE(module->handleRemoved(scene, 0));
    module->tidy(scene);
    bends = module->handles(scene);
    REQUIRE(bends.size() == 1);
    CHECK(bends[0].x == doctest::Approx(2.0 / 3.0));
    CHECK(said(scene).find("Drag the bend") != std::string::npos);
    const uc::Scene one = scene;
    CHECK_FALSE(module->handleRemoved(scene, 0));
    CHECK_FALSE(module->handleRemoved(scene, 1));
    CHECK(scene.params == one.params);
    // (Nor one whose going would leave too long a stretch to be a move.)
    uc::Scene nearEnd = before;
    module->handleRemoved(nearEnd, 1);
    module->handleMoved(nearEnd, 1, 0.97, 0.0);
    module->handleMoved(nearEnd, 0, 0.5, 0.3);
    module->tidy(nearEnd);
    const uc::Scene held = nearEnd;
    CHECK_FALSE(module->handleRemoved(nearEnd, 0));
    CHECK(nearEnd.params == held.params);
    // (Nor one whose going would leave a stretch too short to see: the bends either side of
    // the tent's top brought almost together.)
    uc::Scene pinched = before;
    module->handleMoved(pinched, 1, 0.5, 0.3);
    module->handleMoved(pinched, 0, 0.495, 0.0);
    module->handleMoved(pinched, 2, 0.505, 0.0);
    module->tidy(pinched);
    REQUIRE(apart(module->handles(pinched)[0], module->handles(pinched)[2]) < kShortestStretch);
    const uc::Scene pinchedBefore = pinched;
    CHECK_FALSE(module->handleRemoved(pinched, 1));
    CHECK(pinched.params == pinchedBefore.params);

    // A line written by hand with a stretch too long to be a move (which no dragging could
    // put right) is given the line a curve starts with; one that will do is left as it is.
    uc::Scene written = before;
    written.params["bends"] = 2.0;
    written.params["b0x"] = 4.0, written.params["b0y"] = 4.0, written.params["b1x"] = -4.0, written.params["b1y"] = -4.0;
    module->tidy(written);
    bends = module->handles(written);
    REQUIRE(bends.size() == 2);
    CHECK(bends[0].x == doctest::Approx(1.0 / 3.0));
    CHECK(bends[1].x == doctest::Approx(0.5));
    written.params["b0x"] = 0.25, written.params["b0y"] = -0.3, written.params["b1x"] = 0.75, written.params["b1y"] = 0.3;
    module->tidy(written);
    bends = module->handles(written);
    CHECK(bends[0].y == doctest::Approx(-0.3));
    CHECK(bends[1].y == doctest::Approx(0.3));

    // "Add a bend": one more each time, up to seven, in the middle of the longest stretch and
    // out to one side of it; the bends there were stay where they are and in their order, and
    // the view stays where it is.
    scene.view = {0.3, 0.1, 0.7};
    for (int count = 2; count <= kMostBends; ++count) {
        CAPTURE(count);
        const std::vector<uc::Handle> were = module->handles(scene);
        module->pressed(scene, "bend");
        module->tidy(scene);
        bends = module->handles(scene);
        REQUIRE(bends.size() == static_cast<size_t>(count));
        CHECK(module->firstView(scene) == scene.view);
        // (Take the new one out of the list and the old ones are left, in order.)
        size_t matched = 0;
        for (const uc::Handle& bend : bends)
            if (matched < were.size() && apart(bend, were[matched]) < 1e-6) ++matched;
        CHECK(matched == were.size());
        uc::Handle last{0.0, 0.0, false, false};
        for (size_t i = 0; i <= bends.size(); ++i) {
            const uc::Handle next = i < bends.size() ? bends[i] : uc::Handle{1.0, 0.0, false, false};
            CHECK(apart(last, next) >= kShortestStretch);
            CHECK(apart(last, next) <= kLongestStretch);
            last = next;
        }
    }
    const uc::Scene full = scene;
    module->pressed(scene, "bend");
    CHECK(scene.params == full.params);
    CHECK(said(scene).find("8 stretches") != std::string::npos);
    // Picked afresh from the Game list (which forgets what was said about the view), it opens
    // on the whole curve.
    scene.params["ownStay"] = 0.0;
    CHECK(module->firstView(scene) == module->openingView(scene));

    // "Make it my own" takes the curve over, a frame to each stretch.
    module->pressed(scene, "own");
    module->tidy(scene);
    CHECK(scene.param("game", -1.0) == kOwnGame);
    CHECK(scene.param("ownCount", 0.0) == 8.0);
    // (And it opens on its frames: what was said about the view while bends were added is forgotten.)
    scene.params["ownStay"] = 1.0;
    scene.params["game"] = kOwnCurve;
    module->pressed(scene, "own");
    CHECK(scene.param("ownStay", 1.0) == 0.0);

    // The other games have no bends: the button does nothing there.
    uc::Scene fern = before;
    fern.params["game"] = kFern;
    module->tidy(fern);
    const uc::Scene fernBefore = fern;
    module->pressed(fern, "bend");
    CHECK(fern.params == fernBefore.params);
}

TEST_CASE("chaos game: corners put anywhere, in the sums") {
    Settings s = cornersGame(3);
    s.placed = true;
    const double at[3][2] = {{-1.5, -0.75}, {1.25, -0.5}, {0.25, 1.5}};
    for (int k = 0; k < 3; ++k) s.cornerX[k] = at[k][0], s.cornerY[k] = at[k][1];
    const Game game = gameFor(s);
    REQUIRE(game.count == 3);
    CHECK(game.corners == 3);
    // A jump towards a corner leaves that corner where it is, and takes each of the others
    // half-way to it.
    for (int k = 0; k < 3; ++k)
        for (int from = 0; from < 3; ++from) {
            double x = at[from][0], y = at[from][1];
            applyMove(game.moves[k], x, y);
            CHECK(x == doctest::Approx((at[from][0] + at[k][0]) * 0.5));
            CHECK(y == doctest::Approx((at[from][1] + at[k][1]) * 0.5));
        }
    // Played, it is Sierpinski's triangle on those three corners: the point never leaves the
    // triangle, and never lands in the hole in its middle (where it would be less than half-way
    // to every corner). Told by how the point is made up of the three corners, in shares.
    Player player;
    player.x = at[0][0];
    player.y = at[0][1];
    const double whole = (at[1][0] - at[0][0]) * (at[2][1] - at[0][1]) - (at[2][0] - at[0][0]) * (at[1][1] - at[0][1]);
    double least = 1.0, leastOfMost = 1.0;
    for (int i = 0; i < 200000; ++i) {
        play(game, player);
        const double b = ((player.x - at[0][0]) * (at[2][1] - at[0][1]) - (at[2][0] - at[0][0]) * (player.y - at[0][1])) / whole;
        const double c = ((at[1][0] - at[0][0]) * (player.y - at[0][1]) - (player.x - at[0][0]) * (at[1][1] - at[0][1])) / whole;
        const double a = 1.0 - b - c;
        least = std::min({least, a, b, c});
        leastOfMost = std::min(leastOfMost, std::max({a, b, c}));
    }
    CHECK(least > -1e-9);
    CHECK(leastOfMost > 0.5 - 1e-9);

    // The middle to aim for is the corners' own (the average of them), and the middles of the
    // sides lie between one corner and the next.
    s.extras = kCentreAndSideMiddles;
    const Game more = gameFor(s);
    REQUIRE(more.count == 7);
    for (int k = 0; k < 3; ++k) {
        double x = 0.0, y = 0.0;  // (a jump all the way would land on the place aimed for)
        Settings whole1 = s;
        whole1.jump = 1.0;
        applyMove(gameFor(whole1).moves[3 + k], x, y);
        CHECK(x == doctest::Approx((at[k][0] + at[(k + 1) % 3][0]) * 0.5));
        CHECK(y == doctest::Approx((at[k][1] + at[(k + 1) % 3][1]) * 0.5));
    }
    {
        Settings whole1 = s;
        whole1.jump = 1.0;
        double x = 5.0, y = -3.0;
        applyMove(gameFor(whole1).moves[6], x, y);
        CHECK(x == doctest::Approx((at[0][0] + at[1][0] + at[2][0]) / 3.0));
        CHECK(y == doctest::Approx((at[0][1] + at[1][1] + at[2][1]) / 3.0));
    }
    // In a ring, nothing has changed: the middle is the ring's.
    Settings ring = cornersGame(5, 0.5, kAnyCorner, kTheCentre);
    ring.jump = 1.0;
    double x = 2.0, y = 2.0;
    applyMove(gameFor(ring).moves[5], x, y);
    CHECK(x == doctest::Approx(0.0));
    CHECK(y == doctest::Approx(0.0));
}

TEST_CASE("chaos game: the module's corners are taken hold of, moved, taken away and put back in a ring") {
    uc::ModuleRegistry registry;
    uc::Module* module = chaosGame(registry);
    const uc::Scene opening = module->defaultScene();
    const auto ringPlace = [](int corners, int k) {
        double x = 0.0, y = 0.0;
        cornerPlace(corners, k, x, y);
        return std::pair<double, double>{x, y};
    };
    // (What the panel says of the corners: its last line, unless one about Make it my own follows.)
    const auto lastLine = [&](const uc::Scene& scene) {
        const std::vector<std::string> lines = module->readout(scene).lines;
        for (size_t i = lines.size(); i > 0; --i)
            if (lines[i - 1].find("orner") != std::string::npos) return lines[i - 1];
        return std::string();
    };

    // The Corners game opens with three, in a ring, each to be taken hold of.
    std::vector<uc::Handle> corners = module->handles(opening);
    REQUIRE(corners.size() == 3);
    for (int k = 0; k < 3; ++k) {
        CHECK(corners[static_cast<size_t>(k)].x == doctest::Approx(ringPlace(3, k).first));
        CHECK(corners[static_cast<size_t>(k)].y == doctest::Approx(ringPlace(3, k).second));
        CHECK_FALSE(corners[static_cast<size_t>(k)].minor);
    }
    CHECK(lastLine(opening).find("Drag a corner") != std::string::npos);
    // (With three corners, the fewest, nothing is said of taking one away.)
    CHECK(lastLine(opening).find("right-click") == std::string::npos);
    CHECK(opening.param("placed", 9.0) == 0.0);

    // One dragged: it is where it was taken, the others where they were, and it is another
    // picture, seen from where the view is.
    uc::Scene scene = opening;
    scene.view = {0.4, -0.2, 2.5};
    module->handleMoved(scene, 1, 0.3, 1.7);
    module->tidy(scene);
    CHECK(scene.param("placed", 0.0) == 1.0);
    corners = module->handles(scene);
    REQUIRE(corners.size() == 3);
    CHECK(corners[1].x == doctest::Approx(0.3));
    CHECK(corners[1].y == doctest::Approx(1.7));
    for (const size_t k : {size_t{0}, size_t{2}}) {
        CHECK(corners[k].x == doctest::Approx(ringPlace(3, static_cast<int>(k)).first));
        CHECK(corners[k].y == doctest::Approx(ringPlace(3, static_cast<int>(k)).second));
    }
    CHECK_FALSE(module->samePicture(opening, scene));
    // (Picked afresh, as when the Game list comes back to Corners, it opens on its corners.)
    CHECK(module->firstView(scene) == module->openingView(scene));
    CHECK(module->firstView(opening) == module->openingView(opening));
    CHECK(lastLine(scene).find("where you put them") != std::string::npos);
    // The picture's box goes with the corners: the opening view has the dragged corner in it.
    const uc::View2D fitted = module->openingView(scene);
    CHECK(fitted.y + fitted.height * 0.5 > 1.7);

    // No further than a corner may go; nonsense moves nothing; nor does a corner there is not.
    module->handleMoved(scene, 0, 100.0, -100.0);
    corners = module->handles(scene);
    CHECK(corners[0].x == 4.0);
    CHECK(corners[0].y == -4.0);
    const uc::Scene held = scene;
    module->handleMoved(scene, 0, std::nan(""), 0.0);
    module->handleMoved(scene, 3, 0.0, 0.0);
    module->handleMoved(scene, -1, 0.0, 0.0);
    CHECK(scene.params == held.params);

    // More corners, by the slider: the new ones stand where a ring of so many would have them,
    // and those already put stay put. Moving one of the new ones leaves the other where it is.
    scene.params["corners"] = 5.0;
    module->tidy(scene);
    corners = module->handles(scene);
    REQUIRE(corners.size() == 5);
    CHECK(corners[1].x == doctest::Approx(0.3));
    CHECK(corners[0].x == 4.0);
    CHECK(corners[3].x == doctest::Approx(ringPlace(5, 3).first));
    CHECK(corners[4].y == doctest::Approx(ringPlace(5, 4).second));
    CHECK(lastLine(scene).find("a right-click takes it away") != std::string::npos);
    // (Taken away before any of the new ones has been moved: the scene holds places for three
    // of the five, and the two it does not are kept where they stood.)
    {
        uc::Scene fewer = scene;
        REQUIRE(fewer.param("placedCount", 0.0) == 3.0);
        REQUIRE(module->handleRemoved(fewer, 1));
        module->tidy(fewer);
        const std::vector<uc::Handle> left = module->handles(fewer);
        REQUIRE(left.size() == 4);
        CHECK(left[0].x == 4.0);
        CHECK(left[1].x == doctest::Approx(ringPlace(3, 2).first));
        CHECK(left[2].x == doctest::Approx(ringPlace(5, 3).first));
        CHECK(left[2].y == doctest::Approx(ringPlace(5, 3).second));
        CHECK(left[3].x == doctest::Approx(ringPlace(5, 4).first));
        CHECK(left[3].y == doctest::Approx(ringPlace(5, 4).second));
    }
    module->handleMoved(scene, 4, -2.0, 0.5);
    corners = module->handles(scene);
    CHECK(corners[4].x == -2.0);
    CHECK(corners[3].x == doctest::Approx(ringPlace(5, 3).first));
    CHECK(corners[3].y == doctest::Approx(ringPlace(5, 3).second));

    // A right-click takes a corner away, and the rest keep their places and their order; but
    // never the third from last.
    REQUIRE(module->handleRemoved(scene, 0));
    module->tidy(scene);
    corners = module->handles(scene);
    REQUIRE(corners.size() == 4);
    CHECK(scene.param("corners", 0.0) == 4.0);
    CHECK(corners[0].x == doctest::Approx(0.3));
    CHECK(corners[0].y == doctest::Approx(1.7));
    CHECK(corners[2].x == doctest::Approx(ringPlace(5, 3).first));
    CHECK(corners[3].x == -2.0);
    REQUIRE(module->handleRemoved(scene, 2));
    module->tidy(scene);
    corners = module->handles(scene);
    REQUIRE(corners.size() == 3);
    CHECK(corners[2].x == -2.0);
    const uc::Scene three = scene;
    CHECK_FALSE(module->handleRemoved(scene, 1));
    CHECK_FALSE(module->handleRemoved(scene, 5));
    CHECK(scene.params == three.params);

    // "Back in a ring": the triangle it opened with, the very same picture.
    module->pressed(scene, "ring");
    module->tidy(scene);
    CHECK(scene.param("placed", 9.0) == 0.0);
    CHECK(module->samePicture(opening, scene));
    corners = module->handles(scene);
    CHECK(corners[1].x == doctest::Approx(ringPlace(3, 1).first));
    // A corner taken away from a ring: the others stay where the ring had them.
    uc::Scene square = opening;
    square.params["corners"] = 4.0;
    module->tidy(square);
    REQUIRE(module->handleRemoved(square, 3));
    module->tidy(square);
    corners = module->handles(square);
    REQUIRE(corners.size() == 3);
    for (int k = 0; k < 3; ++k) CHECK(corners[static_cast<size_t>(k)].x == doctest::Approx(ringPlace(4, k).first));

    // A corner the slider adds never lands on one that is there already. (One corner of the
    // triangle moved, then seven corners: the ring of seven has a place just where the
    // triangle's second corner still stands.)
    for (const int many : {4, 5, 6, 7, 8, 9, 10}) {
        CAPTURE(many);
        uc::Scene more = opening;
        module->handleMoved(more, 0, 0.2, 0.1);
        more.params["corners"] = many;
        module->tidy(more);
        const std::vector<uc::Handle> all = module->handles(more);
        REQUIRE(all.size() == static_cast<size_t>(many));
        for (size_t a = 0; a < all.size(); ++a)
            for (size_t b = a + 1; b < all.size(); ++b) CHECK(std::hypot(all[a].x - all[b].x, all[a].y - all[b].y) > 0.1);
    }

    // A scene written by hand that says its corners were put by hand, and says where only two
    // of them were: the rest stand in the ring, not all at the middle.
    uc::Scene written;
    written.module = opening.module;
    written.view = opening.view;
    written.params = {{"corners", 4.0}, {"placed", 1.0}, {"k0x", 2.0}, {"k0y", 2.0}, {"k1x", -2.0}, {"k1y", 1.0}};
    module->tidy(written);
    corners = module->handles(written);
    REQUIRE(corners.size() == 4);
    CHECK(corners[0].x == 2.0);
    CHECK(corners[1].x == -2.0);
    CHECK(corners[2].x == doctest::Approx(ringPlace(4, 2).first));
    CHECK(corners[2].y == doctest::Approx(ringPlace(4, 2).second));
    CHECK(corners[3].x == doctest::Approx(ringPlace(4, 3).first));
    CHECK(corners[3].y == doctest::Approx(ringPlace(4, 3).second));
    written.params = {{"corners", 3.0}, {"placed", 1.0}, {"placedCount", 3.0}};
    module->tidy(written);
    corners = module->handles(written);
    REQUIRE(corners.size() == 3);
    for (int k = 0; k < 3; ++k) CHECK(corners[static_cast<size_t>(k)].x == doctest::Approx(ringPlace(3, k).first));

    // Corners all level with each other make a picture with no height, which cannot be made
    // one's own: the panel says so.
    uc::Scene level = opening;
    for (int k = 0; k < 3; ++k) module->handleMoved(level, k, -1.0 + k, 100.0);
    module->tidy(level);
    const std::vector<std::string> said = module->readout(level).lines;
    REQUIRE_FALSE(said.empty());
    CHECK(said.back().find("some width and some height") != std::string::npos);
    const uc::Scene levelBefore = level;
    module->pressed(level, "own");
    CHECK(level.params == levelBefore.params);

    // The other games have no corners to take hold of (a game of one's own has its frames).
    uc::Scene fern = opening;
    fern.params["game"] = kFern;
    module->tidy(fern);
    CHECK(module->handles(fern).empty());
    const uc::Scene fernBefore = fern;
    module->handleMoved(fern, 0, 1.0, 1.0);
    CHECK_FALSE(module->handleRemoved(fern, 0));
    CHECK(fern.params == fernBefore.params);
}
