#include "trunk.h"

#include <cstdint>
#include <string>

#include "game.h"

namespace trunk {
namespace {

constexpr float kOpen = 0.6f, kShut = 0.1f;                  // of the way open: enough to load; as good as shut
constexpr std::uint64_t kOpenMs = 2000, kShutMs = 1500;      // then it goes on as if it had opened or shut
enum class Lid { Shut, Opening, Open, Shutting } lid = Lid::Shut;
std::uint64_t since = 0;

void turn(Lid to) {
    lid = to;
    since = game::milliseconds();
}
float openness() {
    game::Trunk t;
    return game::trunk(t) ? t.open : -1;
}

}  // namespace

bool open() {
    if (lid == Lid::Shut || lid == Lid::Shutting) {
        game::moveTrunk(true);
        turn(Lid::Opening);
    }
    if (lid == Lid::Opening) {
        const std::uint64_t waited = game::milliseconds() - since;
        const float now = openness();
        if (now < kOpen && waited < kOpenMs) return false;
        game::log("trunk: open " + std::to_string(static_cast<int>(now * 100)) + "% after " + std::to_string(waited) + " ms");
        turn(Lid::Open);
    }
    return true;
}

bool shut() {
    if (lid == Lid::Opening || lid == Lid::Open) {
        game::moveTrunk(false);
        turn(Lid::Shutting);
    }
    if (lid == Lid::Shutting) {
        const std::uint64_t waited = game::milliseconds() - since;
        const float now = openness();
        if (now > kShut && waited < kShutMs) return false;
        game::log("trunk: shut to " + std::to_string(static_cast<int>(now * 100)) + "% after " + std::to_string(waited) + " ms");
        turn(Lid::Shut);
    }
    return true;
}

void letGo() {
    if (lid == Lid::Opening || lid == Lid::Open) game::moveTrunk(false);
    turn(Lid::Shut);
}

}  // namespace trunk
