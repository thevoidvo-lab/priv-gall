#include "camera.hpp"
#include "notes.hpp"
#include <cmath>

namespace sl {

std::optional<Camera> makeCamera(Vec eye, Vec forward) {
    if (!validVec(eye) || !validVec(forward) || dot3(forward, forward) < 1e-10) return {};
    Camera c{};
    c.eye = eye;
    c.forward = normalized(forward);
    Vec u{0, 1, 0};
    if (std::abs(dot3(c.forward, u)) > 0.999) u = {0, 0, 1};
    c.right = normalized(cross(c.forward, u));
    c.up = normalized(cross(c.right, c.forward));
    return c;
}

Vec rotationDirection(double pitch, double yaw) {
    constexpr double rad = 3.14159265358979323846 / 180;
    pitch *= rad;
    yaw *= rad;
    return {-std::sin(yaw) * std::cos(pitch), -std::sin(pitch), std::cos(yaw) * std::cos(pitch)};
}

Basis orientation(double yaw, double pitch) {
    constexpr double rad = 3.14159265358979323846 / 180;
    yaw *= rad;
    pitch *= rad;
    Vec forward = {-std::sin(yaw) * std::cos(pitch), -std::sin(pitch), std::cos(yaw) * std::cos(pitch)};
    Vec up = {0, 1, 0};
    if (std::abs(dot3(forward, up)) > 0.999) up = {0, 0, 1};
    Vec right = normalized(cross(forward, up));
    up = normalized(cross(right, forward));
    return {right, up, forward};
}

bool validVec(Vec a) {
    return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z);
}

double distance(Vec a, Vec b) {
    Vec d = a - b;
    return std::sqrt(dot3(d, d));
}

Vec lerp(Vec a, Vec b, double t) {
    return a + (b - a) * t;
}

Vec slerp(Vec a, Vec b, double t) {
    // Spherical linear interpolation for directions
    double dot = dot3(a, b);
    dot = std::clamp(dot, -1.0, 1.0);
    double theta = std::acos(dot) * t;
    Vec rel = normalized(b - a * dot);
    return a * std::cos(theta) + rel * std::sin(theta);
}

} // namespace sl