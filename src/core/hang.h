// Fixing a suitcase to a Ryder's hand ourselves, for those the game has no way of carrying: where it should hang, seen from
// the hand's own axes. Only maths; the measuring is in game_vicehook.cpp.
#pragma once
#include <algorithm>
#include <cmath>

namespace hang {

struct V {
    float x = 0, y = 0, z = 0;
};
inline V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V operator-(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V operator*(V a, float k) { return {a.x * k, a.y * k, a.z * k}; }
inline float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V unit(V a) {
    const float n = std::sqrt(dot(a, a));
    return n > 1e-5f ? a * (1 / n) : V{};
}
inline V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

// How a thing is turned: where its own x, y and z axes point.
struct Turn {
    V x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1};
};
inline V apply(const Turn& t, V a) { return t.x * a.x + t.y * a.y + t.z * a.z; }
inline V seenFrom(const Turn& t, V a) { return {dot(t.x, a), dot(t.y, a), dot(t.z, a)}; }
inline Turn seenFrom(const Turn& t, const Turn& a) { return {seenFrom(t, a.x), seenFrom(t, a.y), seenFrom(t, a.z)}; }
inline Turn straightened(const Turn& t) {  // axes at right angles again, after averaging
    const V x = unit(t.x), z = unit(cross(x, t.y));
    return {x, cross(z, x), z};
}

// The angles ATTACH_ENTITY_TO_ENTITY takes (tried in game): radians, turned about z, then x, then y.
inline V angles(const Turn& t) {
    return {std::asin(std::clamp(t.y.z, -1.0f, 1.0f)), std::atan2(-t.x.z, t.z.z), std::atan2(-t.y.x, t.y.y)};
}
inline Turn turned(V a) {  // the other way round
    const float cx = std::cos(a.x), sx = std::sin(a.x), cy = std::cos(a.y), sy = std::sin(a.y), cz = std::cos(a.z), sz = std::sin(a.z);
    return {{cz * cy - sz * sx * sy, sz * cy + cz * sx * sy, -cx * sy}, {-sz * cx, cz * cx, sx}, {cz * sy + sz * sx * cy, sz * sy - cz * sx * cy, cx * cy}};
}

// In the left hand of someone who looks along AHEAD: upright, its long side along the way they look, turned half round, the
// middle of its top DROP below the hand and OUT away from the body (metres). LOW and HIGH: the box the thing fits in.
inline void inLeftHand(V low, V high, V ahead, float drop, float out, Turn& turn, V& fromHand) {
    const V up{0, 0, 1}, forward = unit({ahead.x, ahead.y, 0}), right = cross(forward, up);
    const bool longX = high.x - low.x > high.y - low.y;
    turn = longX ? Turn{forward * -1, right, up} : Turn{right * -1, forward * -1, up};
    const V top = apply(turn, {(low.x + high.x) / 2, (low.y + high.y) / 2, high.z});
    fromHand = right * -out - up * drop - top;
}

}  // namespace hang
