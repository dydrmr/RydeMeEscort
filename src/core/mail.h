// The Inbox: emails from RydeMe HQ. A welcome with the rules, emails that follow the escort's
// standing, and a slow drip of others: milestones, Ryder feedback, a weekly statement and company mail. The texts are
// in mail.cpp (kMails); a mailbox only keeps which email came when, and the words filled into it. Kept per character
// in RydeMeEscort.json (records). Nothing here makes a sound or a notice: the Inbox tab counts the unread ones,
// and the app's tile on the phone has a red dot while there are any.
#pragma once

#include <array>
#include <map>
#include <string>
#include <vector>

#include "game.h"

namespace mail {

using Words = std::map<std::string, std::string>;  // "rating" -> "4.27", for {rating} in a text

struct Mail {
    long long id = 0;    // unique within the mailbox
    std::string kind;    // which text: a key of kMails
    long long sent = 0;  // game minutes (records::gameMinutes); in the queue: not before this
    bool read = false;
    Words words;
};

// The week so far, for Monday's statement.
struct Week {
    long long start = 0;  // the day number of its Monday; 0: none yet
    long long rydes = 0, fares = 0, tips = 0, rated = 0, stars = 0;
    std::array<long long, 7> days{};  // takings by weekday, Sunday first
};

struct Box {
    bool started = false;           // the welcome has been sent
    bool graceOver = false;         // the grace period has been over before (kGraceRydes)
    bool premiumSent = false;       // the Premium Escort promotion has been sent
    int graceWarnings = 0;          // warnings sent in this grace period: 1 the first, 2 the last
    bool warned = false;            // warned about the rating, until it is well clear of the limit again
    std::vector<Mail> mails;        // oldest first, kKept at most (the welcome always stays)
    std::vector<Mail> queue;        // waiting for their turn (or, a follow-up, for their time)
    long long nextId = 1;
    long long lastExtra = 0;        // when the last one that isn't about the standing came
    long long nextCompanyAt = 0;    // when the next company email may come
    std::vector<std::string> companySent;  // this round's: none repeats until all have been sent
    Week week;
};

constexpr std::size_t kKept = 30;
constexpr long long kDay = 24 * 60;
constexpr int kGraceRydes = 10;       // rated rydes before the rating counts (the texts in mail.cpp say it too)
constexpr float kWarnedClear = 4.65f;  // a new warning needs the rating to have been back up here

// Sends the welcome, once. ESCORTING: already has rydes (the welcome comes late, and says so); RATED rydes in the
// rating window and RATING as they stand. SUSPENDS: RatingSuspension.
void start(Box& box, long long now, const std::string& firstName, bool escorting, int rated, float rating, bool suspends);
// The promotion for Premium Escort (premium.h), once: right after the welcome, or to an escort who signed up before there
// was one. False when it was sent already, or there has been no welcome yet.
bool premiumOffer(Box& box, long long now, const std::string& firstName);
// An email about the standing: at once, whatever else waits.
void send(Box& box, const std::string& kind, const Words& words, long long now);

struct Ride {
    std::string firstName, from, to, review;
    long long rydes = 0;       // all time, this one included
    int fare = 0, tip = 0, stars = 0, minutes = 0;
    long long bestTipBefore = 0;
    bool aboutCrash = false;  // the review is about a collision: never quoted as praise
};
// A finished ryde: milestones and Ryder feedback queued, the week's figures counted.
void onRide(Box& box, const Ride& ride, long long now, int weekday);
// Now and then: whatever is due delivered. HELD: only follow-ups (the escort is terminated). GOOD: in good standing (the
// mistaken suspension is only funny then). True when anything changed.
bool tick(Box& box, long long now, int weekday, const std::string& firstName, bool held, bool good);

int unread(const Box& box);
Mail* find(Box& box, long long id);  // null when there is none (any more)

// An email as shown. BODY: paragraphs split by an empty line, lines by \n. A paragraph starting with '#' is a heading;
// with '+' or '-', its words up to the first ':' stand out in cyan or pink.
struct Text {
    std::string from, subject, body;
};
Text text(const Mail& m);
// "21:40" today, "Tue" in the last six days, else "12 Dec".
std::string when(long long sent, const game::ClockDate& now);
// A rating as a limit reads it: never rounded up to the limit it is under ("4.29", not "4.30", for 4.297).
std::string ratingText(float rating);

// One of every email with made-up words, for InboxPreview=1 and the tests.
Box samples(long long now, const std::string& firstName);

}  // namespace mail
