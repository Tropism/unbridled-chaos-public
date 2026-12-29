// The orbiting camera: where points of space land in the picture, and in a tile of it.
#include "doctest.h"

#include "kit/Orbit.h"

#include <cmath>
#include <initializer_list>

namespace {
const uc::Point3D kTarget{1.0, -2.0, 3.0};
}

TEST_CASE("orbit: the thing looked at is in the middle of the picture") {
    for (double turn : {0.0, 37.0, 180.0, -95.0, 720.5}) {
        for (double tilt : {0.0, 30.0, -60.0, 89.0}) {
            const uc::OrbitLens lens = uc::orbitLens({turn, tilt, 10.0}, kTarget, 16.0 / 9.0);
            uc::Point2D pixel;
            REQUIRE(uc::orbitProject(lens, kTarget, 1600, 900, pixel));
            CHECK(pixel.x == doctest::Approx(800.0).epsilon(1e-5));
            CHECK(pixel.y == doctest::Approx(450.0).epsilon(1e-5));
        }
    }
}

TEST_CASE("orbit: the view's height is how much is seen at the target, and up is up") {
    // Level with the target: a point 5 above it is at the very top of a view 10 tall, and one 5 below
    // at the bottom, whatever the picture's shape and however far round the camera is.
    for (double turn : {0.0, 123.0}) {
        for (double aspect : {16.0 / 9.0, 0.7}) {
            const int height = 900, width = static_cast<int>(height * aspect);
            const uc::OrbitLens lens = uc::orbitLens({turn, 0.0, 10.0}, kTarget, aspect);
            uc::Point2D top, bottom;
            REQUIRE(uc::orbitProject(lens, {kTarget.x, kTarget.y, kTarget.z + 5.0}, width, height, top));
            REQUIRE(uc::orbitProject(lens, {kTarget.x, kTarget.y, kTarget.z - 5.0}, width, height, bottom));
            CHECK(top.y == doctest::Approx(0.0).epsilon(1e-4).scale(900));
            CHECK(bottom.y == doctest::Approx(900.0).epsilon(1e-4));
            CHECK(top.x == doctest::Approx(width * 0.5).epsilon(1e-4));
        }
    }
    // Half the height shows the same thing twice as large.
    uc::Point2D wide, close;
    REQUIRE(uc::orbitProject(uc::orbitLens({0, 0, 10.0}, kTarget, 1.0), {kTarget.x, kTarget.y, kTarget.z + 1.0}, 800, 800, wide));
    REQUIRE(uc::orbitProject(uc::orbitLens({0, 0, 5.0}, kTarget, 1.0), {kTarget.x, kTarget.y, kTarget.z + 1.0}, 800, 800, close));
    CHECK((400.0 - close.y) == doctest::Approx(2.0 * (400.0 - wide.y)).epsilon(1e-4));
}

TEST_CASE("orbit: turning goes round the upright axis, tilting looks from above") {
    // At turn 0 the camera sits out along +x, so +y is to its right... or its left: pin down which.
    const uc::OrbitLens lens = uc::orbitLens({0.0, 0.0, 10.0}, {0, 0, 0}, 1.0);
    CHECK(lens.eye[0] > 1.0f);
    CHECK(lens.eye[1] == doctest::Approx(0.0f));
    uc::Point2D pixel;
    REQUIRE(uc::orbitProject(lens, {0.0, 1.0, 0.0}, 800, 800, pixel));
    CHECK(pixel.x > 400.0);  // +y is on the right, so a growing turn carries the camera round anticlockwise seen from above
    CHECK(pixel.y == doctest::Approx(400.0));

    // From nearly straight above, a point further along +x (towards where the camera came from) is lower in the picture.
    const uc::OrbitLens above = uc::orbitLens({0.0, 89.0, 10.0}, {0, 0, 0}, 1.0);
    CHECK(above.eye[2] > 10.0f);
    REQUIRE(uc::orbitProject(above, {1.0, 0.0, 0.0}, 800, 800, pixel));
    CHECK(pixel.y > 400.0);

    // Behind the camera: not drawn.
    CHECK_FALSE(uc::orbitProject(lens, {1000.0, 0.0, 0.0}, 800, 800, pixel));
}

TEST_CASE("orbit: a tile shows its own part of the whole picture") {
    const double aspect = 3.0 / 2.0;
    const int width = 1200, height = 800;
    const uc::View2D view{40.0, 25.0, 8.0};
    const uc::OrbitLens whole = uc::orbitLens(view, kTarget, aspect);
    // The picture cut 3 across and 2 down: a point lands in a tile exactly where it lands in the whole,
    // less the tile's corner.
    const uc::Point3D points[] = {{1.5, -1.0, 4.0}, {-2.0, -2.5, 2.0}, {3.0, 0.5, 5.5}, kTarget};
    for (int row = 0; row < 2; ++row) {
        for (int column = 0; column < 3; ++column) {
            uc::Crop crop;
            crop.left = column / 3.0;
            crop.top = row / 2.0;
            crop.width = 1.0 / 3.0;
            crop.height = 0.5;
            const uc::OrbitLens tile = uc::orbitLens(view, kTarget, aspect, crop);
            for (const uc::Point3D& point : points) {
                uc::Point2D inWhole, inTile;
                REQUIRE(uc::orbitProject(whole, point, width, height, inWhole));
                REQUIRE(uc::orbitProject(tile, point, width / 3, height / 2, inTile));
                CHECK(inTile.x == doctest::Approx(inWhole.x - column * 400.0).epsilon(1e-4).scale(400));
                CHECK(inTile.y == doctest::Approx(inWhole.y - row * 400.0).epsilon(1e-4).scale(400));
            }
        }
    }
}

TEST_CASE("orbit: views are kept in reach, and reached the short way round") {
    CHECK(uc::tidiedOrbit({10.0, 120.0, 5.0}).y == uc::kSteepestTilt);
    CHECK(uc::tidiedOrbit({10.0, -120.0, 5.0}).y == -uc::kSteepestTilt);
    CHECK(uc::tidiedOrbit({std::nan(""), std::nan(""), 5.0}).x == 0.0);
    CHECK(uc::tidiedOrbit({725.0, 10.0, 5.0}).x == 725.0);  // however far round: it is where it is

    CHECK(uc::nearestTurn({3630.0, 0, 5}, {30.0, 20.0, 7.0}).x == doctest::Approx(3630.0));
    CHECK(uc::nearestTurn({3630.0, 0, 5}, {30.0, 20.0, 7.0}).y == 20.0);
    CHECK(uc::nearestTurn({10.0, 0, 5}, {350.0, 0, 5}).x == doctest::Approx(-10.0));
    CHECK(uc::nearestTurn({-170.0, 0, 5}, {170.0, 0, 5}).x == doctest::Approx(-190.0));
}
