// The Settings page's shortest and longest ryde: MinDistance / MaxDistance (metres in a straight line, 0 = no limit)
// moved a step at a time, in the units the player reads.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "dispatch.h"

namespace ryderange {

struct Scale {
    float step;     // metres
    int steps;      // the farthest a limit goes, in steps: saved places are up to 4.2 mi apart
    int leastMax;   // the lowest "longest ryde": rydes are 450 m at least (dispatch.cpp)
};
constexpr Scale scale(bool miles) { return miles ? Scale{1609.344f / 4, 16, 2} : Scale{500, 13, 1}; }

// The step next to METRES, up or down; a value between two steps (typed in the ini) goes to the nearer side's step.
inline int next(float metres, float step, int by) {
    const float at = metres / step;
    return by > 0 ? static_cast<int>(std::floor(at + 0.02f)) + 1 : static_cast<int>(std::ceil(at - 0.02f)) - 1;
}

// One press on the shortest or longest ryde. Below the lowest shortest and above the highest longest there is no
// limit. The two never meet: the one being moved pushes the other along.
inline dispatch::Limits stepped(dispatch::Limits l, bool longest, int by, bool miles) {
    const Scale s = scale(miles);
    const auto metres = [&](int n) { return std::round(static_cast<float>(n) * s.step); };  // whole, as the ini has it
    if (longest) {
        if (l.maximum <= 0 && by > 0) return l;
        const int n = l.maximum <= 0 ? s.steps : std::max(s.leastMax, next(l.maximum, s.step, by));
        l.maximum = n > s.steps ? 0 : metres(n);
        if (l.maximum > 0 && l.minimum > metres(n - 1)) l.minimum = metres(n - 1);
    } else {
        const int n = std::clamp(next(l.minimum, s.step, by), 0, s.steps - 1);
        l.minimum = metres(n);
        if (l.maximum > 0 && l.maximum < metres(std::max(n + 1, s.leastMax))) l.maximum = metres(std::max(n + 1, s.leastMax));
    }
    return l;
}

// "0.75 mi", "1.5 km"; no limit: "Any".
inline std::string text(float metres, bool miles) {
    if (metres <= 0) return "Any";
    char t[32];
    std::snprintf(t, sizeof t, miles ? "%.2f mi" : "%.1f km", metres / (miles ? 1609.344f : 1000.0f));
    return t;
}

// Where a limit is on the page's track, 0..1; the right end is "no limit" for the longest.
inline float along(float metres, bool longest, bool miles) {
    const Scale s = scale(miles);
    if (metres <= 0) return longest ? 1.0f : 0.0f;
    return std::min(1.0f, metres / (s.step * static_cast<float>(s.steps + 1)));
}

}  // namespace ryderange
