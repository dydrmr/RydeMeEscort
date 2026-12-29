#include "departures.h"

#include <cmath>
#include <cstdint>

#include "geometry.h"
#include "random.h"

namespace departures {
namespace {

constexpr float kArrived = 1.5f, kSeatReach = 3;
constexpr std::uint64_t kWalkLimit = 60000, kSeatCheck = 4000, kWalkAwayLimit = 25000;

struct Walker {
    game::PedHandle ped;
    game::Position spot;
    std::uint64_t since;
    std::uint64_t stay = 20000;  // at the spot before being let go
    std::uint64_t limit = kWalkLimit;  // walking, at most
    bool arrived = false, seeking = false;
    bool cancelled = false;  // only walks away
};
using Party = std::vector<Walker>;
std::vector<Party> parties;

// The first stays the leader, so a party that arrived together leaves together.
void release(const Party& party) {
    if (party.empty()) return;
    for (std::size_t i = 1; i < party.size(); i++) game::releaseFollower(party[i].ped, party[0].ped);
    game::releasePed(party[0].ped);
}

// True once this one has arrived and waited.
bool finished(Walker& w, const game::PedStatus& s) {
    const std::uint64_t t = game::milliseconds();
    if (!w.arrived) {
        const float dx = s.position.x - w.spot.x, dy = s.position.y - w.spot.y;
        if (std::sqrt(dx * dx + dy * dy) > kArrived && t - w.since < w.limit) return false;
        w.arrived = true;
        w.since = t;
        if (w.stay == 0) return true;
        w.seeking = rnd::between(1, 5) == 1;  // one in five looks for somewhere to sit
        if (w.seeking) game::useSeat(w.ped, w.spot, kSeatReach, static_cast<int>(w.stay));
        else game::standStill(w.ped, static_cast<int>(w.stay) + 2000);
        return false;
    }
    if (w.seeking && t - w.since >= kSeatCheck) {
        w.seeking = false;
        if (!game::usingSeat(w.ped)) game::standStill(w.ped, static_cast<int>(w.stay));
    }
    return t - w.since >= w.stay;
}

}  // namespace

void add(const std::vector<game::PedHandle>& peds, const game::Position* spot, float spotHeading, std::uint64_t stay) {
    Party party;
    // Side by side around the spot, all within 2 m of it.
    const float offsets[] = {0, 0.9f, -0.9f};
    for (std::size_t i = 0; i < peds.size(); i++) {
        game::Position to = spot ? *spot : game::Position{};
        to.x += offsets[i % 3] * std::cos(spotHeading);
        to.y += offsets[i % 3] * std::sin(spotHeading);
        party.push_back({peds[i], to, game::milliseconds(), stay});
        if (spot) game::walkTo(peds[i], to);
    }
    if (spot) parties.push_back(party);
    else release(party);
}

void walkAway(const game::PedHandle& ped, const game::Position& from, float distance) {
    const game::PedStatus s = game::pedStatus(ped);
    if (!s.exists || s.dead) return game::releasePed(ped);
    float dx = s.position.x - from.x, dy = s.position.y - from.y;
    float d = std::sqrt(dx * dx + dy * dy);
    if (d < 0.5f) {  // right on top of it: any way out
        const float a = static_cast<float>(rnd::between(0, 359)) * 3.14159265f / 180;
        dx = std::cos(a), dy = std::sin(a), d = 1;
    }
    const game::Position to{s.position.x + dx / d * distance, s.position.y + dy / d * distance, s.position.z};
    game::walkTo(ped, to);
    Walker w{ped, to, game::milliseconds(), 0, kWalkAwayLimit};
    w.cancelled = true;
    parties.push_back({w});
}

void update() {
    for (std::size_t i = 0; i < parties.size();) {
        Party& party = parties[i];
        bool done = true;
        for (std::size_t k = 0; k < party.size();) {
            const game::PedStatus s = game::pedStatus(party[k].ped);
            if (!s.exists || s.dead) {
                game::releasePed(party[k].ped);
                party.erase(party.begin() + static_cast<std::ptrdiff_t>(k));
                continue;
            }
            done = finished(party[k], s) && done;
            k++;
        }
        if (!done) {
            i++;
            continue;
        }
        release(party);
        parties.erase(parties.begin() + static_cast<std::ptrdiff_t>(i));
    }
}

std::vector<OnFoot> onFoot() {
    std::vector<OnFoot> walking;
    for (const Party& party : parties)
        for (const Walker& w : party) {
            if (w.arrived || w.cancelled) continue;
            const game::PedStatus s = game::pedStatus(w.ped);
            if (s.exists && !s.dead && !s.seated) walking.push_back({w.ped, s.position, w.spot});
        }
    return walking;
}

void sendOn(const game::PedHandle& ped) {
    for (const Party& party : parties)
        for (const Walker& w : party)
            if (w.ped.a == ped.a && w.ped.b == ped.b && !w.arrived) game::walkTo(w.ped, w.spot);
}

void releaseAll() {
    for (const auto& party : parties) release(party);
    parties.clear();
}

}  // namespace departures
