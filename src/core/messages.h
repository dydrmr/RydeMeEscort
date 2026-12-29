// What passengers say.
#pragma once
#include <cstddef>

#include "random.h"

namespace messages {

template <std::size_t N>
const char* pick(const char* const (&list)[N]) {
    return list[rnd::between(0, static_cast<int>(N) - 1)];
}

inline constexpr const char* kDamagedMany[] = {
    "What a piece of junk! We're not getting in that.", "This car is broken! You need to get it fixed!",
    "Are you trying to get us killed? That car's unsafe!", "We'd rather walk than get in your broken-ass car!",
    "We're taking another cab. Your car is too damaged."};
inline constexpr const char* kDamagedOne[] = {
    "This car's making some funny noises. I think I'll take a different cab.",
    "What the hell is wrong with your car? Forget it, I'm not riding with you.",
    "Nu-uh! You're driving a dangerous pile of junk!", "I'd rather walk than get in your broken-ass car!",
    "I'm taking another cab. Your car is too damaged."};
inline constexpr const char* kDeadBody[] = {
    "There's a dead body in your car!", "Aagh! You're driving around with a corpse!",
    "Why is there a dead person in your car?", "Help! This guy's driving around with a corpse!"};
inline constexpr const char* kRoughRide[] = {
    "You need to learn how to drive better!",
    "Where the hell did you get your license? You're lucky I'm paying anything at all.",
    "You could've killed me with your reckless driving!", "How the hell did you get a job driving like that?",
    "I can't believe they hired such a dangerous driver!", "You're a terrible driver. I'm not paying the full fare."};
inline constexpr const char* kWreck = "Your car is in terrible condition! No way am I paying the full fare!";

}  // namespace messages
