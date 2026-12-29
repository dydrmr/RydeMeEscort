#include "locations.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <utility>

#include <cmath>

#include "builtin_locations.h"
#include "nlohmann/json.hpp"

namespace locations {
namespace {

using json = nlohmann::ordered_json;
const char* const kFile = "RydeMeEscortLocations.json";
std::vector<Location> list;
bool builtIn = false;  // `list` is the one built into the .asi, not the file's
int changes = 0;  // bumped whenever the list is replaced: dispatch rebuilds its index
std::string g_error;  // why the last load or write failed

double rounded(float v, double scale) { return std::round(v * scale) / scale; }

json toJson(const Pose& p) {
    return {{"x", rounded(p.position.x, 1000)},
            {"y", rounded(p.position.y, 1000)},
            {"z", rounded(p.position.z, 1000)},
            {"heading", rounded(p.heading, 10000)}};
}

Pose poseFrom(const json& j) {
    return {{j.at("x").get<float>(), j.at("y").get<float>(), j.at("z").get<float>()}, j.at("heading").get<float>()};
}

// The line of each location's name (without one: of its opening brace), in order. TEXT is a file that parsed.
std::vector<int> linesOf(const std::string& text) {
    std::vector<int> out;
    int line = 1, depth = 0;       // a location's own fields are at depth 3: { "locations": [ { here
    std::string word, key;         // the last string, and the last one at depth 1 that was a key
    bool named = false;
    for (std::size_t i = 0; i < text.size(); i++) {
        const char c = text[i];
        if (c == '\n') line++;
        else if (c == '"') {
            const std::size_t from = i + 1;
            for (i = from; i < text.size() && text[i] != '"'; i++)
                if (text[i] == '\\') i++;
            word = text.substr(from, i - from);
        } else if (c == ':') {
            if (depth == 1) key = word;
            if (depth == 3 && key == "locations" && word == "name" && !named && !out.empty()) named = true, out.back() = line;
        } else if (c == '{' || c == '[') {
            if (++depth == 3 && key == "locations") named = false, out.push_back(line);
        } else if (c == '}' || c == ']') {
            depth--;
        }
    }
    return out;
}

void setLines(std::vector<Location>& in, const std::string& text) {
    const std::vector<int> lines = linesOf(text);
    for (std::size_t i = 0; i < in.size(); i++) in[i].line = lines.size() == in.size() ? lines[i] : 0;
}

bool write(const std::vector<Location>& next) {
    json items = json::array();
    for (const auto& l : next) {
        json spawns = json::array();
        for (const auto& s : l.pedSpawns) spawns.push_back(toJson(s));
        json item = {{"name", l.name}};
        item["types"] = l.types;
        item["wealth"] = l.wealth;
        item["stop"] = toJson(l.stop);
        item["pedSpawns"] = spawns;
        items.push_back(item);
    }
    const json root = {{"version", 1}, {"locations", items}};
    const std::string text = root.dump(2, ' ', false, json::error_handler_t::replace) + "\n";
    if (!game::writeFile(kFile, text)) {
        g_error = "the file can't be written (is it open in another program, or read-only?)";
        return false;
    }
    list = next;
    builtIn = false;  // from now on there is a file
    setLines(list, text);
    ++changes;
    return true;
}

// The same place after a re-read: same name and stop.
Location* find(std::vector<Location>& in, const Location& wanted) {
    for (auto& l : in)
        if (l.name == wanted.name && std::fabs(l.stop.position.x - wanted.stop.position.x) < 0.01f &&
            std::fabs(l.stop.position.y - wanted.stop.position.y) < 0.01f)
            return &l;
    return nullptr;
}

}  // namespace

int passengerWealth(int minimum, int roll) {
    static const int kShare[4] = {35, 35, 20, 10};
    const int from = std::clamp(minimum, 0, 3);
    int total = 0;
    for (int w = from; w <= 3; w++) total += kShare[w];
    int at = std::clamp(roll, 0, 999) * total / 1000;
    for (int w = from; w <= 3; w++) {
        if (at < kShare[w]) return w;
        at -= kShare[w];
    }
    return 3;
}

const char* wealthName(int wealth) {
    static const char* const names[] = {"Low", "Med", "High", "Max"};
    return wealth >= 0 && wealth <= 3 ? names[wealth] : "?";
}

const std::vector<Location>& all() { return list; }
int version() { return changes; }

std::string withoutSpots() {
    std::string out;
    int count = 0;
    for (const Location& l : list) {
        if (!l.pedSpawns.empty()) continue;
        char at[64];
        std::snprintf(at, sizeof(at), " (%.2f, %.2f, %.2f)", l.stop.position.x, l.stop.position.y, l.stop.position.z);
        out += (count++ ? "; " : "") + l.name + at;
    }
    return count ? std::to_string(count) + " without passenger spots: " + out : "";
}

const std::string& lastError() { return g_error; }

// nlohmann's message without its tag: "[json.exception.parse_error.101] parse error at line 4, column 3: syntax
// error ..." -> "line 4, column 3: syntax error ...".
static std::string plain(const std::string& what) {
    std::string out = what;
    if (!out.empty() && out[0] == '[') {
        const auto end = out.find("] ");
        if (end != std::string::npos) out.erase(0, end + 2);
    }
    for (const char* lead : {"parse error at ", "parse error: "})
        if (out.rfind(lead, 0) == 0) out.erase(0, std::strlen(lead));
    return out;
}

namespace {

// The locations in TEXT. Throws nlohmann's exceptions; INDEX is then the location it stopped at, from 1 (0: before the first).
std::vector<Location> parsed(const std::string& text, std::size_t& index) {
    const json root = json::parse(text);
    std::vector<Location> out;
    for (const auto& j : root.at("locations")) {
        index++;
        Location l;
        l.name = j.at("name").get<std::string>();
        l.types = j.value("types", std::vector<std::string>{});  // optional in hand-written files
        l.wealth = j.value("wealth", 1);
        l.stop = poseFrom(j.at("stop"));
        for (const auto& s : j.value("pedSpawns", json::array())) l.pedSpawns.push_back(poseFrom(s));
        out.push_back(l);
    }
    return out;
}

const std::vector<Location>& builtInList() {
    static const std::vector<Location> built = [] {
        std::size_t index = 0;
        try {
            return parsed(builtInText(), index);
        } catch (const json::exception& e) {  // tools/embed-locations.py checks them, so never
            game::log(std::string("the built-in locations can't be used: ") + e.what());
            return std::vector<Location>{};
        }
    }();
    return built;
}

void useBuiltIn() {
    if (builtIn) return;  // already in use
    list = builtInList();
    builtIn = true;
    ++changes;
}

// The player's file, or the built-in list when there is none. False, with the list left as it is, when the file can't be used.
bool refresh() {
    std::string text;
    g_error.clear();
    const game::Read result = game::readFile(kFile, text);
    if (result == game::Read::Missing) {
        useBuiltIn();
        return true;
    }
    if (result != game::Read::Ok) {
        g_error = "the file can't be opened (is it open in another program?)";
        return false;
    }
    std::size_t index = 0;
    try {
        std::vector<Location> next = parsed(text, index);
        setLines(next, text);
        list = std::move(next);
        builtIn = false;
        ++changes;
        return true;
    } catch (const json::parse_error& e) {  // a mistake in the JSON itself: where it is
        g_error = plain(e.what());
        return false;  // never write over a file we don't understand
    } catch (const json::exception& e) {  // valid JSON, but a location lacks a field or has the wrong kind of value
        g_error = (index ? "location " + std::to_string(index) + ": " : std::string()) + plain(e.what());
        return false;
    }
}

}  // namespace

bool usingBuiltIn() { return builtIn; }
std::size_t builtInCount() { return builtInList().size(); }

bool load() {
    if (refresh()) return true;
    useBuiltIn();
    return false;
}

std::string loadProblem() {
    return std::string(kFile) + " can't be used: " + g_error + ". Using the " + std::to_string(list.size()) + " built-in locations instead.";
}

bool add(const Location& location) {
    if (!refresh()) return false;
    std::vector<Location> next = list;
    next.push_back(location);
    return write(next);
}

bool addSpawn(const Location& to, const Pose& spawn) {
    const Location wanted = to;  // `to` may point into the list that load() replaces
    if (!refresh()) return false;
    std::vector<Location> next = list;
    Location* l = find(next, wanted);
    if (!l) return false;
    l->pedSpawns.push_back(spawn);
    return write(next);
}

bool removeLastSpawn(const Location& from) {
    const Location wanted = from;
    if (!refresh()) return false;
    std::vector<Location> next = list;
    Location* l = find(next, wanted);
    if (!l || l->pedSpawns.empty()) return false;
    l->pedSpawns.pop_back();
    return write(next);
}

}  // namespace locations
