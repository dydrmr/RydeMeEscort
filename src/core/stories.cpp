#include "stories.h"

#include <algorithm>
#include <string>

#include "chatter.h"
#include "random.h"
#include "talk_plan.h"

namespace stories {

std::string plain(std::string topic) {
    for (const char* start : {"group_", "vc_"})
        if (topic.rfind(start, 0) == 0) topic.erase(0, std::string(start).size());
    std::replace(topic.begin(), topic.end(), '_', ' ');
    return topic;
}

namespace {

// The game's talks between people in a group, by the names of their lines. Heard in game: the first four. The others are
// the game's topics of the same kind, named the same way; one that doesn't exist is one nobody's voice has.
constexpr const char* kStories[] = {
    "group_vc_party_scene", "group_vc_hookup_girls", "group_vc_hookup_guys", "group_vc_cool_scene", "group_conspiracies", "group_keys_fun",
    "group_motel_gossip", "group_motel_problems", "group_wealthy", "group_gang_ambient", "group_gang_compound",
    "group1", "group2", "group3", "group4", "group5", "group_1", "group_2", "group_3", "group_4", "group_5",
};
constexpr int kCount = static_cast<int>(sizeof kStories / sizeof *kStories);
// For two whose voices have no story in common: a remark and the answer to it, which nearly every voice has.
constexpr const char* kSmallTalk[][2] = {
    {"listening_setup_relaxed", "listening_relaxed"},
    {"listening_setup_relaxed", "listening_impressed"},
    {"listening_setup_agitated", "listening_agitated"},
    {"listening_setup_cool", "listening_cool"},
};
constexpr int kPairs = static_cast<int>(sizeof kSmallTalk / sizeof *kSmallTalk);  // as a talk's story: -1 - which; one further: chatter only
// What the listener says to chatter: answers that fit any remark.
constexpr const char* kResponses[] = {
    "listening_relaxed", "listening_cool", "listening_impressed", "listening_not_impressed", "listening_bored", "listening_disagree",
    "generic_interested", "generic_impressed", "generic_not_impressed", "generic_no_idea",
};
constexpr int kMostParts = 12;
constexpr std::size_t kRemembered = 3;  // the last ones told come last in line
// Between two lines; how long a line may take to begin when the game took the request, and when it didn't; and to end.
constexpr std::uint64_t kPauseMs = 350, kTakenMs = 900, kRefusedMs = 250, kLongestMs = 40000, kBusyMs = 3000;

static_assert(lineId("group_vc_party_scene_initiate_part4") == 0x98CD61C4u);

struct Talk {  // one that both have their lines for
    std::string name;
    int story = -1;  // -1: small talk
    game::PedHandle teller, listener;
    std::size_t tellerAt = 0, listenerAt = 0;  // which of the Ryders, from 0
    bool chatter = false;                      // small talk that goes on with it
};
struct Line {
    std::string name;
    bool answer = false;
    int take = 0;  // chatter only: which recording; 0: not chosen yet
};

bool on = false;
std::vector<Talk> toTry;  // the best one last
Talk talk;
std::vector<Line> lines;  // of the talk, in order
std::size_t at = 0;
int heard = 0;
std::vector<int> takesUsed;     // of the chatter, in this talk
chatter::Range takes;
bool asked = false, taken = false, insist = false;
std::uint64_t since = 0, begunAt = 0;
std::vector<int> told;  // latest last
Report lastReport;

void remember(int story) {
    told.erase(std::remove(told.begin(), told.end(), story), told.end());
    told.push_back(story);
    if (told.size() > kRemembered) told.erase(told.begin());
}
int lately(int story) {  // 0: not told lately, then the higher the later
    const auto it = std::find(told.begin(), told.end(), story);
    return it == told.end() ? 0 : 1 + static_cast<int>(it - told.begin());
}

void add(std::string& list, const std::string& one) { list += (list.empty() ? "" : ", ") + one; }

bool has(const game::PedHandle& ped, const std::string& line) { return game::hasLine(ped, lineId(line.c_str())); }
std::vector<std::string> responses(const game::PedHandle& ped) {
    std::vector<std::string> out;
    for (const char* line : kResponses)
        if (has(ped, line)) out.push_back(line);
    return out;
}
// Only the teller says chatter; the listener answers it.
bool canChatter(const game::PedHandle& teller, const game::PedHandle& listener) {
    return game::hasLine(teller, chatter::kId) && !responses(listener).empty();
}
std::string part(int story, bool answer, int p) {
    return std::string(kStories[story]) + (answer ? "_respond_part" : "_initiate_part") + std::to_string(p);
}

void turn(std::size_t line) {
    at = line;
    asked = taken = insist = false;
    begunAt = 0;
    since = game::milliseconds();
}

void next() {
    if (toTry.empty()) {
        on = false;
        lastReport.now = "nothing they could say";
        game::log("story: no two of the Ryders have one together");
        return;
    }
    talk = toTry.back();
    toTry.pop_back();
    lines.clear();
    if (talk.story < 0) {
        const int pair = -1 - talk.story;
        if (pair < kPairs) lines = {{kSmallTalk[pair][0], false}, {kSmallTalk[pair][1], true}};
        takesUsed.clear();
        takes = {};
        if (canChatter(talk.teller, talk.listener)) {
            const std::vector<std::string> all = responses(talk.listener);
            std::vector<std::string> left = all;  // none twice before the voice has no others
            std::string before = lines.empty() ? "" : lines.back().name;
            left.erase(std::remove(left.begin(), left.end(), before), left.end());
            for (int n = rnd::between(talkplan::tuning.chatterFrom, talkplan::tuning.chatterTo); n > 0; n--) {
                if (left.empty()) {
                    left = all;
                    if (all.size() > 1) left.erase(std::remove(left.begin(), left.end(), before), left.end());
                }
                const auto i = rnd::between(0, static_cast<int>(left.size()) - 1);
                before = left[static_cast<std::size_t>(i)];
                left.erase(left.begin() + i);
                lines.push_back({chatter::kName, false});
                lines.push_back({before, true});
            }
        }
    } else {
        for (int p = 1; p <= kMostParts && has(talk.teller, part(talk.story, false, p)); p++) {
            lines.push_back({part(talk.story, false, p), false});
            if (has(talk.listener, part(talk.story, true, p))) lines.push_back({part(talk.story, true, p), true});
        }
    }
    turn(0);
}

void finish() {
    on = false;
    lastReport.now = "over, " + std::to_string(heard) + " of " + std::to_string(lines.size()) + " lines";
    game::log("story over: " + talk.name + ", " + std::to_string(heard) + " of " + std::to_string(lines.size()) + " lines");
}

// Fills toTry with what these people can have together, best last.
std::string look(const std::vector<game::PedHandle>& aboard) {
    toTry.clear();
    lastReport = {};
    std::string common;
    int count = 0;
    for (std::size_t a = 0; a < aboard.size(); a++) {
        std::string begins, answers;
        for (int s = 0; s < kCount; s++) {
            if (has(aboard[a], part(s, true, 1))) add(answers, plain(kStories[s]));
            if (!has(aboard[a], part(s, false, 1))) continue;
            add(begins, plain(kStories[s]));
            for (std::size_t b = 0; b < aboard.size(); b++) {
                if (a == b || !has(aboard[b], part(s, true, 1))) continue;
                if (std::none_of(toTry.begin(), toTry.end(), [&](const Talk& t) { return t.story == s; })) {
                    add(common, plain(kStories[s]));
                    count++;
                }
                toTry.push_back({kStories[s], s, aboard[a], aboard[b], a, b});
            }
        }
        game::log("story: Ryder " + std::to_string(a + 1) + " can tell: " + (begins.empty() ? "none" : begins) +
                  "; can answer: " + (answers.empty() ? "none" : answers));
        lastReport.voices.push_back({begins.empty() ? "none" : begins, answers.empty() ? "none" : answers});
    }
    const bool stories = count > 0;
    for (std::size_t a = 0; a < aboard.size() && !stories; a++)
        for (std::size_t b = 0; b < aboard.size(); b++)
            for (int k = 0; k < kPairs; k++)
                if (a != b && has(aboard[a], kSmallTalk[k][0]) && has(aboard[b], kSmallTalk[k][1]))
                    toTry.push_back({"small talk", -1 - k, aboard[a], aboard[b], a, b, canChatter(aboard[a], aboard[b])});
    for (std::size_t a = 0; a < aboard.size() && toTry.empty(); a++)
        for (std::size_t b = 0; b < aboard.size(); b++)
            if (a != b && canChatter(aboard[a], aboard[b])) toTry.push_back({"small talk", -1 - kPairs, aboard[a], aboard[b], a, b, true});
    for (int i = static_cast<int>(toTry.size()) - 1; i > 0; i--)
        std::swap(toTry[static_cast<std::size_t>(i)], toTry[static_cast<std::size_t>(rnd::between(0, i))]);
    std::stable_sort(toTry.begin(), toTry.end(), [&](const Talk& a, const Talk& b) {
        return a.chatter != b.chatter ? b.chatter : lately(a.story) > lately(b.story);
    });
    if (stories) return "Ryders share " + std::to_string(count) + (count == 1 ? " story: " : " stories: ") + common;
    return !toTry.empty() ? "Ryders share no story: small talk instead" : "Ryders share no story and no small talk";
}

}  // namespace

std::vector<std::string> tellable(const game::PedHandle& ped) {
    std::vector<std::string> out;
    for (int s = 0; s < kCount; s++)
        if (has(ped, part(s, false, 1))) out.push_back(kStories[s]);
    return out;
}

std::string pick(const game::PedHandle& ped, const std::vector<std::string>& skip) {
    std::vector<int> best;
    for (int s = 0; s < kCount; s++) {
        if (!has(ped, part(s, false, 1)) || std::find(skip.begin(), skip.end(), kStories[s]) != skip.end()) continue;
        if (!best.empty() && lately(s) < lately(best[0])) best.clear();
        if (best.empty() || lately(s) == lately(best[0])) best.push_back(s);
    }
    return best.empty() ? "" : kStories[best[static_cast<std::size_t>(rnd::between(0, static_cast<int>(best.size()) - 1))]];
}

void noteTold(const std::string& story) {
    for (int s = 0; s < kCount; s++)
        if (story == kStories[s]) remember(s);
}

Kind has(const std::vector<game::PedHandle>& peds) {
    Kind best = Kind::Nothing;
    for (std::size_t a = 0; a < peds.size(); a++)
        for (std::size_t b = 0; b < peds.size(); b++) {
            if (a == b) continue;
            for (int s = 0; s < kCount; s++)
                if (has(peds[a], part(s, false, 1)) && has(peds[b], part(s, true, 1))) return Kind::Story;
            for (const auto& pair : kSmallTalk)
                if (has(peds[a], pair[0]) && has(peds[b], pair[1])) best = Kind::SmallTalk;
            if (canChatter(peds[a], peds[b])) best = Kind::SmallTalk;
        }
    return best;
}

std::string shared(const std::vector<game::PedHandle>& peds) {
    for (const auto& p : peds)
        if (!has(p, "generic_greet")) return {};
    return look(peds);
}

std::string begin(const std::vector<game::PedHandle>& aboard) {
    std::string found = look(aboard);
    on = true;
    heard = 0;
    next();
    return found;
}

void stop() {
    if (on && heard) finish();
    on = false;
}

bool telling() { return on; }
const Report& report() { return lastReport; }

void interrupt() {
    if (on) turn(begunAt ? at + 1 : at);
}

void update(bool wait) {
    if (!on) return;
    const game::PedStatus a = game::pedStatus(talk.teller), b = game::pedStatus(talk.listener);
    if (!a.exists || a.dead || !a.seated || !b.exists || b.dead || !b.seated) return stop();
    if (at >= lines.size()) return finish();
    if (wait) return;
    Line& line = lines[at];
    const game::PedHandle& who = line.answer ? talk.listener : talk.teller;
    const game::PedHandle& to = line.answer ? talk.teller : talk.listener;
    const bool chat = line.name == chatter::kName;
    const std::uint32_t id = chat ? chatter::kId : lineId(line.name.c_str());
    const std::uint64_t t = game::milliseconds();
    if (begunAt) {
        if (!game::saying(who, id) || t - begunAt >= kLongestMs) turn(at + 1);
        return;
    }
    if (!asked) {
        if (!insist && t - since < kPauseMs) return;
        if (game::speaking(who) && t - since < kBusyMs) return;
        if (chat) {
            if (!line.take && !(line.take = chatter::pick(takesUsed, takes))) {  // all said: the talk ends here
                lines.resize(at);
                return at == 0 ? next() : finish();
            }
            insist = true;  // at once: the game may refuse a line it has just played
        }
        taken = game::sayTo(who, to, id, insist, chat ? line.take : -1);
        asked = true;
        since = t;
        return;
    }
    if (game::saying(who, id)) {
        begunAt = t;
        lastReport.now = "Ryder " + std::to_string((line.answer ? talk.listenerAt : talk.tellerAt) + 1) + ", line " + std::to_string(at + 1) + " of " +
                         std::to_string(lines.size()) + (talk.story < 0 ? ", small talk" : ", " + plain(talk.name));
        if (++heard == 1) {
            remember(talk.story);
        }
        if (chat) takesUsed.push_back(line.take);
        game::log("story: " + line.name + (chat ? ", recording " + std::to_string(line.take) : insist ? " (insisted)" : ""));
        return;
    }
    if (t - since < (taken ? kTakenMs : kRefusedMs)) return;
    if (chat) {  // the voice has fewer: another one right away
        game::log("story: Ryder " + std::to_string(talk.tellerAt + 1) + "'s chatter has no recording " + std::to_string(line.take));
        takes.missing(line.take);
        line.take = 0;
        asked = false;
        return;
    }
    if (!insist) {  // some lines are only given to who insists, as the game's own scripts do
        insist = true;
        asked = false;
        return;
    }
    game::log("story: " + line.name + " stayed silent" + (taken ? "" : ", refused"));
    if (at == 0) return next();
    turn(at + 1);  // the talk goes on without it
}

}  // namespace stories
