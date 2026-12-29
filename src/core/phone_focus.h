// Whether the open app stays open when the game's phone moves its own focus underneath it. The app's d-pad presses are
// kept from the game, but some still reach it (a pad the runner reads in a way ViceHook can't block, or a press during a
// long hitch): then the game moves off our tile, which must not close the app. A focus change with no press of ours
// beside it (the phone closed, a call came in) still closes it.
#pragma once

#include <cstdint>

class PhoneFocusHold {
public:
    static constexpr std::uint64_t kBefore = 150;  // ms: the game can see a press a little before we do
    static constexpr std::uint64_t kAfter = 600;   // ms: and move its focus a little after it

    void pressed(std::uint64_t now) { pressAt_ = now, pressSeen_ = true; }  // a direction press the app took
    void reset() { *this = PhoneFocusHold{}; }                              // the app opened or closed

    // Asked each frame while the app is open and the game's focus is on another tile since FOCUS_AT.
    bool holds(std::uint64_t focusAt, std::uint64_t now) {
        if (accepted_ && focusAt == acceptedAt_) return true;
        if (pressSeen_ && focusAt + kBefore >= pressAt_ && focusAt <= pressAt_ + kAfter) {
            accepted_ = true, acceptedAt_ = focusAt;
            return true;
        }
        return now < focusAt + kBefore;  // our own reading of the press may still come
    }

private:
    std::uint64_t pressAt_ = 0, acceptedAt_ = 0;
    bool pressSeen_ = false, accepted_ = false;
};
