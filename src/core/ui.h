// The mod's on-screen widgets.
#pragma once
#include "game.h"
#include <string>
#include <utility>
#include <vector>

namespace ui {

// The debug window (lower right): sections with a small title, rows of a label and a value at the right. A row with
// no value is a note (muted), one with no label a value across the line; an indented row is a list item under the row
// before it.
struct DebugRow {
    std::string label, value;
    bool indent = false;
    unsigned valueColour = 0;  // 0: white
};
constexpr unsigned kDebugAlert = 0xFF478EFF;  // RydeMe pink (magenta), for a value that needs a look
// A small line chart on one row: the label at the left, the line, the latest value at the right. Each point has its
// own colour (the line between two points takes the later one's).
struct DebugChart {
    std::string label, value;   // "X lateral", "0.23 g"
    unsigned valueColour = 0;   // 0: white
    std::vector<float> points;  // oldest first
    std::vector<unsigned> colours;
    float low = -1, high = 1;   // the plot's range; points beyond it are drawn at its edge
    float guide = 0;            // a faint line across the plot at this value
    std::size_t slots = 100;    // points a full chart holds: a shorter list fills from the right
    float height = 22;          // the plot's height, pixels
};
struct DebugSection {
    std::string title;
    std::vector<DebugRow> rows;
    std::vector<DebugChart> charts = {};  // under the rows
};
void debugWindow(const std::vector<DebugSection>& sections);
// FrostedPanels in the ini: the game blurred behind the driver and rating panels (ViceHook drawBlur, in_frame=1).
void setFrosted(bool on);
void setHudScale(float scale);  // the panels' size, 1 as designed (HudSize in the ini)
// For the animations' clocks (milliseconds since something showed): long over, everything in its place.
constexpr std::uint64_t kSettled = ~0ull;
// The mission panel: a title bar (with the time of day), a progress bar, a headline, the route and the estimated fare.
struct Charge {
    std::string label, amount;  // "Surge", "$16"
    bool accent = false;        // in pink (surge)
};
enum class Glyph { None, Arrow, Stop };  // what is drawn before the headline
struct Stop {
    std::string name;
    game::Icon badge = game::Icon::BadgePickup;  // what happens there: a person, a checkmark (picked up) or a pin
    std::string area;         // under the name: "Shore Dr, Ocean Beach, Vice Beach"; empty: no line
    bool active = false;      // the leg being driven now: filled badge, bold name
};
struct Headline {  // the big line under the title bar, with what is drawn before and after it
    Glyph glyph = Glyph::None;
    int arrow = 0;            // Glyph::Arrow: 0 ahead, 1 ahead right ... 7 ahead left
    std::string text, note;   // "0.3 mi" "right", or "Stop at the marker"
    bool warning = false;     // in red
};
struct Panel {
    std::string title;
    std::string clock;                // "14:05" or "2:05 pm", at the right of the title bar
    std::vector<Charge> charges;      // the estimated fare's parts; empty: none (waiting for a ride)
    std::string total;                // their sum, "$68"
    bool progressBar = false;         // drawn under the title bar once there is a ride
    float progress = 0;               // 0..1 of the trip
    Headline headline, headlineBefore;  // the one before it fades out as it fades in
    float headlineSwap = 1;           // 0..1: how far that is; 1: done
    std::string trip;                 // "2.6 mi trip", at the right of the headline
    bool spinner = false;             // a turning ring of dots at the right of the headline (searching)
    float spinnerTurn = 0;            // 0..1, its position in the turn
    std::vector<Stop> stops;          // pickup and drop-off
    // The ryde score over the last 30 s (ShowComfort=1, during a ride): oldest first, 0..100; empty: no section.
    std::vector<float> score;
    std::size_t scoreSlots = 120;     // points a full chart holds (4 a second); a shorter list fills from the right
    std::string scoreNote;            // "Hard braking -4", for kScoreNoteMs after a loss
    std::uint64_t scoreNoteMs = 1000;  // since the loss: the note pops in, and fades out at the end
};
constexpr std::uint64_t kScoreNoteMs = 4000;
float missionPanel(const Panel& panel);  // top left, scales with the screen height; returns its height (design px)
// The RydeMe Escort app (while its phone tile has focus): status, the log on / off button, totals and the rating.
struct AppCard {
    bool online = false;
    std::string day, time;  // the game's clock, for the phone's header: "Friday" "14:05", or "Fri" "2:05 pm"
    std::string button;  // "Log On" / "Log Off"; empty: not now
    bool buttonDimmed = false;  // can't log on here (not in a car that suits): the button dimmed, HINT says why
    std::string hint;           // under the button; empty: nothing
    float rating = 5;          // the average of the last 100 ratings (5.0 before any)
    long long rated = 0;       // rydes rated, all time
    std::string character;     // "Jason Duval", "Lucia Caminos"; empty: another character
    game::Icon avatar = game::Icon::PhoneOther;  // their round picture on the phone
    // Where it is surging now, for the phone, up to 3: "Ocean Beach" and "1.8x" each (none: no surge anywhere). With
    // more than one they take turns, 3 s each, the next sliding in from the right (CLOCK: milliseconds, for that).
    std::vector<std::pair<std::string, std::string>> surges;
    bool surgeShown = false;   // surge pricing is on (else no surge line at all)
    // Outside the service area (no saved location within 1.5 km): a message in place of the Log On button.
    std::string outsideTitle, outsideLine;
    std::uint64_t clock = 0;
    // The app's navigation: PAGE 0 a tab's own page (TAB 0 Home, 1 Hot Zones, 2 Promotions, 3 Inbox, 4 Me, along the
    // bottom), 1 Stats, 5 Earnings, 6 an email, 7 Settings (2-4: onboarding). FOCUS on Home: 0 nothing, 1 the button, 2 the hot zone card
    // (highlighted), 3 the promotion card. MEROW: the Me tab's highlighted row. STATS: the Stats page's rows; STATSROW its highlighted one.
    int page = 0, focus = 0, statsRow = 0, tab = 0, meRow = 0;
    // Home's header: where the escort ranks ("#37 in Vice Beach") and how far that moved since the last look (+ up).
    std::string rank;
    int rankDelta = 0;
    // While online, Home's "Tonight" line: "$412", "6 rydes \xC2\xB7 2 h 14 min", "4.9" (empty: none rated yet).
    std::string tonightMoney, tonightLine, tonightStars;
    // The promotions running (Home's second card, taking turns; the Promotions tab's list): PROMOROW the highlighted one
    // there. EARNEDLINE under the list ("3 earned \xC2\xB7 $450").
    struct Promo {
        std::string kicker;    // "PROMOTION \xC2\xB7 ENDS 04:00", "YOUR FIRST ESCORT"
        std::string title, line, progress, reward;  // "Airport Quickie", "2 airport runs. ...", "1/2", "$280"
        float done = 0;        // 0..1
        bool waypoint = false;  // a neighbourhood's: Select sets a waypoint there (the Promotions tab says so)
        std::uint64_t setMs = ~0ull;  // a waypoint was just set from it, this long ago (its confirmation)
    };
    std::vector<Promo> promos;
    int promoRow = 0;
    std::string earnedLine;
    // A notice on Home (empty: none): "Rain over Vice Beach", "Nobody wants wet hair. Surge up to 2.0\xC3\x97", or the
    // one of a busy time (surge::Event), "Friday evening surge". One card for all: there is no room for two.
    std::string alertTitle, alertLine;
    float alertUpTo = 0;  // how high it can surge at the notice's own place; 0: the figure is that of the places near you
    game::Icon alertIcon = game::Icon::AlertRain;
    // Onboarding, for a new escort (PAGE 2 welcome, 3 checklist, 4 the agreement): ONBOARDMS since the page opened (its
    // animations), AGREEMENTTOP the agreement's first line shown, FIRSTNAME "Jason" ("" for another character).
    // The Hot Zones tab: up to 3 places surging near you, busiest first; ZONEROW the highlighted one. The
    // button: ZONEBUTTON ("Set waypoint", or why not), ZONEREADY when it can be pressed.
    struct Zone {
        std::string name, multiplier, distance;  // "Ocean Beach", "1.8Ã", "1.2 mi Â· 4 min"
        int arrow = 0;                           // which way from you: 0 ahead, 1 ahead right ... 7 ahead left
        float heat = 0;                          // 0..1: how high it can surge, of the most there is
        bool hot = false;                        // the HOT tag
    };
    std::vector<Zone> zones;
    int zoneRow = 0;
    // A waypoint was just set to row ZONESETROW, ZONESETMS ago: the page plays its confirmation (about 2 s).
    std::uint64_t zoneSetMs = ~0ull;
    int zoneSetRow = -1;
    std::string zoneButton = "Set waypoint";
    bool zoneReady = true;
    // The Inbox: UNREAD on its tab; on the tab MAILS newest first, MAILROW highlighted; on PAGE 6 the open one alone,
    // MAILTOP its first line shown. BODY as mail::Text has it.
    struct Mail {
        std::string from, subject, body, when;
        bool unread = false;
    };
    std::vector<Mail> mails;
    int unread = 0, mailRow = 0, mailTop = 0;
    // The Settings page (PAGE 7): SETTINGROW the highlighted one. FROM and TO are the part of its track that is allowed,
    // KNOB its end being moved. SETTINGSNOTE: what the highlighted one does as it is
    // now, SETTINGSMORE: about the setting; SETTINGSWARN: the note is a warning.
    struct Setting {
        std::string group;                  // a heading over it, "DRIVING"; empty: in the group above
        std::string label, value;           // "Shortest ryde", "0.75 mi"
        bool track = false;                 // a slider under it (FROM, TO, KNOB); else a plain choice
        float from = 0, to = 1, knob = 0;   // 0..1
        bool less = true, more = true;      // Left / Right can still change it
    };
    std::vector<Setting> settings;
    int settingRow = 0;
    std::string settingsNote, settingsMore;
    bool settingsWarn = false;
    // The Earnings page (PAGE 5): the last 7 days (ALLTIME false) or the whole record; Up / Down between them.
    struct Earnings {
        bool allTime = false;
        std::string total, line;  // "$1,234", "23 rydes \xC2\xB7 $53 a ryde"
        struct Bar {
            std::string day, amount;  // "Mon", "$412" (empty: nothing earned)
            float height = 0;         // 0..1, of the best day
        };
        std::vector<Bar> bars;        // the last 7 days, today the last
        struct Row {
            std::string label, amount;
            float share = -1;         // 0..1 of the total, a thin bar under the row; below 0: none
        };
        std::vector<Row> rows, places;  // where the money came from; the best neighbourhoods
        std::string bestHour;           // "Fridays, 22:00"; empty: none yet
        std::uint64_t ms = kSettled;    // since the page opened, or switched between the two: the bars grow in
    } earnings;
    // The rydes in detail, newest first, on the Ratings and Ryde history pages (8 and 9; RYDEROW the highlighted one), and
    // the open receipt alone (10).
    struct Ryde {
        std::string when, from, to, money, line;  // "Fri 22:14", the two places, fare and tip together, "12 min"
        std::string review, rider;                // RIDER may be empty
        int stars = 0;
        std::vector<std::pair<std::string, std::string>> charges;  // the receipt: "Fare" "$40", ... then the total
    };
    std::vector<Ryde> rydes;
    int rydeRow = 0;
    std::string rydesLine;       // Ryde history: "The last 50 of 212 rydes"
    std::string receiptBack;     // the page a receipt goes back to
    int starCounts[5] = {};      // Ratings: of the rydes the rating is made of, 1 to 5 stars
    std::string ratingsNote;     // what the rating means now
    bool ratingsWarn = false;    // it is low: the note in pink
    std::uint64_t onboardMs = 0;
    int agreementTop = 0;
    std::string firstName;
    std::vector<std::pair<std::string, std::string>> stats;
    // After logging off, until dismissed: the shift's summary on the phone, in place of the button and the stats.
    struct Summary {
        bool shown = false;
        std::string online;              // "2 h 14 min"
        std::string earned;              // "$412"
        std::vector<std::pair<std::string, std::string>> tiles;  // Fares, Tips, Rydes, Distance
        float ratingBefore = 5, ratingAfter = 5;
        int ratedThisShift = 0, fiveStars = 0;
        float left = 1;                  // how much of its time is left, 1 to 0 (the bar at the bottom)
        std::uint64_t ms = kSettled;     // since it was first seen: the figures count up, then the rating slides
    } summary;
};
// The onboarding agreement as last drawn: the most its first line can be (scrolled to the end), and when the button is
// ready on the checklist page (all four ticked), in milliseconds from the page opening.
int agreementScrollMax();
int mailScrollMax();  // the same for the open email
// The Me tab's rows, each opens a page.
constexpr int kMeRows = 5, kMeStats = 0, kMeEarnings = 1, kMeRatings = 2, kMeHistory = 3, kMeSettings = 4;
constexpr std::uint64_t kChecklistDoneMs = 700 + 3 * 650 + 350;
constexpr std::uint64_t kZoneSetMs = 1900;  // the Hot Zones tab's "waypoint set" confirmation
// TOP: design pixels down from the panels' top-left corner (under the panels above it).

// After each ride, for about 10 seconds: the passenger's stars and review, what the rating was made of, and the tip.
struct RatingPanel {
    int stars = 0;                 // 1..5
    std::string review, from;      // "A bit late", "Dana"
    std::string tripDuration;      // "7:42"
    struct Part {
        std::string label, figure;  // "On time", "0:38 late  -4"
        float score = 1;            // 0..1: the bar's length and colour: how much of the part's points is left
    };
    Part parts[6];                 // Driving, Crashes, On time, Pickup, Drop-off, Car
    int score = 100;               // the points left
    // The tip tile, in three: the amount ("$8"), its share of the fare ("15%") and how it was paid ("Cash", "BuckMe").
    // No tip: "None", and why in place of the other two ("too unhappy").
    std::string tip, tipShare, tipPaidBy, tipNote;
    bool tipped = false;
    // Since it showed: the panel eases open, the stars fill half by half (five of them glint), the points count up as
    // the bars grow, and the tip lands last.
    std::uint64_t ms = kSettled;
};
float ratingPanel(const RatingPanel& rating, float top);  // returns its height

// Under the driver panel while a fare is offered: the pickup and drop-off, how far away and how long,
// the fare's parts and total, a countdown (bar and seconds), and the keys to accept and decline. OPEN 0..1: opening or closing (it
// grows from and shrinks to nothing, the words fading first); ACCEPTED: closing because it was taken; DECLINED: because it was turned down. Returns its
// height as drawn (design px).
struct RequestPanel {
    std::string pickup, pickupArea, dropoff, dropoffArea;
    std::string away, trip;              // "1.2 mi away", "2.6 mi trip"
    int riders = 1;
    std::vector<Charge> charges;         // fare, surge, fees; listed only when there is more than the fare
    std::string total;
    std::string key = "M", declineKey = "P";  // empty: no key, its pill is left out
    float left = 1;                      // time left, of the whole
    int seconds = 15;
    float tick = 1;                      // 0..1 of the current second gone: the countdown pulses in the last five
    float open = 1;
    bool accepted = false, declined = false;
    std::uint64_t closedMs = kSettled;   // since it was answered: "Accepted" pops
};
float requestPanel(const RequestPanel& r, float top);

// Under the rating panel when a ryde finished a promotion: a trophy tile, "BONUS EARNED",
// the promotion's name, and the bonus, which counts up from $0 and lands with a pop (MS: since it showed). Returns its
// height (design px).
struct BonusPanel {
    std::string title;
    long long dollars = 0;
    std::uint64_t ms = 0;
};
float bonusPanel(const BonusPanel& b, float top);
constexpr std::uint64_t kBonusMs = 12000;  // the least it stays (longer while the rating panel does)
// The same app on the phone's own screen (512 x 1024), between game::phoneScreenBegin and phoneScreenEnd: a header
// (the "rydeme ESCORT" logo, the game's weekday and time), the Log On / Log Off button with its hint, and the lifetime stats, over the
// whole screen like the game's own apps.
void phoneScreen(const AppCard& app);
// The app's name in a pill at the foot of the phone's home screen, where the game names the tile that has focus (it names
// only its own apps). Between phoneScreenBegin and phoneScreenEnd too; the rest of the screen stays the game's.
void phoneName(const std::string& name);
// Star I (0..4) of a rating out of 5, to the nearest half: 2 full, 1 half (the half-star picture), 0 empty.
int starOf(float rating, int i);
void inputBox(const char* title, const std::string& text, const char* hint);

}  // namespace ui
