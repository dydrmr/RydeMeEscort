#include "held_up.h"

#include <cmath>

namespace heldup {
namespace {
constexpr float kSameWay = 0.82f;       // cosine of 35 degrees
constexpr float kMaxHeight = 3.0f;      // further up or down is another road
constexpr float kInFront = 3.0f;        // nearer than this it is beside the player: two cars can't be in one place
constexpr float kQueueSpeed = 3.0f;     // a car in front that is faster than this is driving off
constexpr float kStillSpeed = 0.5f;
constexpr float kWitnessAhead = 15.0f;  // further on is past the junction
}  // namespace

const char* name(Why why) { return why == Why::RedLight ? "red light" : why == Why::CarAhead ? "car ahead" : "no"; }

bool stands(float speed, bool& standing) { return standing = speed < (standing ? kGoSpeed : kStopSpeed); }

Why look(const game::Position& at, const game::Position& forward, const std::vector<game::NearCar>& cars, game::Light light) {
    const float length = std::hypot(forward.x, forward.y);
    if (length < 0.01f) return Why::No;
    const float fx = forward.x / length, fy = forward.y / length;
    bool carAhead = false, laneAtRed = false, besideAtRed = false;
    for (const game::NearCar& car : cars) {
        const float dx = car.at.x - at.x, dy = car.at.y - at.y;
        const float ahead = dx * fx + dy * fy, side = std::fabs(dx * fy - dy * fx);
        if (std::fabs(car.at.z - at.z) >= kMaxHeight) continue;
        const bool sameWay = car.forward.x * fx + car.forward.y * fy > kSameWay, ownLane = side < kLane;
        // Going the player's way, or standing in the way however it is turned.
        const bool queued = (sameWay && car.speed < kQueueSpeed) || car.speed < kStillSpeed;
        carAhead = carAhead || (ownLane && queued && ahead > kInFront && ahead < kAhead);
        if (car.atRedLight && sameWay && ahead < kWitnessAhead && ahead > -kWitnesses) {
            laneAtRed = laneAtRed || ownLane;
            besideAtRed = besideAtRed || (!ownLane && side < kNextLanes);
        }
    }
    // The next lanes may have a light of their own (a turn arrow), so they only count when the light can't be read. Who
    // stops at an amber light waits for the red.
    if (light == game::Light::Red || light == game::Light::Amber || laneAtRed || (light == game::Light::Unknown && besideAtRed))
        return Why::RedLight;
    return carAhead ? Why::CarAhead : Why::No;
}

}  // namespace heldup
