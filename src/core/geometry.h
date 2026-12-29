// Small world-space helpers. Headings are radians: 0 faces +Y, counter-clockwise.
#pragma once
#include <cmath>

#include "game.h"

namespace geometry {

constexpr float kPi = 3.14159265f;

inline float distance(const game::Position& a, const game::Position& b) {
    const float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
    return std::sqrt(x * x + y * y + z * z);
}

// Within `metres`, and on the same level: no more than `height` above or below.
inline bool withinOnLevel(const game::Position& a, const game::Position& b, float metres, float height) {
    return std::fabs(a.z - b.z) <= height && distance(a, b) <= metres;
}

// `metres` from `from` in the direction of `to`, at most all the way.
inline game::Position towards(const game::Position& from, const game::Position& to, float metres) {
    const float d = distance(from, to);
    if (d <= metres || d <= 0) return to;
    const float k = metres / d;
    return {from.x + (to.x - from.x) * k, from.y + (to.y - from.y) * k, from.z + (to.z - from.z) * k};
}

// How far to turn from `heading` to face `to`: -pi..pi, positive to the left.
inline float bearing(const game::Position& from, float heading, const game::Position& to) {
    float turn = std::atan2(-(to.x - from.x), to.y - from.y) - heading;
    while (turn > kPi) turn -= 2 * kPi;
    while (turn < -kPi) turn += 2 * kPi;
    return turn;
}

}  // namespace geometry
