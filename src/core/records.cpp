#include "records.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "nlohmann/json.hpp"

namespace records {
namespace {

using json = nlohmann::json;
const char* const kFile = "RydeMeEscort.json";
const char* const kBackup = "RydeMeEscort.json.bak";
const char* const kRideLog = "RydeMeRides.csv";
constexpr int kVersion = 1;

std::map<std::string, Character> g_characters;
bool g_backedUp = false;
bool g_backupThere = false;  // a .bak of this session, to go after a good save
bool g_rideLog = false;

json letters(const std::vector<mail::Mail>& list) {
    json out = json::array();
    for (const mail::Mail& m : list)
        out.push_back({{"id", m.id}, {"kind", m.kind}, {"sent", m.sent}, {"read", m.read}, {"words", m.words}});
    return out;
}

json mailToJson(const mail::Box& b) {
    json j;
    j["started"] = b.started;
    j["graceOver"] = b.graceOver;
    if (b.premiumSent) j["premiumSent"] = true;
    j["warned"] = b.warned;
    j["graceWarnings"] = b.graceWarnings;
    j["mails"] = letters(b.mails);
    j["queue"] = letters(b.queue);
    j["nextId"] = b.nextId;
    j["lastExtra"] = b.lastExtra;
    j["nextCompanyAt"] = b.nextCompanyAt;
    j["companySent"] = b.companySent;
    j["week"] = {{"start", b.week.start}, {"rydes", b.week.rydes}, {"fares", b.week.fares}, {"tips", b.week.tips},
                 {"rated", b.week.rated}, {"stars", b.week.stars}, {"days", b.week.days}};
    return j;
}

mail::Box mailFromJson(const json& j) {
    mail::Box b;
    const auto num = [](const json& o, const char* k) { return o.contains(k) && o[k].is_number_integer() ? o[k].get<long long>() : 0LL; };
    const auto yes = [](const json& o, const char* k) { return o.contains(k) && o[k].is_boolean() && o[k].get<bool>(); };
    const auto read = [&](const char* key, std::vector<mail::Mail>& out) {
        if (!j.contains(key) || !j[key].is_array()) return;
        for (const json& o : j[key]) {
            if (!o.is_object() || !o.contains("kind") || !o["kind"].is_string()) continue;
            mail::Mail m;
            m.id = num(o, "id");
            m.kind = o["kind"].get<std::string>();
            m.sent = num(o, "sent");
            m.read = yes(o, "read");
            if (o.contains("words") && o["words"].is_object())
                for (const auto& [k, v] : o["words"].items())
                    if (v.is_string()) m.words[k] = v.get<std::string>();
            b.nextId = std::max(b.nextId, m.id + 1);
            out.push_back(m);
        }
    };
    b.started = yes(j, "started");
    b.graceOver = yes(j, "graceOver");
    b.premiumSent = yes(j, "premiumSent");
    b.warned = yes(j, "warned");
    b.graceWarnings = static_cast<int>(num(j, "graceWarnings"));
    read("mails", b.mails);
    read("queue", b.queue);
    b.nextId = std::max(b.nextId, num(j, "nextId"));
    b.lastExtra = num(j, "lastExtra");
    b.nextCompanyAt = num(j, "nextCompanyAt");
    if (j.contains("companySent") && j["companySent"].is_array())
        for (const json& k : j["companySent"])
            if (k.is_string()) b.companySent.push_back(k.get<std::string>());
    if (j.contains("week") && j["week"].is_object()) {
        const json& w = j["week"];
        b.week.start = num(w, "start");
        b.week.rydes = num(w, "rydes");
        b.week.fares = num(w, "fares");
        b.week.tips = num(w, "tips");
        b.week.rated = num(w, "rated");
        b.week.stars = num(w, "stars");
        if (w.contains("days") && w["days"].is_array())
            for (std::size_t i = 0; i < 7 && i < w["days"].size(); i++)
                if (w["days"][i].is_number_integer()) b.week.days[i] = w["days"][i].get<long long>();
    }
    return b;
}

json toJson(const Character& c) {
    json j;
    j["rydes"] = c.rydes;
    j["minutes"] = c.minutes;
    j["metres"] = c.metres;
    j["fares"] = c.fares;
    j["surge"] = c.surge;
    j["premium"] = c.premium;
    j["fees"] = c.fees;
    j["tipsCash"] = c.tipsCash;
    j["tipsBuckMe"] = c.tipsBuckMe;
    j["faresCash"] = c.faresCash;
    j["faresBuckMe"] = c.faresBuckMe;
    j["bestTip"] = c.bestTip;
    j["longestMinutes"] = c.longestMinutes;
    j["cancelled"] = c.cancelled;
    j["suspensions"] = c.suspensions;
    j["stars"] = c.stars;
    j["window"] = c.window;
    j["suspendedUntil"] = c.suspendedUntil;
    j["strikes"] = c.strikes;
    if (c.terminated) j["terminated"] = true;
    j["mail"] = mailToJson(c.mail);
    if (c.appOnPhone >= 0) j["appOnPhone"] = c.appOnPhone == 1;
    if (c.onboarded) j["onboarded"] = true;
    if (c.lastRank > 0) j["rank"] = {{"city", c.rankCity}, {"rank", c.lastRank}};
    {
        const promos::Book& b = c.promos;
        json active = json::array();
        for (const promos::Promo& p : b.active)
            active.push_back({{"id", p.id}, {"kind", promos::kindName(p.kind)}, {"area", p.area}, {"target", p.target},
                              {"progress", p.progress}, {"reward", p.reward}, {"endsAt", p.endsAt}, {"flavour", p.flavour}});
        j["promotions"] = {{"active", active}, {"first", b.first}, {"nextAt", b.nextAt}, {"nextId", b.nextId},
                           {"earned", b.earned}, {"earnedDollars", b.earnedDollars}};
    }
    json recent = json::array();
    for (const Ride& r : c.recent)
        recent.push_back({{"when", r.when}, {"from", r.from}, {"to", r.to}, {"review", r.review}, {"fare", r.fare},
                          {"tip", r.tip}, {"stars", r.stars}, {"minutes", r.minutes}, {"rider", r.rider}, {"surge", r.surge},
                          {"premium", r.premium}, {"fees", r.fees}, {"metres", r.metres}, {"tipInCash", r.tipInCash}});
    j["recent"] = recent;
    json days = json::array();  // [day, rydes, fares, tips, bonuses]
    for (const Day& d : c.days) days.push_back({d.day, d.rydes, d.fares, d.tips, d.bonuses});
    j["days"] = days;
    json areas = json::object();
    for (const auto& [name, e] : c.areas) areas[name] = {e.rydes, e.dollars};
    j["areas"] = areas;
    json hours = json::array();  // [rydes, dollars] for each hour of the week
    for (const Earned& e : c.hours) hours.push_back({e.rydes, e.dollars});
    j["hours"] = hours;
    return j;
}

// The takings of day DAY, made on first use; days a week or more from it are dropped.
Day& dayIn(Character& c, long long day) {
    c.days.erase(std::remove_if(c.days.begin(), c.days.end(), [&](const Day& d) { return std::llabs(d.day - day) >= kDays; }),
                 c.days.end());
    for (Day& d : c.days)
        if (d.day == day) return d;
    c.days.push_back({day});
    return c.days.back();
}

void count(Day& d, int fare, int tip) { d.rydes++, d.fares += fare, d.tips += tip; }

Character fromJson(const json& j) {
    Character c;
    const auto num = [&](const char* key) { return j.contains(key) && j[key].is_number() ? j[key].get<long long>() : 0LL; };
    c.rydes = num("rydes");
    c.minutes = num("minutes");
    c.metres = num("metres");
    c.fares = num("fares");
    c.surge = num("surge");
    c.premium = num("premium");
    c.fees = num("fees");
    c.tipsCash = num("tipsCash");
    c.tipsBuckMe = num("tipsBuckMe");
    c.faresCash = num("faresCash");
    c.faresBuckMe = num("faresBuckMe");
    c.bestTip = num("bestTip");
    c.longestMinutes = num("longestMinutes");
    c.cancelled = num("cancelled");
    c.suspensions = num("suspensions");
    c.suspendedUntil = num("suspendedUntil");
    c.strikes = static_cast<int>(num("strikes"));
    c.terminated = j.contains("terminated") && j["terminated"].is_boolean() && j["terminated"].get<bool>();
    if (j.contains("mail") && j["mail"].is_object()) c.mail = mailFromJson(j["mail"]);
    if (j.contains("promotions") && j["promotions"].is_object()) {
        const json& pj = j["promotions"];
        const auto n = [&](const json& o, const char* k) { return o.contains(k) && o[k].is_number_integer() ? o[k].get<long long>() : 0LL; };
        promos::Book& b = c.promos;
        b.first = static_cast<int>(n(pj, "first"));
        b.nextAt = n(pj, "nextAt");
        b.nextId = std::max(1LL, n(pj, "nextId"));
        b.earned = n(pj, "earned");
        b.earnedDollars = n(pj, "earnedDollars");
        if (pj.contains("active") && pj["active"].is_array())
            for (const json& a : pj["active"]) {
                promos::Promo p;
                if (!a.is_object() || !a.contains("kind") || !a["kind"].is_string() || !promos::kindFrom(a["kind"].get<std::string>(), p.kind))
                    continue;
                p.id = n(a, "id");
                if (a.contains("area") && a["area"].is_string()) p.area = a["area"].get<std::string>();
                p.target = std::max(1, static_cast<int>(n(a, "target")));
                p.progress = static_cast<int>(n(a, "progress"));
                p.reward = static_cast<int>(n(a, "reward"));
                p.endsAt = n(a, "endsAt");
                p.flavour = static_cast<int>(n(a, "flavour"));
                b.active.push_back(p);
            }
    }
    if (j.contains("rank") && j["rank"].is_object() && j["rank"].contains("city") && j["rank"]["city"].is_string() &&
        j["rank"].contains("rank") && j["rank"]["rank"].is_number_integer())
        c.rankCity = j["rank"]["city"].get<std::string>(), c.lastRank = j["rank"]["rank"].get<int>();
    c.onboarded = j.contains("onboarded") && j["onboarded"].is_boolean() && j["onboarded"].get<bool>();
    if (j.contains("appOnPhone") && j["appOnPhone"].is_boolean()) c.appOnPhone = j["appOnPhone"].get<bool>() ? 1 : 0;
    if (j.contains("stars") && j["stars"].is_array())
        for (std::size_t i = 0; i < 5 && i < j["stars"].size(); i++) c.stars[i] = j["stars"][i].get<long long>();
    if (j.contains("window") && j["window"].is_string()) {
        for (char ch : j["window"].get<std::string>())
            if (ch >= '1' && ch <= '5') c.window += ch;
        if (c.window.size() > kWindow) c.window.erase(0, c.window.size() - kWindow);
    }
    if (j.contains("recent") && j["recent"].is_array())
        for (const json& r : j["recent"]) {
            Ride ride;
            ride.when = r.value("when", "");
            ride.from = r.value("from", "");
            ride.to = r.value("to", "");
            ride.review = r.value("review", "");
            ride.fare = r.value("fare", 0);
            ride.tip = r.value("tip", 0);
            ride.stars = r.value("stars", 0);
            ride.minutes = r.value("minutes", 0);
            ride.rider = r.value("rider", "");
            ride.surge = r.value("surge", 0);
            ride.premium = r.value("premium", 0);
            ride.fees = r.value("fees", 0);
            ride.metres = r.value("metres", 0LL);
            ride.tipInCash = r.value("tipInCash", -1);
            c.recent.push_back(ride);
        }
    if (c.recent.size() > kRecent) c.recent.erase(c.recent.begin(), c.recent.end() - kRecent);
    if (j.contains("days") && j["days"].is_array()) {
        for (const json& d : j["days"])
            if (d.is_array() && d.size() == 5)
                c.days.push_back({d[0].get<long long>(), d[1].get<long long>(), d[2].get<long long>(), d[3].get<long long>(), d[4].get<long long>()});
    } else {  // a file from before the days were kept: from the rydes in detail (their bonuses aren't known)
        for (const Ride& r : c.recent) {
            const long long at = whenMinutes(r.when);
            if (at >= 0) count(dayIn(c, dayOf(at)), r.fare, r.tip);
        }
    }
    if (j.contains("areas") && j["areas"].is_object())
        for (const auto& [name, e] : j["areas"].items())
            if (e.is_array() && e.size() == 2) c.areas[name] = {e[0].get<long long>(), e[1].get<long long>()};
    if (j.contains("hours") && j["hours"].is_array())
        for (std::size_t i = 0; i < 168 && i < j["hours"].size(); i++)
            if (j["hours"][i].is_array() && j["hours"][i].size() == 2)
                c.hours[i] = {j["hours"][i][0].get<long long>(), j["hours"][i][1].get<long long>()};
    return c;
}

std::string csvField(const std::string& s) {
    std::string out = "\"";
    for (char ch : s) out += ch == '"' ? std::string("\"\"") : std::string(1, ch);
    return out + "\"";
}

}  // namespace

std::string characterKey() {
    const std::string who = game::playerCharacter();
    if (who == "Jason") return "jason";
    if (who == "Lucia") return "lucia";
    return "other";
}

std::string fullName(const std::string& key) {
    if (key == "jason") return "Jason Duval";
    if (key == "lucia") return "Lucia Caminos";
    return "";
}

Character& current() { return g_characters[characterKey()]; }

void load() {
    g_characters.clear();
    std::string text;
    if (game::readFile(kFile, text) != game::Read::Ok) return;
    try {
        const json root = json::parse(text);
        if (root.contains("characters") && root["characters"].is_object())
            for (const auto& [key, j] : root["characters"].items()) g_characters[key] = fromJson(j);
        game::deleteFile(kBackup);  // left by an earlier version or a save that failed: the file itself is fine
    } catch (const json::exception& e) {
        // A file we can't read is never written over: set it aside and start fresh beside it.
        game::log(std::string("RydeMeEscort.json can't be read (") + e.what() + "): kept as RydeMeEscort.json.unreadable");
        game::writeFile("RydeMeEscort.json.unreadable", text);
        g_characters.clear();
        g_backedUp = true;  // that copy is the backup; an older .bak stays as it is
    }
}

bool save() {
    if (!g_backedUp) {  // once a session: the file as it was, before this session's first change
        std::string before;
        if (game::readFile(kFile, before) == game::Read::Ok && !before.empty()) g_backupThere = game::writeFile(kBackup, before);
        g_backedUp = true;
    }
    json root;
    root["version"] = kVersion;
    root["characters"] = json::object();
    for (const auto& [key, c] : g_characters) root["characters"][key] = toJson(c);
    const std::string text = root.dump(1, ' ', false, json::error_handler_t::replace) + "\n";
    if (!game::writeFile(kFile, text)) {
        game::log("could not save RydeMeEscort.json");
        return false;
    }
    if (g_backupThere) {  // gone once the new file is known to be on the disk
        std::string back;
        if (game::readFile(kFile, back) == game::Read::Ok && back == text) {
            game::deleteFile(kBackup);
            g_backupThere = false;
        }
    }
    return true;
}

void setRideLog(bool on) { g_rideLog = on; }

long long gameMinutes(const game::ClockDate& d) {
    // Days from 2000-01-01 (the month is 0-based, as the game gives it), then minutes.
    int y = d.year, m = d.month + 1;
    if (m <= 2) y--, m += 12;
    const long long days = 365LL * y + y / 4 - y / 100 + y / 400 + (153 * (m - 3) + 2) / 5 + d.day - 730426LL;
    return (days * 24 + d.hours) * 60 + d.minutes;
}

long long dayOf(long long minutes) { return minutes / (24 * 60); }

long long whenMinutes(const std::string& when) {
    game::ClockDate d{};
    if (std::sscanf(when.c_str(), "%d-%d-%d %d:%d", &d.year, &d.month, &d.day, &d.hours, &d.minutes) != 5) return -1;
    if (d.month < 1 || d.month > 12) return -1;
    d.month--;
    return gameMinutes(d);
}

float rating(const Character& c) {
    if (c.window.empty()) return 5.0f;
    int sum = 0;
    for (char ch : c.window) sum += ch - '0';
    return static_cast<float>(sum) / static_cast<float>(c.window.size());
}

float tone(float r) { return std::clamp((r - 4.5f) / 0.5f, -1.0f, 1.0f); }

float acceptance(float t, int wealth, bool airportOrCruise) {
    float a = 1;
    switch (std::clamp(wealth, 0, 3)) {
        case 0: a = t > 0 ? 1 - 0.5f * t : 1; break;    // the well-rated see half as many of the poorest at 5.0
        case 1: a = t > 0 ? 1 - 0.15f * t : 1; break;
        case 2: a = t < 0 ? 1 + 0.3f * t : 1; break;    // the badly rated see fewer of the well-off
        case 3: a = t < 0 ? 1 + 0.6f * t : 1; break;
    }
    if (airportOrCruise && t < 0) a *= 1 + 0.5f * t;  // and fewer airport and cruise trips
    return a;
}

float waitFactor(float r) {
    if (r >= 4.9f) return 0.85f;
    if (r >= 4.5f) return 1.0f - 0.15f * (r - 4.5f) / 0.4f;
    return std::min(1.3f, 1.0f + 0.3f * (4.5f - r) / 0.5f);
}

float generosity(float t) { return 1 + 0.1f * t; }

bool suspended(const Character& c, long long now) { return c.suspendedUntil > 0 && now < c.suspendedUntil; }

const char* graceWarning(Character& c, bool suspend) {
    const int rated = static_cast<int>(c.window.size());
    if (rated >= kMinRated) return nullptr;
    int& sent = c.mail.graceWarnings;
    if (sent < 2 && rated >= kGraceLastFrom && rating(c) < kSuspendBelow) {
        sent = 2;
        return suspend ? "gracelast" : "gracelastlenient";
    }
    if (sent < 1 && rated >= kGraceWarnFrom && rating(c) < kWarnBelow) {
        sent = 1;
        return "gracewarning";
    }
    return nullptr;
}

bool reinstate(Character& c, long long now) {
    if (c.suspendedUntil <= 0 || now < c.suspendedUntil) return false;
    c.suspendedUntil = 0;
    c.window.clear();  // a fresh start: the rating shows 5.00 again
    c.mail.graceWarnings = 0;  // and a grace period of its own
    if (c.terminated) c.terminated = false, c.strikes = 0;  // rehired: none of the suspensions held against them
    save();
    return true;
}

Standing addRide(const RideResult& r, long long now, bool suspend) {
    Character& c = current();
    c.rydes++;
    c.minutes += r.minutes;
    c.metres += r.metres;
    c.fares += r.fare;
    c.surge += r.surge;
    c.premium += r.premium;
    c.fees += r.fees;
    (r.fareInCash ? c.faresCash : c.faresBuckMe) += r.fare;
    (r.tipInCash ? c.tipsCash : c.tipsBuckMe) += r.tip;
    c.bestTip = std::max<long long>(c.bestTip, r.tip);
    c.longestMinutes = std::max<long long>(c.longestMinutes, r.minutes);
    if (r.stars >= 1 && r.stars <= 5) {
        c.stars[static_cast<std::size_t>(r.stars - 1)]++;
        c.window += static_cast<char>('0' + r.stars);
        if (c.window.size() > kWindow) c.window.erase(0, c.window.size() - kWindow);
    }
    // The detail of the last few, by place and by hour.
    const game::ClockDate d = game::clockDate();
    char when[32];
    std::snprintf(when, sizeof when, "%04d-%02d-%02d %02d:%02d", d.year, d.month + 1, d.day, d.hours, d.minutes);
    c.recent.push_back({when, r.from, r.to, r.review, r.fare, r.tip, r.stars, r.minutes, r.rider, r.surge, r.premium, r.fees,
                        r.metres, r.tipInCash ? 1 : 0});
    if (c.recent.size() > kRecent) c.recent.erase(c.recent.begin());
    count(dayIn(c, dayOf(gameMinutes(d))), r.fare, r.tip);
    if (!r.area.empty()) {
        Earned& e = c.areas[r.area];
        e.rydes++;
        e.dollars += r.fare + r.tip;
    }
    const int hour = std::clamp(d.weekday, 0, 6) * 24 + std::clamp(d.hours, 0, 23);
    c.hours[static_cast<std::size_t>(hour)].rydes++;
    c.hours[static_cast<std::size_t>(hour)].dollars += r.fare + r.tip;
    // The standing that follows.
    Standing standing = Standing::Fine;
    const float now_rating = rating(c);
    if (static_cast<int>(c.window.size()) >= kMinRated) {
        if (suspend && now_rating < kSuspendBelow) {
            standing = Standing::Suspended;
            c.suspensions++;
            c.suspendedUntil = now + 24 * 60;  // a game day
            if (++c.strikes >= kStrikes) {
                standing = Standing::Terminated;
                c.terminated = true;
                c.suspendedUntil = now + kTerminatedDays * 24 * 60;
            }
        } else if (now_rating < kWarnBelow) {
            standing = Standing::Warned;
        }
    }
    save();
    if (g_rideLog) {
        const std::string line = std::string(when) + "," + characterKey() + "," + csvField(r.from) + "," + csvField(r.to) +
                                 "," + std::to_string(r.fare) + "," + std::to_string(r.surge) + "," + std::to_string(r.fees) +
                                 "," + std::to_string(r.tip) + "," + std::to_string(r.stars) + "," +
                                 std::to_string(r.minutes) + "," + csvField(r.review) + "\n";
        if (!game::appendFile(kRideLog, line, "when,character,from,to,fare,surge,fees,tip,stars,minutes,review\n"))
            game::log("could not add to RydeMeRides.csv");
    }
    return standing;
}

void addBonus(long long dollars) { dayIn(current(), dayOf(gameMinutes(game::clockDate()))).bonuses += dollars; }

void addCancelled() {
    current().cancelled++;
    save();
}

}  // namespace records
