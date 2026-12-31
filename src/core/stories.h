// Stories: with two or more Ryders on board, one tells the other something and the other one answers, in the game's own
// recorded lines. The same talks people in the streets have: numbered parts, the two taking turns.
#pragma once
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "game.h"

namespace stories {

// The game's number for a spoken line: the hash of its name without the last step.
constexpr std::uint32_t lineId(const char* name, std::uint32_t h = 0) {
    for (; *name; ++name) {
        h += static_cast<std::uint8_t>(*name);
        h += h << 10;
        h ^= h >> 6;
    }
    return h;
}

// Two of ABOARD have a talk that both have the lines for, not one that was just told if there are others. Without such a
// story: a remark and an answer. Returns which of these it is, as shared() does.
std::string begin(const std::vector<game::PedHandle>& aboard);
// What these people have together, for the debug message: "Ryders share 1 story: party scene". Empty while a voice isn't
// there yet (every one has a hello). Not while a talk is on.
std::string shared(const std::vector<game::PedHandle>& peds);
enum class Kind { Nothing, SmallTalk, Story };
Kind has(const std::vector<game::PedHandle>& peds);  // the best they have together
// One to tell alone, none of SKIP: any but the ones told lately, if there are others. Empty: none.
std::string pick(const game::PedHandle& ped, const std::vector<std::string>& skip = {});
void noteTold(const std::string& story);  // told now
std::vector<std::string> tellable(const game::PedHandle& ped);  // the stories their voice can tell: "group_vc_party_scene"
std::string plain(std::string story);                             // "party scene"
void update(bool wait = false);  // every frame. WAIT: nothing said for now
void interrupt();  // the line being said is broken off, and the talk goes on with the next one
void stop();    // no more lines; one being said is said to its end
bool telling();

struct Report {  // for the debug window: the last ones asked, and their talk
    std::string now;                                              // "Ryder 1, line 3 of 8", "over, 8 of 8 lines"
    std::vector<std::pair<std::string, std::string>> voices;      // each one's stories: to tell, to answer
};
const Report& report();

}  // namespace stories
