#include "doorlines.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "game.h"
#include "geometry.h"
#include "guides.h"

namespace doorlines {
namespace {

constexpr float kRange = 50, kForget = 60;  // metres from the player: found this close, dropped beyond that
constexpr int kMost = 12;                   // drawn at once: this many gates and this many other doors, the nearest
constexpr float kIdRange = 15;              // this close, its model's name and the door's id are under its state, as in ViceHook.log
constexpr float kAskRange = 25;             // only from this close is the game asked about a door's lock (see game::doorId)
constexpr unsigned kEvery = 4;              // frames between two looks at a door: each costs some 12 calls to the game
constexpr unsigned kAskEvery = 30;          // and between two tries to get its id
constexpr float kShut = 0.02f;              // open less than this counts as shut

constexpr std::uint32_t kLocked = 0xFF303080, kUnlocked = 0x30FF3080, kOurs = 0x4090FF80, kOdd = 0xFF900080, kUnknown = 0xC0C0C080;

struct Seen {
    game::DoorObject door;
    game::DoorLook look;
    bool looked = false;
    float distance = 0;
    unsigned turn = 0;  // which of every kEvery frames it is looked at
};
std::vector<Seen> doors;

// Locked comes first: it is what stops a passenger. Orange is for a door that isn't locked but may not open either.
std::uint32_t colourOf(const game::DoorLook& l) {
    if (!l.hasState) return kUnknown;
    if (l.state.locked) return kLocked;
    if (l.state.barred || l.state.stuck || l.state.broken) return kOdd;
    return l.state.ours ? kOurs : kUnlocked;
}

// "gate_res_42b" for prop_am_gate_res_42b.
std::string shortName(const std::string& model) {
    for (const char* const start : {"prop_am_", "prefab_am_", "mint_"})
        if (model.rfind(start, 0) == 0) return model.substr(std::string(start).size());
    return model;
}

bool isGate(const Seen& d) { return std::string(d.door.name).find("gate") != std::string::npos; }

std::string wordsFor(const Seen& d) {
    if (!d.door.isDoor) return "no lock, not a door to the game";
    const game::DoorLook& l = d.look;
    if (!d.door.id && d.distance > kAskRange) return "come closer for its lock";
    if (!l.hasState) return "no lock info";
    const game::DoorState& s = l.state;
    std::string text = s.locked ? "LOCKED" : s.ours ? "unlocked by the mod" : "unlocked";
    if (s.barred) text += ", barred";
    if (s.stuck) text += ", stuck";
    if (s.broken) text += ", broken";
    if (std::fabs(s.open) >= kShut) text += ", open " + std::to_string(std::lround(std::fabs(s.open) * 100)) + "%";
    return text;
}

game::Position middle(const game::Position& a, const game::Position& b) {
    return {(a.x + b.x) / 2, (a.y + b.y) / 2, (a.z + b.z) / 2};
}

void drawOne(const Seen& d) {
    constexpr float kLine = 0.003f, kText = 0.015f;
    const std::uint32_t colour = colourOf(d.look);
    const auto& c = d.look.corners;
    std::vector<game::Position> outline{c[0]};
    for (int i = 0; i < 4; i++) {  // with each side's middle: a wide gate close by can have both corners out of view
        outline.push_back(middle(c[i], c[(i + 1) % 4]));
        outline.push_back(c[(i + 1) % 4]);
    }
    guides::path(outline, kLine, colour);
    std::string note;
    if (d.distance <= kIdRange) {
        note = shortName(d.door.name);
        char id[20];
        std::snprintf(id, sizeof id, "%016llX", static_cast<unsigned long long>(d.door.id));
        if (d.door.id) note += (note.empty() ? "" : "  ") + std::string(id);
    }
    guides::label(middle(c[2], c[3]), kText, wordsFor(d), colour, note);
}

}  // namespace

void draw() {
    static unsigned frame, turns;
    frame++;
    game::Position here;
    if (!game::playerPosition(here)) return;
    for (const game::DoorObject& found : game::doorObjectsNear(here, kRange)) {
        const auto same = std::find_if(doors.begin(), doors.end(), [&](const Seen& d) { return d.door.a == found.a && d.door.b == found.b; });
        if (same != doors.end()) {
            const std::uint64_t id = same->door.id;
            same->door = found;
            if (!found.id) same->door.id = id;
        } else {
            doors.push_back({found, {}, false, 0, turns++});
            char text[200];
            std::snprintf(text, sizeof text, "door model %016llX %s: found %.0f m away%s", static_cast<unsigned long long>(found.model),
                          found.name, geometry::distance(here, found.at), found.isDoor ? "" : ", not a door to the game");
            game::log(text);
        }
    }
    for (Seen& d : doors) d.distance = geometry::distance(here, d.door.at);
    doors.erase(std::remove_if(doors.begin(), doors.end(), [](const Seen& d) { return d.distance > kForget; }), doors.end());
    std::sort(doors.begin(), doors.end(), [](const Seen& a, const Seen& b) { return a.distance < b.distance; });
    int gates = 0, others = 0;  // counted apart, or a house's many doors would take the place of its gates
    for (std::size_t i = 0; i < doors.size();) {
        Seen& d = doors[i];
        int& drawn = isGate(d) ? gates : others;
        if (drawn >= kMost) {
            i++;
            continue;
        }
        const bool ask = d.door.isDoor && !d.door.id && d.distance <= kAskRange && (d.turn + frame) % kAskEvery == 0;
        if (ask) d.door.id = game::doorId(d.door);
        if (ask || !d.looked || (d.turn + frame) % kEvery == 0) {
            if (!game::doorLook(d.door, d.look)) {  // gone
                doors.erase(doors.begin() + static_cast<std::ptrdiff_t>(i));
                continue;
            }
            d.looked = true;
        }
        drawOne(d);
        drawn++;
        i++;
    }
}

}  // namespace doorlines
