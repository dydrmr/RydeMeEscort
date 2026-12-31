// The ride score: it decides the stars, what the review is about and the tip (tips.h). A ride starts at 100 points and loses a fixed number for each thing that goes wrong:
// 1. Rough driving, by incident: cornering, braking or speeding up held over 0.5 g for 0.4 s (a shorter twitch is free),
//    priced by the strongest level held for 0.2 s: 2 / 4 / 7 points from 0.5 / 0.7 / 0.9 g. A landing or a dip needs
//    only 0.1 s, from 0.6 / 1.0 / 1.5 g away from 1 g. It ends after 1 s of calm; one that goes on is charged again
//    every 3 s. Smooth driving (over 5 mph) earns 1 point back every 4 s. At most 35 points.
// 2. Crashes: collision readings within 1 s of each other are one crash, priced by the strongest: under 500 free, then
//    5 / 18 / 32 / 55 points from 500 / 5,000 / 20,000 / 50,000 (readings in game: scrapes 76-200, bumps 1,000-5,000, a
//    wall at 60 mph about 55,000). Never earned back; at most 70. Hit while stopped: free. Rough driving charged in the
//    second before a crash is given back, and the g-forces of the 1.5 s after it don't count.
// 3. The rest of the ride (Parts): late, the wait at the pickup, the drop-off's distance, the car's condition.
#pragma once
#include <cstdint>
#include <string>

namespace ridescore {

constexpr float kLimit = 0.5f, kHard = 0.7f, kViolent = 0.9f;              // g, sideways and forward/back together
constexpr float kBumpLimit = 0.6f, kBumpHard = 1.0f, kBumpViolent = 1.5f;  // g away from 1 g, vertical
constexpr float kIncidentPoints[3] = {2, 4, 7};
constexpr float kDrivingMost = 35, kCrashMost = 70;
constexpr float kLateMost = 25, kCarMost = 20, kWaitMost = 15, kDropOffMost = 10;
constexpr float kLuggagePoints = 100;
constexpr float kEarnedPerSecond = 0.25f;

struct Score {
    bool started = false, riding = false;
    float driving = 0, crashes = 0;  // points off now
    float earned = 0;                // points of rough driving earned back so far
    int incidents[3] = {0, 0, 0};    // charged: firm, hard, violent
    int hits[5] = {0, 0, 0, 0, 0};   // scrapes, bumps, crashes, bad crashes, wrecks (finished ones)
    int excused = 0;                 // hit while stopped
    int felt[2] = {0, 0};            // times the passengers felt a bump (a landing or a dip, or a light hit) and a crash
    std::string last = "-";          // the last loss: "Hard braking -4"
    std::uint64_t lastAt = 0;        // and when (0: none yet)
};

void setSensitivity(float driving, float collision);  // the ini's DrivingSensitivity and CollisionSensitivity: x the points
// STRICTNESS: x the points off for rough driving and crashes on this ryde (premium Ryders). The rest: Parts::stricter.
void start(float strictness = 1);
void stop();
// One g-force sample at NOW (ms), SPEED in m/s.
void sample(std::uint64_t now, float x, float y, float z, float speed);
// A frame's collision intensity (0: none). Call it every frame.
void collision(std::uint64_t now, float intensity);
const Score& score();
int worstHit();  // crashKind of the hardest finished crash that wasn't excused (0: none, or only scrapes)

int crashKind(float intensity);     // 0 scrape .. 4 wreck
float crashPoints(float intensity);  // before the sensitivity

struct Parts {  // points off
    float driving = 0, crashes = 0, late = 0, car = 0, wait = 0, dropOff = 0;
    float luggage = 0;               // driven off with their suitcase: kLuggagePoints, nothing left
    float total() const;             // 0..100, what is left
    Parts stricter(float x) const;   // late, car, wait and drop-off x X, each at most what it can cost
    Parts rounded() const;           // whole points: what is shown adds up to the score the stars come from
};
float late(std::uint64_t rideMs, std::uint64_t etaMs);  // none up to the ETA, all of it at twice the ETA
float wait(std::uint64_t waitMs);                       // none up to 3 minutes, all of it at 10
float dropOff(float metres);                            // none within 10 m, all of it at 75
float car(float condition);                             // tips::carCondition's 0..1
int stars(float total);                                 // 85 / 70 / 50 / 30

}  // namespace ridescore
