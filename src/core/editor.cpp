#include "editor.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

#include "guides.h"
#include "locations.h"
#include "ui.h"

namespace editor {
namespace {

using locations::Location;
using locations::Pose;

constexpr float kPickRange = 30;  // metres: the nearest stop this close becomes active
constexpr float kKeepRange = 60;  // on foot, the active stop stays active this far out: how far off its ped spawns can be
constexpr float kOtherRange = 200;  // metres: of the other stops this close, the nearest few are drawn too
constexpr std::size_t kOthers = 5;
constexpr std::size_t kMaxText = 60;
// When the file can't be read, understood or written: why, and that nothing was changed.
std::string fileError() {
    const std::string& why = locations::lastError();
    return "RydeMeEscortLocations.json could not be " + std::string(why.empty() ? "read or written" : "used: " + why) +
           ". Nothing was changed.";
}

enum class Step { Idle, Name, Types, Wealth };
Step step = Step::Idle;
Location draft;
std::string typed;
int active = -1;  // index into locations::all()

std::string trim(const std::string& s) {
    const auto a = s.find_first_not_of(' ');
    if (a == std::string::npos) return "";
    return s.substr(a, s.find_last_not_of(' ') - a + 1);
}

std::vector<std::string> typeList(const std::string& s) {
    std::vector<std::string> out;
    std::size_t start = 0;
    while (start <= s.size()) {
        std::size_t end = s.find_first_of(",;", start);
        if (end == std::string::npos) end = s.size();
        const std::string one = trim(s.substr(start, end - start));
        if (!one.empty()) out.push_back(one);
        start = end + 1;
    }
    return out;
}

// "0".."3" or "low", "med", "high", "max" in any case; -1 otherwise.
int parseWealth(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    const char* const words[] = {"low", "med", "high", "max"};
    for (int i = 0; i < 4; i++)
        if (s == words[i] || s == std::string(1, static_cast<char>('0' + i))) return i;
    return -1;
}

void removeLastCharacter(std::string& s) {
    while (!s.empty()) {
        const unsigned char c = static_cast<unsigned char>(s.back());
        s.pop_back();
        if ((c & 0xC0) != 0x80) break;  // stop at the first byte of a UTF-8 character
    }
}

float distance(const game::Position& a, const game::Position& b) {
    const float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
    return std::sqrt(x * x + y * y + z * z);
}

void beginStop() {
    draft = Location{};
    if (!game::vehiclePose(draft.stop.position, draft.stop.heading)) {
        if (!game::playerPosition(draft.stop.position) || !game::playerHeading(draft.stop.heading)) {
            game::notify("No player position yet");
            return;
        }
        game::notify("Not in a car: the stop is where you stand");
    }
    typed.clear();
    step = Step::Name;
}

void confirm() {
    if (step == Step::Name) {
        draft.name = trim(typed);
        if (draft.name.empty()) return;  // a location needs a name
        step = Step::Types;
    } else if (step == Step::Types) {
        draft.types = typeList(typed);
        step = Step::Wealth;
    } else {
        draft.wealth = parseWealth(trim(typed));
        if (draft.wealth < 0) {
            game::notify("Wealth is 0-3, or low, med, high, max");
        } else if (!locations::add(draft)) {
            game::notify(fileError());  // the box stays open: fix the file, press Enter again
            return;
        } else {
            active = static_cast<int>(locations::all().size()) - 1;
            game::notify("Saved stop: " + draft.name);
            step = Step::Idle;
        }
    }
    typed.clear();
}

void addSpawn() {
    if (active < 0) return game::notify("No stop nearby. Press Page Up in your car first.");
    game::Position car;
    float carHeading;
    if (game::vehiclePose(car, carHeading)) return game::notify("Get out of the car to add a ped spawn");
    Pose spawn;
    if (!game::playerPosition(spawn.position) || !game::playerHeading(spawn.heading)) return;
    if (!locations::addSpawn(locations::all()[active], spawn)) return game::notify(fileError());
    game::notify("Ped spawn added");
}

void undo() {
    if (active < 0 || locations::all()[active].pedSpawns.empty()) return game::notify("No ped spawn to remove");
    if (!locations::removeLastSpawn(locations::all()[active])) return game::notify(fileError());
    game::notify("Removed the last ped spawn");
}

}  // namespace

void start() {
    step = Step::Idle;
    active = -1;
    if (!locations::load()) game::notify(locations::loadProblem());
}

bool typing() { return step != Step::Idle; }

void update() {
    game::Position here, car;
    float heading;
    if (!game::playerPosition(here)) return;
    const auto& all = locations::all();
    if (active >= static_cast<int>(all.size())) active = -1;
    // On foot, stick with the current stop while walking around its spawn points.
    if (active >= 0 && !game::vehiclePose(car, heading) && distance(here, all[active].stop.position) <= kKeepRange) return;
    active = -1;
    float best = kPickRange;
    for (std::size_t i = 0; i < all.size(); i++) {
        const float d = distance(here, all[i].stop.position);
        if (d <= best) {
            best = d;
            active = static_cast<int>(i);
        }
    }
}

void handle(const game::Input& in) {
    if (step == Step::Idle) {
        if (in.kind == game::Input::NewStopKey) beginStop();
        if (in.kind == game::Input::AddSpawnKey) addSpawn();
        if (in.kind == game::Input::UndoKey) undo();
        return;
    }
    switch (in.kind) {
        case game::Input::Text:
            if (typed.size() + in.text.size() <= kMaxText) typed += in.text;
            break;
        case game::Input::Backspace: removeLastCharacter(typed); break;
        case game::Input::Enter: confirm(); break;
        case game::Input::Cancel:
            step = Step::Idle;
            game::notify("Not saved");
            break;
        default: break;
    }
}

void addDebugLines(ui::DebugSection& section) {
    section.title = "Stops";
    section.rows.push_back({"Saved", std::to_string(locations::all().size()) + (locations::usingBuiltIn() ? " (built in)" : " (json file)")});
    if (active >= 0) {
        const Location& l = locations::all()[active];
        std::string name = l.name;
        for (int extra = static_cast<int>(name.size()) - 24; extra > 0; extra--) removeLastCharacter(name);
        section.rows.push_back({"Active", name});
        section.rows.push_back({"Min. wealth", std::string(locations::wealthName(l.wealth)) + " / " +
                                              std::to_string(l.pedSpawns.size()) + " spawns"});
    } else {
        section.rows.push_back({"Active", "none"});
    }
    section.rows.push_back({"PgUp stop   PgDn spawn   Home undo", ""});
}

// Colours and opacities: the active stop at 50%, the others at 15%.
void drawWorld() {
    constexpr std::uint32_t kStop = 0xFF00FF80, kSpawn = 0x00FFFF80, kRange = 0xFFFF0080, kOther = 0xC0C0C026;
    constexpr float kLine = 0.003f, kThin = 0.002f, kText = 0.017f;
    constexpr guides::Post kStopPost{1.5f, 2, 20, kLine, kText}, kSpawnPost{0.5f, 1, 12, kThin, kText};
    // A saved stop is the middle of a car, a saved spawn that of a person: this far above the ground.
    constexpr float kCarAbove = 0.5f, kPedAbove = 1;
    const auto ground = [](const Pose& p, float above) {
        return game::Position{p.position.x, p.position.y, p.position.z - above};
    };
    game::Position here;
    if (!game::playerPosition(here)) return;
    const auto& all = locations::all();

    std::vector<std::pair<float, std::size_t>> others;
    for (std::size_t i = 0; i < all.size(); i++) {
        const float d = distance(here, all[i].stop.position);
        if (d <= kOtherRange && static_cast<int>(i) != active) others.push_back({d, i});
    }
    std::sort(others.begin(), others.end());
    if (others.size() > kOthers) others.resize(kOthers);
    for (const auto& [d, i] : others) guides::post(ground(all[i].stop, kCarAbove), kStopPost, all[i].name, kOther);

    if (active < 0 || active >= static_cast<int>(all.size())) return;
    const Location& l = all[active];
    const game::Position stop = ground(l.stop, kCarAbove);
    guides::path(guides::ring(stop, kKeepRange, 72), kThin, kRange);
    guides::post(stop, kStopPost, l.name, kStop, l.line ? "line " + std::to_string(l.line) : "");
    for (std::size_t i = 0; i < l.pedSpawns.size(); i++) {
        const game::Position foot = ground(l.pedSpawns[i], kPedAbove);
        guides::post(foot, kSpawnPost, std::to_string(i + 1), kSpawn);
        guides::arrow(foot, l.pedSpawns[i].heading, 1.2f, kThin, kSpawn);  // the way the ped faces
    }
}

void draw() {
    const char* const next = "Enter: next    Esc: cancel";
    if (step == Step::Name) ui::inputBox("Location name", typed, next);
    if (step == Step::Types) ui::inputBox("Location type(s), separated by commas", typed, next);
    if (step == Step::Wealth) ui::inputBox("Wealth level: 0-3, or low, med, high, max", typed, "Enter: save    Esc: cancel");
}

}  // namespace editor
