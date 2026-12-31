// Chatter: one number of the game's with many unrelated remarks in it, the only line that comes more than once in a
// conversation, each time another recording. Its name isn't known (overheard in game, which reports it as 20E86908).
#pragma once
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "random.h"

namespace chatter {

constexpr const char* kName = "chatter";
constexpr std::uint32_t kId = 0xC4F11994u;

// How many recordings a voice has can't be asked: one that stays silent tells.
struct Range {
    int to = 6;          // there may be recordings up to this one
    bool known = false;  // one stayed silent: there are none past it
    void missing(int take) { to = take - 1, known = true; }
};
constexpr int kMost = 48;

// One not in USED, at random. 0: none left.
inline int pick(const std::vector<int>& used, Range& range) {
    while (true) {
        std::vector<int> left;
        for (int i = 1; i <= range.to; i++)
            if (std::find(used.begin(), used.end(), i) == used.end()) left.push_back(i);
        if (!left.empty()) return left[static_cast<std::size_t>(rnd::between(0, static_cast<int>(left.size()) - 1))];
        if (range.known || range.to >= kMost) return 0;
        range.to *= 2;
    }
}

}  // namespace chatter
