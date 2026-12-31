// Whether the Ryders of this ride have a conversation, and when it begins. All the numbers to tune are here.
#pragma once
#include <algorithm>
#include <cstdint>
#include <string>

namespace talkplan {

struct Tuning {
    int storyChance = 60;  // in 100: two Ryders or more who have something to tell each other
    int callChance = 60;   // in 100: one Ryder, on the phone
    float from = 0.10f, to = 0.40f;  // it begins at a random point of the way between these
    // How long one lasts, with some to spare (in game: stories 40 to 55 s). It only begins with that much drive left.
    std::uint64_t storyMs = 55000, callMs = 55000, smallTalkMs = 15000;  // (a call has as many lines as there is time for)
    std::uint64_t calmMs = 10000;  // not until this long after a crash or hard driving
    int incoming = 50;             // in 100: a call that comes in (their phone rings); the others are dialed
    int generic = 50;              // in 100: a call put together from short lines, for one who has a story too
    int roundsFrom = 3, roundsTo = 8;  // the lines of such a call between what's up and goodbye, as far as there is time
    int chatter = 50;              // in 100: such a line is chatter, always another recording, if the voice has it
    int chatterFrom = 2, chatterTo = 5;  // rounds of chatter (one says it, the other answers) after the small talk of two Ryders without a story
    int mostDialed = 2;            // that many dialed in a row: the next one comes in
    int gapFrom = 250, gapTo = 900;  // ms, between two phrases of the voice on the other end
    int pauseFrom = 4000, pauseTo = 15000;  // ms, evenly: the other end speaks
};
inline Tuning tuning;

enum class State { None, Planned, Begun };
struct Plan {
    State state = State::None;
    float at = 0;                // the part of the way it begins at, 0..1
    std::uint64_t needMs = 0;    // the drive it needs
    bool forced = false;         // waits for nothing
    std::string note = "not decided yet";
};

inline std::string percent(float part) { return std::to_string(static_cast<int>(part * 100 + 0.5f)) + "%"; }

// As the drive begins. ROLL: 1..100, against CHANCE; WHERE: 0..1, where in the window; DRIVEMS: how long the drive should take.
inline Plan make(int chance, int roll, float where, std::uint64_t needMs, std::uint64_t driveMs) {
    Plan p;
    p.needMs = needMs;
    if (roll > chance) {
        p.note = "none this time (" + std::to_string(chance) + "% chance)";
        return p;
    }
    // The latest it can begin and still end in time. On a shorter ride it begins sooner than FROM.
    const float latest = driveMs > needMs ? 1 - static_cast<float>(needMs) / static_cast<float>(driveMs) : 0;
    if (driveMs < needMs) {
        p.note = "none: the drive is too short (about " + std::to_string(driveMs / 1000) + " s)";
        return p;
    }
    const float high = std::min(tuning.to, latest), low = std::min(tuning.from, high);
    p.at = low + (high - low) * where;
    p.state = State::Planned;
    p.note = "at " + percent(p.at) + " of the way";
    return p;
}

// One that has to be, for trying it out: at once, whatever the drive left.
inline Plan force() {
    Plan p;
    p.state = State::Planned;
    p.forced = true;
    p.note = "forced: right away";
    return p;
}

// While it is planned. True: begin now. DRIVEN: the part of the way done; LEFTMS: the drive left; ROUGHAGO: since the last
// crash or hard driving.
inline bool due(Plan& p, float driven, std::uint64_t leftMs, std::uint64_t roughAgo) {
    if (p.state != State::Planned) return false;
    if (leftMs + 5000 < p.needMs) {  // (5 s: the drive's length is only an estimate)
        p.state = State::None;
        p.note = driven < p.at ? "skipped: too little drive left" : "skipped: no calm moment in time";
        return false;
    }
    const std::string planned = "at " + percent(p.at) + " of the way, now " + percent(driven);
    if (driven < p.at) {
        p.note = planned;
        return false;
    }
    if (roughAgo < tuning.calmMs && !p.forced) {
        p.note = planned + ", waiting for calm";
        return false;
    }
    p.state = State::Begun;
    p.note = "begun at " + percent(driven) + " of the way" + (p.forced ? ", forced" : "");
    return true;
}

}  // namespace talkplan
