#pragma once
#include "kit/View.h"

namespace uc {

// A point of space.
struct Point3D {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

// The part of a whole picture that one frame draws, as fractions of the whole: all of it unless the
// picture is being made in tiles (a poster). `top` is measured down from the top edge.
struct Crop {
    double left = 0.0;
    double top = 0.0;
    double width = 1.0;
    double height = 1.0;
};

// For a module whose picture is a thing in space that the view circles (Module::viewKind is Orbit), the
// three numbers of a View2D mean:
//   x       how far round the camera has gone, in degrees, about the upright (z) axis
//   y       how far up it has tilted, in degrees: 0 level with the thing, 90 straight above
//   height  how tall the region seen at the thing's middle is, as ever (so smaller is closer)
// That keeps everything that works on views (gliding, Backspace, bookmarks, posters) working unchanged.
constexpr double kSteepestTilt = 89.0;  // short of straight up or down, where "which way is up" has no answer
// The angle the picture's height takes up at the camera, in degrees.
constexpr double kOrbitFieldOfView = 35.0;

// A view with its tilt kept within reach (and anything that is not a number made 0).
View2D tidiedOrbit(const View2D& view);
// `to`, with its turn changed by whole circles to the one nearest `from`'s: the same view, reached the
// short way round however many times the camera has already been round.
View2D nearestTurn(const View2D& from, const View2D& to);

// Everything a shader (or a test) needs to put a point of space on the picture.
struct OrbitLens {
    float eye[3];      // where the camera is
    float right[3];    // the picture's left-to-right direction, in space
    float up[3];       // its bottom-to-top direction
    float forward[3];  // the way the camera looks
    // A point at (x, y, depth) in the camera's own right/up/forward lands at
    //   (x * scaleX - offsetX * depth, y * scaleY - offsetY * depth) / depth
    // in the frame, where -1 to 1 runs from its left edge to its right and from its bottom to its top.
    float scaleX, scaleY;
    float offsetX, offsetY;
    float nearest;  // nothing closer than this is drawn
};

// The lens for a view circling `target`, for a frame that shows `crop` of a picture whose whole shape is
// `aspect` (width over height).
OrbitLens orbitLens(const View2D& view, const Point3D& target, double aspect, const Crop& crop = {});

// Where a point lands in a frame of this many pixels (x right, y down). False if it is behind the camera.
bool orbitProject(const OrbitLens& lens, const Point3D& point, int width, int height, Point2D& pixel);

}  // namespace uc
