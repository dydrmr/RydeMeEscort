#include "ridescore.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>

#include "game.h"

namespace ridescore {
namespace {

constexpr std::uint64_t kHoldMs = 400, kLevelMs = 200, kBumpMs = 100, kCalmMs = 1000, kAgainMs = 3000;
constexpr std::uint64_t kMergeMs = 1000, kBeforeMs = 1000, kAfterMs = 1500;
constexpr float kMoving = 2.2352f;  // 5 mph, in m/s
constexpr float kFreeReading = 500;

struct Sample {
    std::uint64_t at;
    float x, y, bump, speed;
    float level() const { return std::hypot(x, y); }
};
struct Charge {
    std::uint64_t at;
    float points;
    int kind;
    int upgraded;  // the kind it replaced (-1: none)
};

Score g_score;
float g_driving = 1, g_collision = 1;
float g_strictness = 1;  // this ryde's
std::deque<Sample> g_recent;  // the last second
std::deque<Charge> g_charges;
std::uint64_t g_lastAt = 0, g_blankUntil = 0;

struct Incident {
    bool on = false;
    std::uint64_t chargedFrom = 0, roughAt = 0;
    int kind = -1;  // charged in this 3 s stretch
    bool bump = false;  // for a bump, too
} g_incident;

struct Crash {
    bool on = false, excused = false;
    std::uint64_t firstAt = 0, lastAt = 0;
    float strongest = 0, charged = 0;
    int readings = 0;
    int felt = 0;  // 1: as a bump, 2: as a crash
} g_crash;

int grade(float v, float a, float b, float c) { return v < a ? -1 : v < b ? 0 : v < c ? 1 : 2; }

// The lowest of F over the last MS of samples: the level held that long. 0 when there aren't that many yet.
template <typename F>
float held(std::uint64_t ms, F f) {
    if (g_recent.empty() || g_recent.back().at - g_recent.front().at + 50 < ms) return 0;
    const std::uint64_t now = g_recent.back().at;
    float low = 1e9f;
    for (const Sample& s : g_recent)
        if (now - s.at < ms) low = std::min(low, f(s));
    return low;
}

void crashOver() {
    if (!g_crash.on) return;
    g_crash.on = false;
    const int kind = crashKind(g_crash.strongest);
    if (g_crash.excused) g_score.excused++;
    else g_score.hits[kind]++;
    if (kind == 0) return;  // scrapes: only counted
    static const char* const kNames[] = {"scrape", "bump", "crash", "bad crash", "wreck"};
    char text[160];
    std::snprintf(text, sizeof text, "score: %s%s, strongest reading %.0f of %d over %.1f s: -%.1f", kNames[kind],
                  g_crash.excused ? " while stopped (free)" : "", g_crash.strongest, g_crash.readings,
                  static_cast<float>(g_crash.lastAt - g_crash.firstAt) / 1000, g_crash.charged);
    game::log(text);
}

void charge(std::uint64_t now, int kind, float level, bool bump) {
    const int before = g_incident.kind;
    const float cost = (kIncidentPoints[kind] - (before >= 0 ? kIncidentPoints[before] : 0)) * g_driving * g_strictness;
    const float was = g_score.driving;
    g_score.driving = std::min(kDrivingMost, was + cost);
    g_charges.push_back({now, g_score.driving - was, kind, before});
    if (before >= 0) g_score.incidents[before]--;
    g_score.incidents[kind]++;
    g_incident.kind = kind;
    if (bump && !g_incident.bump) g_incident.bump = true, g_score.felt[0]++;  // (one that gets worse is still the same bump)
    const Sample& s = g_recent.back();
    static const char* const kHow[] = {"Firm", "Hard", "Violent"};
    const char* what = bump ? "bump or landing" : std::fabs(s.x) > std::fabs(s.y) ? "cornering" : s.y < 0 ? "braking" : "acceleration";
    char text[120];
    std::snprintf(text, sizeof text, "%s %s -%.0f", kHow[kind], what, kIncidentPoints[kind] * g_driving * g_strictness);
    g_score.last = text;
    g_score.lastAt = now;
    std::snprintf(text, sizeof text, "score: %s %s, %.2f g held at %.0f mph: -%.1f", kHow[kind], what, level,
                  s.speed * 2.23694f, cost);
    game::log(text);
}

// A crash: the driving charged in the second before it (braking for it, and the jolt) is given back.
void forgive(std::uint64_t now) {
    for (const Charge& c : g_charges) {
        if (now - c.at > kBeforeMs) continue;
        g_score.driving = std::max(0.0f, g_score.driving - c.points);
        g_score.incidents[c.kind]--;
        if (c.upgraded >= 0) g_score.incidents[c.upgraded]++;
    }
    g_charges.clear();
    g_incident = {};
    g_blankUntil = now + kAfterMs;
}

float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

}  // namespace

void setSensitivity(float driving, float collision) {
    g_driving = std::clamp(driving, 0.0f, 3.0f);
    g_collision = std::clamp(collision, 0.0f, 3.0f);
}

void start(float strictness) {
    g_strictness = strictness;
    g_score = Score{};
    g_score.started = g_score.riding = true;
    g_recent.clear();
    g_charges.clear();
    g_lastAt = g_blankUntil = 0;
    g_incident = {};
    g_crash = {};
}

void stop() {
    if (!g_score.riding) return;
    crashOver();
    g_score.riding = false;
}

const Score& score() { return g_score; }

int worstHit() {
    for (int kind = 4; kind > 0; kind--)
        if (g_score.hits[kind] > 0) return kind;
    return 0;
}

int crashKind(float i) { return i < kFreeReading ? 0 : i < 5000 ? 1 : i < 20000 ? 2 : i < 50000 ? 3 : 4; }
float crashPoints(float i) {
    static const float kPoints[] = {0, 5, 18, 32, 55};
    return kPoints[crashKind(i)];
}

void sample(std::uint64_t now, float x, float y, float z, float speed) {
    if (!g_score.riding) return;
    const std::uint64_t gap = g_lastAt ? now - g_lastAt : 50;
    g_lastAt = now;
    if (gap > 500) {  // after a pause: nothing held across it
        g_recent.clear();
        g_incident = {};
    }
    const bool blank = now < g_blankUntil;
    g_recent.push_back(blank ? Sample{now, 0, 0, 0, speed} : Sample{now, x, y, std::fabs(z - 1), speed});
    while (now - g_recent.front().at > 1000) g_recent.pop_front();
    while (!g_charges.empty() && now - g_charges.front().at > kBeforeMs) g_charges.pop_front();
    if (blank) return;
    const auto level = [](const Sample& s) { return s.level(); };
    const auto bump = [](const Sample& s) { return s.bump; };
    const Sample& s = g_recent.back();
    const bool rough = s.level() >= kLimit || s.bump >= kBumpLimit;
    const float g = held(kLevelMs, level), b = held(kBumpMs, bump);
    const int byBump = grade(b, kBumpLimit, kBumpHard, kBumpViolent);
    Incident& in = g_incident;
    if (!in.on && (held(kHoldMs, level) >= kLimit || byBump >= 0)) {
        in = {};
        in.on = true;
        in.chargedFrom = now;
    }
    if (in.on) {
        if (now - in.chargedFrom >= kAgainMs) {
            in.chargedFrom = now;
            in.kind = -1;
            in.bump = false;
        }
        const int byLevel = grade(g, kLimit, kHard, kViolent);
        const int kind = std::max(byLevel, byBump);
        if (kind > in.kind) charge(now, kind, byBump > byLevel ? b : g, byBump > byLevel);
        if (rough) in.roughAt = now;
        else if (now - in.roughAt >= kCalmMs) in.on = false;
    } else if (!rough && speed >= kMoving) {
        const float back = std::min(g_score.driving, kEarnedPerSecond * static_cast<float>(std::min<std::uint64_t>(gap, 100)) / 1000);
        g_score.driving -= back;
        g_score.earned += back;
    }
}

void collision(std::uint64_t now, float intensity) {
    if (!g_score.riding) return;
    if (g_crash.on && now - g_crash.lastAt > kMergeMs) crashOver();
    if (!(intensity > 0)) return;
    if (!g_crash.on) {
        g_crash = {};
        g_crash.on = true;
        g_crash.firstAt = now;
        // Stopped just before the hit? The newest samples may already hold the shove, so look 0.2 s back.
        bool known = false, moving = false;
        for (const Sample& s : g_recent)
            if (now - s.at >= 200) known = true, moving = moving || s.speed >= kMoving;
        g_crash.excused = known && !moving;
    }
    g_crash.lastAt = now;
    g_crash.readings++;
    g_crash.strongest = std::max(g_crash.strongest, intensity);
    if (intensity >= kFreeReading) forgive(now);
    const int felt = g_crash.excused ? 0 : std::min(crashKind(g_crash.strongest), 2);
    if (felt > g_crash.felt) g_crash.felt = felt, g_score.felt[felt - 1]++;
    const float cost = g_crash.excused ? 0 : crashPoints(g_crash.strongest) * g_collision * g_strictness;
    if (cost > g_crash.charged) {
        g_score.crashes = std::min(kCrashMost, g_score.crashes + cost - g_crash.charged);
        g_crash.charged = cost;
        static const char* const kNames[] = {"Scrape", "Bump", "Crash", "Bad crash", "Wreck"};
        char text[48];
        std::snprintf(text, sizeof text, "%s -%.0f", kNames[crashKind(g_crash.strongest)], cost);
        g_score.last = text;
        g_score.lastAt = now;
    }
}

float Parts::total() const { return std::max(0.0f, 100 - driving - crashes - late - car - wait - dropOff - luggage); }

Parts Parts::stricter(float x) const {
    return {driving, crashes, std::min(kLateMost, late * x), std::min(kCarMost, car * x), std::min(kWaitMost, wait * x),
            std::min(kDropOffMost, dropOff * x), luggage};
}

Parts Parts::rounded() const {
    return {std::round(driving), std::round(crashes), std::round(late), std::round(car), std::round(wait), std::round(dropOff), luggage};
}

float late(std::uint64_t rideMs, std::uint64_t etaMs) {
    if (etaMs == 0 || rideMs <= etaMs) return 0;
    return kLateMost * clamp01(static_cast<float>(rideMs - etaMs) / static_cast<float>(etaMs));
}
float wait(std::uint64_t waitMs) { return kWaitMost * clamp01((static_cast<float>(waitMs) / 1000 - 180) / 420); }
float dropOff(float metres) { return kDropOffMost * clamp01((metres - 10) / 65); }
float car(float condition) { return kCarMost * (1 - clamp01(condition)); }
int stars(float t) { return t >= 85 ? 5 : t >= 70 ? 4 : t >= 50 ? 3 : t >= 30 ? 2 : 1; }

}  // namespace ridescore
