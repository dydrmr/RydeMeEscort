#include "calls.h"

#include <algorithm>
#include <vector>

#include "chatter.h"
#include "random.h"
#include "stories.h"
#include "talk_plan.h"
#include "walla.h"

namespace calls {
namespace {

// The phone in the hand and looked at, and at the ear: the states the game's own calls use.
constexpr int kLooking = 4, kCalling = 7;
constexpr std::uint64_t kLiftMs = 1500, kNoPhoneMs = 1400;  // to the ear, before the first word; given up on without a phone (it is there at once, or never)
constexpr std::uint64_t kLoadedMs = 2500;                   // for what their phone needs to be loaded, at most
constexpr std::uint64_t kOutAgainMs = 600;                  // no phone yet: asked for once more, each time
constexpr std::uint64_t kSeenMs = 1200;                     // who is it? then answered
constexpr std::uint64_t kDialAtMs = 900, kDialMs = 1800, kDialedMs = 500;  // before the number, the number (the sound's length), after it
constexpr std::uint64_t kNotRaisedMs = 2500;                // still not at the ear: the phone anew, there
constexpr std::uint64_t kTakenMs = 900, kRefusedMs = 250, kLongestMs = 40000, kHangUpMs = 700;
// For how many lines there is time: getting to the first word, a line, the pause before the goodbye and the goodbye.
constexpr std::uint64_t kBeforeMs = 8000, kLineMs = 8000, kEndMs = 11000;  // (a generic call's lines are shorter, mostly)

struct Line {
    std::string name;
    std::uint64_t pause = 0;  // before it
    int take = 0;             // chatter only: which recording; 0: not chosen yet
};
enum class Step { None, Ringing, Looking, Lifting, Speaker, Pausing, Asked, Speaking, HangingUp };

Step step = Step::None;
game::PedHandle ped;
std::vector<Line> lines;
std::size_t at = 0;
int attempt = 0, heard = 0;
std::size_t opening = 0;           // lines before the topic
int topicHeard = 0;                // of the topic's lines
std::vector<std::string> skipped;  // stories that wouldn't play
bool taken = false, last = false;
// A generic call is made of these, at random, after "what's up", and ends with one of the goodbyes.
constexpr const char* kGeneric[] = {
    "chat_segue", "phone_mutter", "phone_mutter_amused", "phone_mutter_bored", "phone_mutter_disgusted", "phone_mutter_worried",
    "listening_setup_relaxed", "listening_setup_mean", "listening_setup_agitated", "listening_setup_cool", "listening_setup_disagree",
    "listening_setup_couple", "listening_setup_group", "listening_setup_crew_male", "listening_setup_crew_female", "listening_setup_no_response",
    "listening_relaxed", "listening_mean", "listening_agitated", "listening_cool", "listening_disagree", "listening_bored",
    "listening_impressed", "listening_not_impressed", "listening_couple_yes", "listening_couple_no",
};
std::vector<int> takesUsed;  // of the chatter (chatter.h), in this call
chatter::Range takes;
constexpr const char* kGoodbyes[] = {"goodbye_response", "goodbye_start"};
// tools/make-ringtones.py, in the order of ringtones.h
constexpr const char* kRingtoneNames[] = {
    "ring ee ding ding", "knock knock", "skipping stone", "doorstep", "ting a ling", "three drops",
    "front desk", "snow globe", "field guide", "world atlas", "planetarium", "rainforest wing",
};
static_assert(sizeof kRingtoneNames / sizeof *kRingtoneNames == game::kRingtones);
int ring = -1;       // the ringtone of the last call that came in
int dialedLast = 0;  // calls dialed in a row
bool incoming = false, dialed = false, again = false;
int asks = 0;            // for the phone, in this step
bool connected = false;  // the other end is there
std::uint64_t since = 0, endBy = 0, ringFor = 0, dialedAt = 0;
std::string story, topic, status;
bool generic = false;
int otherEnd = -1;          // whose voice is heard from the phone: walla::kVoices
std::vector<int> unsaid;    // their phrases not heard yet in this call
std::uint64_t placeUntil = 0;  // the phone's place is still given: the beep, after the call
bool answering = false;     // they have said something in this pause
std::uint64_t otherAt = 0;  // when their next one may come

void enter(Step s) {
    step = s;
    since = game::milliseconds();
    asks = 1;
}
// The other end speaks while the Ryder listens: whole phrases, as many as fit in the pause, done a moment before the Ryder goes on.
// When no other fits after a phrase, the Ryder answers it right away: the rest of the pause would be an awkward silence.
constexpr std::uint64_t kListenMs = 3500, kHeardOutMs = 350;
constexpr int kAnswerFrom = 200, kAnswerTo = 500;
constexpr int kShortMs = 1500;
void otherEndSpeaks(std::uint64_t t) {
    const std::uint64_t now = game::milliseconds(), pause = lines[at].pause;
    if (pause < kListenMs || (at == 0 && !incoming)) return;  // (nobody there yet, or a line tried again)
    if (t < 50) answering = false, otherAt = std::max(otherAt, now + static_cast<std::uint64_t>(rnd::between(400, 1000)));
    if (now < otherAt || t + kHeardOutMs >= pause) return;
    const std::uint64_t room = pause - t - kHeardOutMs;
    std::vector<int> fitting;
    const auto fit = [&] {
        for (const int i : unsaid)
            if (static_cast<std::uint64_t>(walla::kPhrase[i].ms) <= room) fitting.push_back(i);
    };
    fit();
    if (fitting.empty() && (!answering || unsaid.size() < 5 || room > 5000)) {  // all said, or all that would do: from the beginning
        unsaid.clear();
        for (int i = 0; i < walla::kPhrases; i++)
            if (walla::kPhrase[i].voice == otherEnd) unsaid.push_back(i);
        fit();
    }
    if (rnd::between(1, 4) > 1) {  // the "uh huh"s mostly for where nothing longer fits
        const auto isLong = [](int i) { return walla::kPhrase[i].ms >= kShortMs; };
        const auto shorts = std::stable_partition(fitting.begin(), fitting.end(), isLong);
        if (shorts != fitting.begin()) fitting.erase(shorts, fitting.end());
    }
    if (fitting.empty()) return;
    const int phrase = fitting[static_cast<std::size_t>(rnd::between(0, static_cast<int>(fitting.size()) - 1))];
    unsaid.erase(std::find(unsaid.begin(), unsaid.end(), phrase));
    game::playWalla(phrase);
    answering = true;
    const std::uint64_t ms = static_cast<std::uint64_t>(walla::kPhrase[phrase].ms), gap = static_cast<std::uint64_t>(rnd::between(talkplan::tuning.gapFrom, talkplan::tuning.gapTo));
    otherAt = now + ms + gap;
    const bool another = std::any_of(unsaid.begin(), unsaid.end(), [&](int i) {  // (a frame or two to spare)
        return t + ms + gap + static_cast<std::uint64_t>(walla::kPhrase[i].ms) + kHeardOutMs + 100 <= pause;
    });
    if (!another) lines[at].pause = t + ms + static_cast<std::uint64_t>(rnd::between(kAnswerFrom, kAnswerTo));
}

std::uint32_t idOf(const std::string& line) { return line == chatter::kName ? chatter::kId : stories::lineId(line.c_str()); }
bool has(const std::string& line) { return game::hasLine(ped, idOf(line)); }

int newTake() { return chatter::pick(takesUsed, takes); }  // not heard in this call yet; 0: none left
void add(const std::string& line, int low, int high) {
    if (has(line)) lines.push_back({line, static_cast<std::uint64_t>(rnd::between(low, high))});
}
void add(const std::string& line) { add(line, talkplan::tuning.pauseFrom, talkplan::tuning.pauseTo); }

// The rounds of a generic call: none twice before the voice has no others.
void writeGeneric() {
    std::vector<const char*> voice, left;
    for (const char* line : kGeneric)
        if (has(line)) voice.push_back(line);
    const bool chatters = has(chatter::kName);
    if (voice.empty() && !chatters) return;
    const char* before = nullptr;
    for (int n = rnd::between(talkplan::tuning.roundsFrom, talkplan::tuning.roundsTo); n > 0; n--) {
        if (chatters && (voice.empty() || rnd::between(1, 100) <= talkplan::tuning.chatter)) {
            add(chatter::kName);
            continue;
        }
        if (left.empty()) {
            for (const char* line : voice)
                if (line != before || voice.size() == 1) left.push_back(line);
        }
        const auto i = rnd::between(0, static_cast<int>(left.size()) - 1);
        add(before = left[static_cast<std::size_t>(i)]);
        left.erase(left.begin() + i);
    }
}

// What the call is about, after the opening: a story the voice has now, or a generic call: by chance, or without a story.
void writeTopic() {
    lines.resize(opening);
    topicHeard = 0;
    story = generic ? "" : stories::pick(ped, skipped);
    if (!story.empty()) {
        topic = stories::plain(story);
        for (int p = 1; p <= 12 && has(story + "_initiate_part" + std::to_string(p)); p++) add(story + "_initiate_part" + std::to_string(p));
    } else {
        topic = "generic";
        writeGeneric();
    }
    std::uint64_t t = game::milliseconds() + (step == Step::None ? kBeforeMs : 0);
    for (std::size_t i = opening; i < lines.size(); i++) {  // the last ones left out when the drive is too short for them
        t += lines[i].pause + kLineMs;
        if (i > opening && t + kEndMs > endBy) lines.resize(i);
    }
    if (lines.size() == opening) return;
    const char* bye = story.empty() ? kGoodbyes[rnd::between(0, 1)] : kGoodbyes[0];
    add(has(bye) ? bye : bye == kGoodbyes[0] ? kGoodbyes[1] : kGoodbyes[0]);
}

void write() {
    lines.clear();
    skipped.clear();
    if (incoming) add("whats_up", 0, 300);
    else add("whats_up", 2300, 3500);  // the other end's phone rings once, then it's picked up
    opening = lines.size();
    generic = rnd::between(1, 100) <= talkplan::tuning.generic;
    writeTopic();
    if (lines.size() == opening && generic) generic = false, writeTopic();  // (a voice with stories only)
    if (lines.size() == opening) lines.clear();  // nothing to say after it
}

// The game doesn't always take the order: given again now and then. (With a phone out it would only set the state.)
void askAgain(std::uint64_t t, int state) {
    if (t < asks * kOutAgainMs) return;
    asks++;
    game::phoneOut(ped, state);
}

void quiet() {
    game::stopWalla();
    if (ring >= 0) game::stopSound(game::ringtone(ring));
    for (const auto s : {game::Sound::CallDial, game::Sound::CallRingback}) game::stopSound(s);
}

void dial(std::uint64_t t) {
    if (incoming || dialed || t < kDialAtMs) return;
    dialed = true;
    dialedAt = t;
    game::playSound(game::Sound::CallDial);
}

void raise() {  // to the ear
    quiet();
    game::phoneTo(ped, kCalling);
    again = false;
    enter(Step::Lifting);
}

void hangUp() {
    quiet();
    const game::PedStatus s = game::pedStatus(ped);
    if (connected && s.exists && !s.dead && s.seated) game::playSound(game::Sound::CallEnd);  // their thumb on the button
    connected = false;
    placeUntil = game::milliseconds() + 1000;
    game::phoneAway(ped);
    game::unloadPhone();
    status = "over, " + std::to_string(heard) + " of " + std::to_string(lines.size()) + " lines";
    game::log("call over: " + topic + ", " + std::to_string(heard) + " of " + std::to_string(lines.size()) + " lines");
    step = Step::None;
}

void next();

// The chatter's recording didn't come: there are fewer. Another one right away; with none left, a line not in this call yet.
void noSuchTake() {
    Line& line = lines[at];
    takes.missing(line.take);
    game::log("call: chatter has no recording " + std::to_string(line.take));
    line.take = 0;
    line.pause = 0;
    attempt = 0;
    if (newTake()) return enter(Step::Pausing);
    std::vector<const char*> others;
    for (const char* l : kGeneric)
        if (has(l) && std::none_of(lines.begin(), lines.end(), [&](const Line& in) { return in.name == l; })) others.push_back(l);
    if (others.empty()) return next();
    line.name = others[static_cast<std::size_t>(rnd::between(0, static_cast<int>(others.size()) - 1))];
    enter(Step::Pausing);
}

// The line at hand didn't come. A voice can lose a story it had moments ago: with none of it told yet, another topic.
void silent(const std::string& why) {
    game::log("call: " + lines[at].name + " stayed silent, " + why);
    if (story.empty() || topicHeard || at < opening) {
        next();
        if (at < lines.size()) lines[at].pause = 0;  // it's been quiet long enough
        return;
    }
    skipped.push_back(story);
    writeTopic();
    if (lines.size() == opening) return next();
    game::log("call: " + topic + " instead");
    status = topic + " instead";
    lines[at = opening].pause = 0;
    attempt = 0;
    enter(Step::Pausing);
}

void next() {
    at++;
    attempt = 0;
    enter(last || at >= lines.size() ? Step::HangingUp : Step::Pausing);
}

}  // namespace

bool can(const game::PedHandle& who) {
    if (!stories::tellable(who).empty()) return true;
    for (const char* line : kGeneric)
        if (game::hasLine(who, stories::lineId(line))) return true;
    return game::hasLine(who, chatter::kId);
}

bool on() { return step != Step::None; }
const std::string& now() { return status; }

void begin(const game::PedHandle& who, std::uint64_t leftMs, Way way) {
    ped = who;
    game::phoneSoundsAt(game::pedStatus(ped).position);
    endBy = game::milliseconds() + leftMs;
    const talkplan::Tuning& tune = talkplan::tuning;
    incoming = rnd::between(1, 100) <= tune.incoming || (tune.incoming > 0 && dialedLast >= tune.mostDialed);
    if (way != Way::Any) incoming = way == Way::In;
    dialed = connected = false;
    otherEnd = otherEnd < 0 ? rnd::between(0, walla::kVoices - 1) : (otherEnd + rnd::between(1, walla::kVoices - 1)) % walla::kVoices;
    unsaid.clear();
    otherAt = 0;
    at = 0;
    attempt = heard = 0;
    last = false;
    takesUsed.clear();
    takes = {};
    write();
    if (lines.empty()) {
        status = "nothing to say";
        game::log("call: this Ryder's voice has nothing for one");
        return;
    }
    status = topic + (incoming ? ", their phone rings" : ", dialing");
    game::log("call: " + topic + ", " + std::to_string(lines.size()) + " lines, " + (incoming ? "coming in" : "dialed") + ", " +
              std::to_string(leftMs / 1000) + " s of the drive left, the other end: " + walla::kVoiceNames[otherEnd]);
    game::unloadPhone();
    game::loadPhone(ped);
    game::log("call: " + game::phoneFacts(ped));
    if (incoming) {
        dialedLast = 0;
        ringFor = static_cast<std::uint64_t>(rnd::between(2200, 4500));  // the motif once at least
        ring = ring < 0 ? rnd::between(0, game::kRingtones - 1) : (ring + rnd::between(1, game::kRingtones - 1)) % game::kRingtones;
        game::playSound(game::ringtone(ring));
        game::log(std::string("call: ringtone: ") + kRingtoneNames[ring]);
        return enter(Step::Ringing);
    }
    dialedLast++;
    ringFor = 0;
    enter(Step::Ringing);  // (without a sound: until their phone is loaded)
}

void wrapUp() { last = true; }

void interrupt() {
    if (step == Step::Speaking) return next();  // the rest of it stays unsaid
    if (step != Step::Asked) return;
    attempt = 0;
    lines[at].pause = 0;
    enter(Step::Pausing);
}

void stop() {
    if (on()) hangUp();
}

void update(bool wait) {
    if (!on() && game::milliseconds() >= placeUntil) return;
    const game::PedStatus s = game::pedStatus(ped);
    if (s.exists) game::phoneSoundsAt(s.position);
    if (!on()) return;
    if (!s.exists || s.dead || !s.seated) return stop();
    if (wait && (step == Step::Pausing || step == Step::HangingUp)) return;
    const std::uint64_t t = game::milliseconds() - since;
    const std::string line = at < lines.size() ? lines[at].name : "";
    const std::uint32_t id = idOf(line);
    const bool chatters = line == chatter::kName;
    switch (step) {
        case Step::Ringing:  // still in the pocket
            if (last) return hangUp();
            if (!game::loadPhone(ped) && t < kLoadedMs) return;
            if (t < ringFor) return;
            game::phoneOut(ped, kLooking);
            return enter(Step::Looking);
        case Step::Looking: {
            const int state = game::phoneState(ped);
            if (last) return hangUp();
            if (state < 0) {
                if (t < kNoPhoneMs) return askAgain(t, kLooking);
                game::log("call: no phone to look at came out, straight to the ear");
                game::phoneOut(ped, kCalling);  // (it rings on)
                again = true;
                return enter(Step::Lifting);
            }
            dial(t);
            if (incoming ? t < kSeenMs : !dialed || t < dialedAt + kDialMs + kDialedMs) return;
            game::log("call: looked at the phone, state " + std::to_string(state));
            return raise();
        }
        case Step::Lifting: {
            const int state = game::phoneState(ped);
            if (last) return hangUp();
            if (state >= 0 && state != kCalling && !again && t >= kNotRaisedMs) {
                again = true;
                game::log("call: not at the ear, state " + std::to_string(state));
                game::phoneOut(ped, kCalling);
                return enter(Step::Lifting);
            }
            if ((state == kCalling || (again && state >= 0)) && t >= kLiftMs) {
                game::log("call: the phone is out, state " + std::to_string(state));
                quiet();
                if (!incoming) game::playSound(game::Sound::CallRingback);
                connected = true;
                enter(Step::Pausing);
            } else if (state < 0 && t >= kNoPhoneMs) {
                game::log("call: no phone came out, on speaker: " + game::phoneFacts(ped));
                status = topic + ", on speaker";
                enter(Step::Speaker);
            } else if (state < 0) {
                askAgain(t, kCalling);
            }
            return;
        }
        case Step::Speaker:
            if (last) return hangUp();
            dial(t);
            if (incoming ? t < kSeenMs : !dialed || t < dialedAt + kDialMs + kDialedMs) return;
            game::log("call: on speaker, phone state " + std::to_string(game::phoneState(ped)));
            quiet();
            if (!incoming) game::playSound(game::Sound::CallRingback);
            connected = true;
            return enter(Step::Pausing);
        case Step::Pausing:
            if (last) return hangUp();
            otherEndSpeaks(t);
            if (t < lines[at].pause || (game::speaking(ped) && t < lines[at].pause + 3000)) return;
            if (!has(line)) return silent("the voice no longer has it");
            if (chatters) {  // one recording: insisted on at once, or the game may refuse a line it has just played
                if (!lines[at].take && !(lines[at].take = newTake())) return next();
                taken = game::sayTo(ped, {}, id, true, lines[at].take);
                return enter(Step::Asked);
            }
            // Said to nobody here; then insisted on, as the game's scripts do; then to the driver, as the hello is.
            taken = attempt < 2 ? game::sayTo(ped, {}, id, attempt == 1) : game::sayLine(ped, id);
            enter(Step::Asked);
            return;
        case Step::Asked:
            if (game::saying(ped, id)) {
                heard++;
                if (chatters) takesUsed.push_back(lines[at].take);
                if (at >= opening && ++topicHeard == 1) stories::noteTold(story);
                status = topic + ", line " + std::to_string(at + 1) + " of " + std::to_string(lines.size());
                game::log("call: " + line + (chatters ? ", recording " + std::to_string(lines[at].take) : attempt == 0 ? "" : attempt == 1 ? " (insisted)" : " (to the driver)"));
                return enter(Step::Speaking);
            }
            if (t < (taken ? kTakenMs : kRefusedMs)) return;
            if (chatters) return noSuchTake();
            if (++attempt < 3) {
                lines[at].pause = 0;
                return enter(Step::Pausing);
            }
            return silent(taken ? "though taken" : "refused");
        case Step::Speaking:
            if (!game::saying(ped, id) || t >= kLongestMs) next();
            return;
        case Step::HangingUp:
            if (t >= kHangUpMs) hangUp();
            return;
        case Step::None: return;
    }
}

}  // namespace calls
