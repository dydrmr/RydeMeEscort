#include "markers.h"

#include <cmath>

namespace markers {
namespace {

struct Slot {
    bool wanted = false, made = false;
    int failures = 0;
    float scale = 1;
    game::Position at{};
    game::MarkerHandle handle;
};

Slot slots[kSlots];
bool allowed = true;

void remove(Slot& s) {
    if (s.made) game::removeMarker(s.handle);
    s.made = false;
}

}  // namespace

void enable(bool on) {
    allowed = on;
    for (auto& s : slots) {
        remove(s);
        s = Slot{};
    }
}

void begin() {
    for (auto& s : slots) s.wanted = false;
}

void show(int slot, const game::Position& above, float scale) {
    if (slot < 0 || slot >= kSlots) return;
    slots[slot].wanted = true;
    slots[slot].at = above;
    slots[slot].scale = scale;
}

void end() {
    const float t = static_cast<float>(game::milliseconds() % 1000000) / 1000;
    for (auto& s : slots) {
        if (!s.wanted || !allowed) {
            remove(s);
            continue;
        }
        const float bob = 0.15f * s.scale * std::sin(t * 3);
        const game::Position at{s.at.x, s.at.y, s.at.z + bob};
        const float yaw = t * 1.5f;  // turns slowly, so every side gets seen
        if (s.made) {
            if (!game::moveMarker(s.handle, at, yaw, s.scale)) s.made = false;
        } else if (s.failures < 3) {
            if (game::createMarker(at, yaw, s.scale, s.handle)) s.made = true;
            else if (++s.failures == 3) game::log("the game would not make a marker: none are shown");
        }
    }
}

}  // namespace markers
