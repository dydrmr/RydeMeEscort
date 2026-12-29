#include "gates.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

#include "geometry.h"

namespace gates {
namespace {

constexpr float kReach = 8;           // a locked door this close to a walking passenger is unlocked
constexpr float kAtDoor = 2.5f;       // this close to its hinge they are standing at it
constexpr std::uint64_t kPushMs = 3000;  // how long they get to push it open themselves
constexpr float kShut = 0.02f;        // open less than this counts as shut
constexpr std::uint64_t kShutMs = 12000, kAskAgainMs = 2000;  // how long a gate gets to shut, asked again meanwhile
constexpr std::uint64_t kCheckMs = 500;                       // after giving the lock back: is it locked?

struct Gate {
    std::uint64_t id = 0;
    enum class State { Unlocked, Shutting, Checking } state = State::Unlocked;
    std::uint64_t since = 0, askedAt = 0;
    game::Position at{};
    std::uint64_t waitingSince = 0;  // a passenger has stood at it since, still shut
    bool swung = false;
    unsigned groups = 0;  // of passengers it was unlocked for, or who came near it since
};
std::vector<Gate> ours;

constexpr unsigned kComing = 1, kLeaving = 2;
unsigned groupOf(const Walker& w) { return w.leaving ? kLeaving : kComing; }
constexpr std::uint64_t kTurnMs = 1000;  // with both on foot, the search is around the one, then around the other

constexpr float kStill = 0.6f;             // moved less than this: standing still
constexpr float kNearCar = 6;              // they may stand still this close to the car: waiting to get in
constexpr float kNearSpot = 2;             // and this close to their spot: there
constexpr std::uint64_t kStuckMs = 6000;   // after standing still this long they are stuck
constexpr std::uint64_t kThroughMs = 8000; // how long they walk through things then
constexpr float kClear = 4;                // or until this far from where they were stuck
constexpr int kRays = 4;                   // a frame, for all passengers together: what is right around them
constexpr int kLook = 24;                  // for one who is stuck
struct Progress {
    game::PedHandle ped;
    game::Position from{};       // where they last got to
    std::uint64_t since = 0;     // when
    std::uint64_t through = 0;   // stuck: walking through things since (0: not)
    int times = 0;
    std::vector<game::Thing> things;  // found around them since then
};
std::vector<Progress> progress;
std::vector<std::uint64_t> seen;  // in the log already, this walk

void say(const Gate& g, const char* what) {
    char text[120];
    std::snprintf(text, sizeof text, "gate %016llX: %s", static_cast<unsigned long long>(g.id), what);
    game::log(text);
}

// Every door near the passengers, once each walk: what the log needs when they get stuck at one all the same.
void sayOnce(const game::Door& d, const std::vector<Walker>& walkers) {
    if (std::find(seen.begin(), seen.end(), d.id) != seen.end()) return;
    seen.push_back(d.id);
    float nearest = 1e9f;
    for (const auto& w : walkers) nearest = std::min(nearest, geometry::distance(d.at, w.at));
    char text[160];
    std::snprintf(text, sizeof text, "door %016llX at (%.1f, %.1f, %.1f), %.1f m from a passenger: %s%s%s, open %.2f",
                  static_cast<unsigned long long>(d.id), d.at.x, d.at.y, d.at.z, nearest, d.state.locked ? "locked" : "not locked",
                  d.state.barred ? ", barred" : "", d.state.stuck ? ", stuck" : "", d.state.open);
    game::log(text);
}

// Unlocked, but still shut with a passenger standing at it: they don't push it, so it is swung open for them.
void help(Gate& g, const std::vector<Walker>& walkers) {
    const std::uint64_t now = game::milliseconds();
    game::DoorState s;
    const bool waiting = !g.swung && game::doorState(g.id, s) && std::fabs(s.open) < kShut &&
                         std::any_of(walkers.begin(), walkers.end(), [&](const auto& w) { return geometry::distance(w.at, g.at) < kAtDoor; });
    if (!waiting) {
        g.waitingSince = 0;
        return;
    }
    if (!g.waitingSince) g.waitingSince = now;
    if (now - g.waitingSince < kPushMs) return;
    g.swung = true;
    game::openDoor(g.id);
    say(g, "not pushed open, swung open for them");
}

// Has W got stuck? THINGS: the objects just found near any of them. True when they should be sent on their way again.
bool unstick(const Walker& w, const std::vector<Walker>& all, const std::vector<game::Thing>& things) {
    const std::uint64_t now = game::milliseconds();
    auto p = std::find_if(progress.begin(), progress.end(), [&](const Progress& o) { return o.ped.a == w.ped.a && o.ped.b == w.ped.b; });
    if (p == progress.end()) {
        p = progress.insert(progress.end(), Progress{});
        p->ped = w.ped, p->from = w.at, p->since = now;
    }
    char text[220];
    if (p->through) {
        for (const game::Thing& t : things) {
            if (geometry::distance(t.at, w.at) >= (t.felt ? game::kFeel * 2 : game::kTouch) ||
                std::any_of(p->things.begin(), p->things.end(), [&](const game::Thing& o) { return o.a == t.a && o.b == t.b; }))
                continue;
            p->things.push_back(t);
            std::snprintf(text, sizeof text, "  beside them: %s, model %016llX at (%.1f, %.1f, %.1f), %.1f m",
                          t.door ? "a door" : "an object, not a door", static_cast<unsigned long long>(t.model), t.at.x, t.at.y,
                          t.at.z, geometry::distance(t.at, w.at));
            game::log(text);
        }
        for (const game::Thing& t : p->things) game::passThrough(w.ped, t);
        const float got = geometry::distance(w.at, p->from);
        if (got < kClear && now - p->through < kThroughMs) return false;
        std::snprintf(text, sizeof text, "stuck passenger: %s, %.1f m from there after %.1f s, %d objects were beside them",
                      got < kClear ? "still there" : "on their way again", got, (now - p->through) / 1000.0, static_cast<int>(p->things.size()));
        game::log(text);
        p->through = 0, p->things.clear();
        p->from = w.at, p->since = now;
        return false;
    }
    if (geometry::distance(w.at, p->from) > kStill || geometry::distance(w.at, w.to) < (w.leaving ? kNearSpot : kNearCar)) {
        p->from = w.at, p->since = now;
        return false;
    }
    if (now - p->since < kStuckMs) return false;
    float other = -1;
    for (const Walker& o : all)
        if (o.ped.a != w.ped.a || o.ped.b != w.ped.b) {
            const float d = geometry::distance(o.at, w.at);
            if (other < 0 || d < other) other = d;
        }
    std::snprintf(text, sizeof text, "stuck passenger (time %d) at (%.1f, %.1f, %.1f), %.1f m from %s, next passenger %.1f m away (-1: none on foot)",
                  ++p->times, w.at.x, w.at.y, w.at.z, geometry::distance(w.at, w.to), w.leaving ? "their spot" : "the car", other);
    game::log(text);
    std::vector<game::Door> doors;  // in the log only: update has the same rays, a few at a time
    std::vector<game::Thing> around;
    const game::Felt f = game::feelAround(w.ped, w.at, kLook, doors, around);
    std::snprintf(text, sizeof text, "  %d m around them: %d walls, %d objects, %d people or cars, %d clear; %d doors", static_cast<int>(game::kFeel),
                  f.walls, f.objects, f.others, f.clear, static_cast<int>(doors.size()));
    game::log(text);
    p->through = now;
    return true;
}

// True once there is nothing left to do for it.
bool putBack(Gate& g) {
    const std::uint64_t now = game::milliseconds();
    game::DoorState s;
    if (!game::doorState(g.id, s)) {
        say(g, "gone");
        return true;
    }
    if (g.state == Gate::State::Unlocked) {
        g.state = Gate::State::Shutting;
        g.since = now, g.askedAt = 0;
    }
    if (g.state == Gate::State::Shutting) {
        const bool shut = std::fabs(s.open) < kShut;
        if (!shut && now - g.since < kShutMs) {
            if (!g.askedAt || now - g.askedAt >= kAskAgainMs) {
                g.askedAt = now;
                game::shutDoor(g.id);
            }
            return false;
        }
        game::giveBackLock(g.id);
        say(g, shut ? "shut, its own lock given back" : "would not shut, its own lock given back");
        g.state = Gate::State::Checking;
        g.since = now;
        return false;
    }
    if (now - g.since < kCheckMs) return false;
    if (!s.locked) {  // it was locked before us
        say(g, "its own lock did not come back: locked");
        game::lockDoor(g.id);
    }
    return true;
}

}  // namespace

std::vector<game::PedHandle> update(const std::vector<Walker>& walkers) {
    std::vector<game::PedHandle> again;
    unsigned walking = 0;
    for (const Walker& w : walkers) walking |= groupOf(w);
    for (Gate& g : ours)
        for (const Walker& w : walkers)
            if (geometry::distance(w.at, g.at) < kReach) g.groups |= groupOf(w);
    ours.erase(std::remove_if(ours.begin(), ours.end(), [&](Gate& g) { return !(g.groups & walking) && putBack(g); }), ours.end());
    if (walkers.empty()) {
        seen.clear();
        progress.clear();
        return again;
    }
    // The two groups can be streets apart, and the search is one circle around all it is given.
    const unsigned turnOf = walking != (kComing | kLeaving) ? walking : game::milliseconds() / kTurnMs % 2 ? kComing : kLeaving;
    std::vector<game::Position> around;
    for (const Walker& w : walkers)
        if (groupOf(w) == turnOf) around.push_back(w.at);
    std::vector<game::Thing> things;
    std::vector<game::Door> doors = game::doorsNear(around, kReach, things);
    // That search goes by a list of models. A door it misses is found by its standing in their way.
    static std::size_t turn;
    for (int i = 0; i < kRays; i++) {
        const Walker& w = walkers[turn++ % walkers.size()];
        game::feelAround(w.ped, w.at, 1, doors, things);
    }
    for (const game::Door& door : doors) {
        sayOnce(door, walkers);
        // One already standing open is no obstacle, and is not ours to shut.
        if (!door.state.locked || std::fabs(door.state.open) >= kShut) continue;
        auto g = std::find_if(ours.begin(), ours.end(), [&](const Gate& o) { return o.id == door.id; });
        const bool relocked = g != ours.end() && g->state == Gate::State::Unlocked;  // something locked it meanwhile
        if (g == ours.end()) g = ours.insert(ours.end(), Gate{});
        const Gate before = *g;
        *g = Gate{door.id};
        g->at = door.at;
        for (const Walker& w : walkers)
            if (geometry::distance(w.at, door.at) < kReach) g->groups |= groupOf(w);
        if (!g->groups) g->groups = walking;  // (one found by its standing in their way, its origin further off)
        if (relocked) g->waitingSince = before.waitingSince, g->swung = before.swung;
        game::unlockDoor(door.id);
        if (!relocked) say(*g, "unlocked for the passengers");
    }
    for (Gate& g : ours) {  // one still being shut for the last passengers stays open for these
        if (!(g.groups & walking)) continue;
        if (g.state == Gate::State::Shutting) g.state = Gate::State::Unlocked, g.swung = false;
        if (g.state == Gate::State::Unlocked) help(g, walkers);
    }
    for (const Walker& w : walkers)
        if (unstick(w, walkers, things)) again.push_back(w.ped);
    return again;
}

}  // namespace gates
