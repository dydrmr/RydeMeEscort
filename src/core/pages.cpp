#include "pages.h"

#include <algorithm>
#include <cstdio>

#include "hud.h"

namespace pages {
namespace {

const char* const kDays[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
const char* const kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

std::string timeText(int h, int m, bool clock12h) {
    char t[16];
    if (clock12h) std::snprintf(t, sizeof t, "%d:%02d %s", (h + 11) % 12 + 1, m, h < 12 ? "am" : "pm");
    else std::snprintf(t, sizeof t, "%02d:%02d", h, m);
    return t;
}

// The weekday BACK days ago, "Fri".
std::string weekday(const game::ClockDate& today, long long back) {
    return std::string(kDays[((today.weekday - back) % 7 + 7) % 7]).substr(0, 3);
}

// "Today 22:14", "Fri 22:14", "9 Dec 22:14".
std::string whenText(const std::string& when, const Look& look) {
    const long long at = records::whenMinutes(when);
    if (at < 0) return when;
    int month = 1, day = 1;
    std::sscanf(when.c_str(), "%*d-%d-%d", &month, &day);
    const long long back = records::dayOf(records::gameMinutes(look.today)) - records::dayOf(at);
    const std::string date = back == 0 ? "Today" : back > 0 && back < 7 ? weekday(look.today, back)
                                                 : std::to_string(day) + " " + kMonths[std::clamp(month, 1, 12) - 1];
    return date + " " + timeText(static_cast<int>(at % 1440 / 60), static_cast<int>(at % 60), look.clock12h);
}

// "$412", "$12.3k": short enough to stand over a bar.
std::string shortMoney(long long dollars) {
    if (dollars < 10000) return hud::money(dollars);
    char t[24];
    std::snprintf(t, sizeof t, dollars < 100000 ? "$%.1fk" : "$%.0fk", static_cast<double>(dollars) / 1000);
    return t;
}

std::string rydesLine(long long rydes, long long dollars) {
    if (rydes == 0) return "No rydes yet";
    return std::to_string(rydes) + (rydes == 1 ? " ryde" : " rydes") + " \xC2\xB7 " + hud::money(dollars / rydes) + " a ryde";
}

}  // namespace

ui::AppCard::Earnings earnings(const records::Character& me, bool allTime, const Look& look) {
    ui::AppCard::Earnings e;
    e.allTime = allTime;
    if (!allTime) {
        const long long today = records::dayOf(records::gameMinutes(look.today));
        records::Day sum, of[records::kDays];
        for (const records::Day& d : me.days) {
            const long long back = today - d.day;
            if (back < 0 || back >= records::kDays) continue;
            of[records::kDays - 1 - back] = d;
            sum.rydes += d.rydes, sum.fares += d.fares, sum.tips += d.tips, sum.bonuses += d.bonuses;
        }
        const auto taken = [](const records::Day& d) { return d.fares + d.tips + d.bonuses; };
        long long best = 1;
        for (const records::Day& d : of) best = std::max(best, taken(d));
        for (int i = 0; i < records::kDays; i++) {
            const long long t = taken(of[i]);
            e.bars.push_back({weekday(look.today, records::kDays - 1 - i), t > 0 ? shortMoney(t) : "",
                              static_cast<float>(t) / static_cast<float>(best)});
        }
        e.total = hud::money(taken(sum));
        e.line = sum.rydes ? rydesLine(sum.rydes, sum.fares + sum.tips) : "No rydes in the last 7 days";
        e.rows = {{"Fares", hud::money(sum.fares)}, {"Tips", hud::money(sum.tips)}, {"Promotion bonuses", hud::money(sum.bonuses)}};
        return e;
    }
    const long long tips = me.tipsCash + me.tipsBuckMe, bonuses = me.promos.earnedDollars, total = me.earnings() + bonuses;
    // Surge, premium and fees are parts of the fares (a rough ride pays less than their sum).
    const long long base = std::max(0LL, me.faresCash + me.faresBuckMe - me.surge - me.premium - me.fees);
    e.total = hud::money(total);
    e.line = rydesLine(me.rydes, me.earnings());
    const std::pair<const char*, long long> parts[] = {{"Base fares", base},               {"Premium service", me.premium},
                                                       {"Airport and port fees", me.fees}, {"Surge", me.surge},
                                                       {"Tips", tips},               {"Promotion bonuses", bonuses}};
    for (const auto& [label, dollars] : parts)
        e.rows.push_back({label, hud::money(dollars), total > 0 ? static_cast<float>(dollars) / static_cast<float>(total) : 0});
    std::vector<std::pair<std::string, records::Earned>> places(me.areas.begin(), me.areas.end());
    std::stable_sort(places.begin(), places.end(), [](const auto& a, const auto& b) { return a.second.dollars > b.second.dollars; });
    for (std::size_t i = 0; i < places.size() && i < 3; i++) e.places.push_back({places[i].first, hud::money(places[i].second.dollars)});
    const auto hour = std::max_element(me.hours.begin(), me.hours.end(), [](const auto& a, const auto& b) { return a.dollars < b.dollars; });
    if (hour->dollars > 0) {
        const int at = static_cast<int>(hour - me.hours.begin());
        e.bestHour = std::string(kDays[at / 24]) + "s, " + timeText(at % 24, 0, look.clock12h);
    }
    return e;
}

ui::AppCard::Ryde ryde(const records::Character& me, int row, const Look& look) {
    const records::Ride& r = me.recent[me.recent.size() - 1 - static_cast<std::size_t>(row)];
    ui::AppCard::Ryde v;
    v.when = whenText(r.when, look);
    v.from = r.from, v.to = r.to;
    v.money = hud::money(r.fare + r.tip);
    v.line = hud::duration(static_cast<std::uint64_t>(std::max(0, r.minutes)) * 60000);
    if (r.metres > 0) v.line += " \xC2\xB7 " + hud::distanceText(static_cast<float>(r.metres), look.miles);
    v.review = r.review, v.rider = r.rider, v.stars = r.stars;
    v.charges.push_back({"Fare", hud::money(std::max(0, r.fare - r.surge - r.premium - r.fees))});
    if (r.premium > 0) v.charges.push_back({"Premium service charge", hud::money(r.premium)});
    if (r.fees > 0) v.charges.push_back({"Airport and port fees", hud::money(r.fees)});
    if (r.surge > 0) v.charges.push_back({"Surge", hud::money(r.surge)});
    v.charges.push_back({r.tip <= 0 || r.tipInCash < 0 ? "Tip" : r.tipInCash ? "Tip (cash)" : "Tip (BuckMe)",
                         r.tip > 0 ? hud::money(r.tip) : "None"});
    return v;
}

void ratings(ui::AppCard& app, const records::Character& me, const Look& look) {
    for (const char s : me.window) app.starCounts[s - '1']++;
    const int rated = static_cast<int>(me.window.size());
    const float rating = records::rating(me);
    char t[128];
    if (!look.suspendedUntil.empty()) {
        app.ratingsNote = (me.terminated ? "Terminated. HQ may feel lonely around " : "Suspended for a low rating until ") + look.suspendedUntil + ".";
        app.ratingsWarn = true;
        return;
    }
    if (rated < records::kMinRated) {
        std::snprintf(t, sizeof t, "Grace period: %d of %d rated rydes. HQ is only watching. For now.", rated, records::kMinRated);
    } else if (rating >= records::kWarnBelow) {
        std::snprintf(t, sizeof t, "In good standing. Stay above %.2f and HQ stays off your back.", records::kWarnBelow);
    } else if (look.suspend) {
        std::snprintf(t, sizeof t, "Too low for HQ's taste. Below %.2f your account is suspended.", records::kSuspendBelow);
    } else {
        std::snprintf(t, sizeof t, "Too low for HQ's taste. Fewer good fares come your way.");
    }
    app.ratingsNote = t;
    app.ratingsWarn = rating < records::kWarnBelow;
}

std::string historyLine(const records::Character& me) {
    const long long kept = static_cast<long long>(me.recent.size());
    if (kept == 0) return "Where you've been, and with whom";
    if (kept < me.rydes) return "Your last " + std::to_string(kept) + " of " + std::to_string(me.rydes) + " rydes";
    return kept == 1 ? "Your first ryde. They never forget it." : "All " + std::to_string(kept) + " of your rydes so far";
}

}  // namespace pages
