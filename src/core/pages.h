// What the phone app's Earnings, Ratings and Ryde history pages and a ryde's receipt show, from a character's record.
#pragma once
#include "records.h"
#include "ui.h"

namespace pages {

struct Look {
    game::ClockDate today;
    bool clock12h = false, miles = true;
    bool suspend = true;         // RatingSuspension
    std::string suspendedUntil;  // "Sat 02:31"; empty: the account is open
};

ui::AppCard::Earnings earnings(const records::Character& me, bool allTime, const Look& look);
// Ryde ROW of the ones kept in detail, 0 the newest.
ui::AppCard::Ryde ryde(const records::Character& me, int row, const Look& look);
void ratings(ui::AppCard& app, const records::Character& me, const Look& look);  // the star counts and what they mean
std::string historyLine(const records::Character& me);

}  // namespace pages
