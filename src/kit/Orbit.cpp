#include "kit/Orbit.h"

#include <algorithm>
#include <cmath>

namespace uc {

namespace {
const double kPi = 3.14159265358979323846;
double radians(double degrees) {
    return degrees * kPi / 180.0;
}
}  // namespace

View2D tidiedOrbit(const View2D& view) {
    View2D tidy = view;
    if (!(tidy.x == tidy.x)) tidy.x = 0.0;
    if (!(tidy.y == tidy.y)) tidy.y = 0.0;
    tidy.y = std::min(std::max(tidy.y, -kSteepestTilt), kSteepestTilt);
    return tidy;
}

View2D nearestTurn(const View2D& from, const View2D& to) {
    View2D near_ = to;
    near_.x += 360.0 * std::round((from.x - to.x) / 360.0);
    return near_;
}

OrbitLens orbitLens(const View2D& view, const Point3D& target, double aspect, const Crop& crop) {
    const double turn = radians(view.x);
    const double tilt = radians(std::min(std::max(view.y, -kSteepestTilt), kSteepestTilt));
    const double halfAngle = std::tan(radians(kOrbitFieldOfView) * 0.5);
    const double distance = std::max(view.height, 1e-12) * 0.5 / halfAngle;

    // From the target towards the camera.
    const double out[3] = {std::cos(tilt) * std::cos(turn), std::cos(tilt) * std::sin(turn), std::sin(tilt)};
    const double forward[3] = {-out[0], -out[1], -out[2]};
    // right = forward x up(0,0,1), which is never zero because the tilt stops short of upright.
    double right[3] = {forward[1], -forward[0], 0.0};
    const double length = std::sqrt(right[0] * right[0] + right[1] * right[1]);
    right[0] /= length;
    right[1] /= length;
    const double up[3] = {right[1] * forward[2] - right[2] * forward[1], right[2] * forward[0] - right[0] * forward[2],
                          right[0] * forward[1] - right[1] * forward[0]};

    OrbitLens lens{};
    const double eye[3] = {target.x + out[0] * distance, target.y + out[1] * distance, target.z + out[2] * distance};
    for (int i = 0; i < 3; ++i) {
        lens.eye[i] = static_cast<float>(eye[i]);
        lens.right[i] = static_cast<float>(right[i]);
        lens.up[i] = static_cast<float>(up[i]);
        lens.forward[i] = static_cast<float>(forward[i]);
    }
    // The whole picture first: -1 to 1 across and up it. Then the crop: its middle moves to 0 and its
    // half-size becomes 1.
    const double wholeX = 1.0 / (halfAngle * std::max(aspect, 1e-9)), wholeY = 1.0 / halfAngle;
    const double middleX = -1.0 + 2.0 * crop.left + crop.width, middleY = 1.0 - 2.0 * crop.top - crop.height;
    lens.scaleX = static_cast<float>(wholeX / crop.width);
    lens.scaleY = static_cast<float>(wholeY / crop.height);
    lens.offsetX = static_cast<float>(middleX / crop.width);
    lens.offsetY = static_cast<float>(middleY / crop.height);
    lens.nearest = static_cast<float>(distance * 0.01);
    return lens;
}

bool orbitProject(const OrbitLens& lens, const Point3D& point, int width, int height, Point2D& pixel) {
    const double v[3] = {point.x - lens.eye[0], point.y - lens.eye[1], point.z - lens.eye[2]};
    const double x = v[0] * lens.right[0] + v[1] * lens.right[1] + v[2] * lens.right[2];
    const double y = v[0] * lens.up[0] + v[1] * lens.up[1] + v[2] * lens.up[2];
    const double depth = v[0] * lens.forward[0] + v[1] * lens.forward[1] + v[2] * lens.forward[2];
    if (depth <= lens.nearest) return false;
    const double across = (x * lens.scaleX - lens.offsetX * depth) / depth;
    const double upward = (y * lens.scaleY - lens.offsetY * depth) / depth;
    pixel.x = (across * 0.5 + 0.5) * width;
    pixel.y = (0.5 - upward * 0.5) * height;
    return true;
}

}  // namespace uc
