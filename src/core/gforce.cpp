#include "gforce.h"

#include <cmath>
#include <deque>

#include "game.h"
#include "ridescore.h"

namespace gforce {
namespace {

constexpr float kG = 9.80665f;

struct Bands {
    float limit, hard, violent;
};
constexpr Bands kBands[3] = {
    {ridescore::kLimit, ridescore::kHard, ridescore::kViolent},              // X lateral
    {ridescore::kLimit, ridescore::kHard, ridescore::kViolent},              // Y longitudinal
    {ridescore::kBumpLimit, ridescore::kBumpHard, ridescore::kBumpViolent},  // Z vertical, from 1 g
};

std::vector<float> g_history[3];
bool g_have = false, g_recording = false;
std::uint64_t g_samples = 0;
game::Position g_lastVelocity{};
std::uint64_t g_lastAt = 0;
float g_smooth[3] = {0, 0, 1};

void push(Axis a, float v) {
    auto& h = g_history[a];
    if (h.size() >= static_cast<std::size_t>(kSamples)) h.erase(h.begin());
    h.push_back(v);
}

}  // namespace

void reset() {
    for (auto& h : g_history) h.clear();
    g_have = false;
    g_smooth[0] = g_smooth[1] = 0;
    g_smooth[2] = 1;
}

bool recording() { return g_recording; }
std::uint64_t samples() { return g_samples; }
float speed() {
    const game::Position& v = g_lastVelocity;
    return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
}
const std::vector<float>& history(Axis axis) { return g_history[axis]; }

void update() {
    const std::uint64_t now = game::milliseconds();
    if (g_have && now - g_lastAt < kSampleMs) return;
    game::Motion m;
    g_recording = game::vehicleMotion(m);
    if (!g_recording) {
        g_have = false;  // the history stays, frozen, until the next car
        return;
    }
    const float dt = static_cast<float>(now - g_lastAt) / 1000.0f;
    if (!g_have || dt > 0.5f) {  // the first sample, or after a pause: nothing to difference yet
        g_have = true;
        g_lastVelocity = m.velocity;
        g_lastAt = now;
        return;
    }
    // The car's acceleration in the world, plus gravity's pull (what a passenger feels: 1 g up at rest).
    const float ax = (m.velocity.x - g_lastVelocity.x) / dt, ay = (m.velocity.y - g_lastVelocity.y) / dt;
    const float az = (m.velocity.z - g_lastVelocity.z) / dt + kG;
    g_lastVelocity = m.velocity;
    g_lastAt = now;
    // The car's axes: forward as the game gives it, right level with the ground, up square to both.
    float fx = m.forward.x, fy = m.forward.y, fz = m.forward.z;
    const float fl = std::sqrt(fx * fx + fy * fy + fz * fz);
    if (fl < 0.01f) return;
    fx /= fl, fy /= fl, fz /= fl;
    float rx = fy, ry = -fx;  // forward x world up
    const float rl = std::sqrt(rx * rx + ry * ry);
    if (rl < 0.01f) return;  // pointing straight up or down
    rx /= rl, ry /= rl;
    const float ux = ry * fz, uy = -rx * fz, uz = rx * fy - ry * fx;  // right x forward
    const float raw[3] = {(ax * rx + ay * ry) / kG, (ax * fx + ay * fy + az * fz) / kG, (ax * ux + ay * uy + az * uz) / kG};
    for (int a = 0; a < 3; a++) {
        g_smooth[a] += (raw[a] - g_smooth[a]) * 0.5f;  // half of each step: takes the edge off the physics' jitter
        push(static_cast<Axis>(a), g_smooth[a]);
    }
    g_samples++;
}

float severity(Axis axis, float g) {
    const Bands& b = kBands[axis];
    const float v = std::fabs(axis == Z ? g - 1 : g);
    if (v <= b.limit) return 0;
    if (v <= b.hard) return (v - b.limit) / (b.hard - b.limit);
    if (v <= b.violent) return 1 + (v - b.hard) / (b.violent - b.hard);
    return 2;
}

std::uint32_t colour(float severity) {
    struct Rgb {
        float r, g, b;
    };
    constexpr Rgb green{0x34, 0xC7, 0x59}, yellow{0xFF, 0xD6, 0x0A}, red{0xFF, 0x3B, 0x30};
    const float t = severity < 0 ? 0 : severity > 2 ? 2 : severity;
    const Rgb& a = t <= 1 ? green : yellow;
    const Rgb& b = t <= 1 ? yellow : red;
    const float f = t <= 1 ? t : t - 1;
    const auto mix = [&](float x, float y) { return static_cast<std::uint32_t>(std::lround(x + (y - x) * f)); };
    return mix(a.r, b.r) << 24 | mix(a.g, b.g) << 16 | mix(a.b, b.b) << 8 | 0xFFu;
}

}  // namespace gforce
