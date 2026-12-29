#include "mail.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "random.h"

namespace mail {

namespace {

struct Template {
    const char* kind;
    const char* from;
    const char* subject;
    const char* body;
};

// The company emails' kinds, and those that follow another (after so many game minutes).
const char* const kCompany[] = {"wellness", "dresscode", "escortmeans", "survey",  "randy",  "dennis",
                                "leakratings", "mistake", "growth",     "kevin",   "laptop", "headcount",
                                "password", "cars", "dog", "meeting", "reorg", "office", "investors", "replyall", "benefits",
                                "bottle", "water", "tips", "stock", "taxform", "referral", "classaction", "quest", "brenda",
                                "robotcar", "abtest", "phishing", "unsubscribe", "terms", "privacy", "insurance", "union",
                                "ballot", "police", "gator", "training", "dating", "hurricane", "logo", "randy2", "leaving",
                                "founder", "apology"};
struct FollowUp {
    const char* after;
    const char* kind;
    int minutes;
};
const FollowUp kFollowUps[] = {{"dennis", "dennis2", 60}, {"leakratings", "leakratings2", 40}, {"mistake", "mistake2", 12},
                                {"password", "password2", 180},
                                {"dog", "dog2", 7200},
                                {"brenda", "brenda2", 2880},
                                {"brenda2", "brenda3", 5760},
                                {"robotcar", "robotcar2", 4320},
                                {"logo", "logo2", 300},
                                {"leaving", "leaving2", 50}};
// Company emails that build on another: held back until that one has come in the same round.
struct Needs {
    const char* kind;
    const char* before;
};
const Needs kNeeds[] = {{"cars", "kevin"},      {"dog", "headcount"},   {"gator", "dog"},      {"replyall", "dog"},
                        {"randy2", "randy"},    {"water", "bottle"},    {"insurance", "office"},
                        {"leaving", "office"},  {"leaving", "laptop"}};

const Template kMails[] = {
    // ---- The welcome, and the standing -----------------------------------------------------------------------------
    {"welcome", "Partner Affairs", "Welcome aboard. We'll be gentle.",
     "Dear {first name},\n\n"
     "Congratulations on becoming an independent contractor. We are thrilled to have you under us.\n\n"
     "#THE HONEYMOON\n\n"
     "Your first 10 rated rydes are a grace period. Brake too hard, take a corner too fast, finish too early: Ryders will "
     "still rate you, but the worst you'll get from HQ is a concerned email. Everybody is a little clumsy at first.\n\n"
     "#AFTER THAT, WE HAVE STANDARDS\n\n"
     "From your 10th rated ryde, we go by the average of your last 100.\n\n"
     "+Below 4.60: a warning. Think of it as a firm hand on the shoulder.\n\n"
     "-Below 4.30: suspended for a day. You will be cut off completely. Some escorts find this motivating.\n\n"
     "-Third suspension: terminated. It's not us. It's you.\n\n"
     "After each of your first two suspensions you get a clean rating and 10 more rydes of grace. We believe in second "
     "chances. Even thirds. We have never heard of fourths.\n\n"
     "#HOW TO KEEP US SATISFIED\n\n"
     "Arrive promptly. Go easy on the brakes. Hands at ten and two. Ryders remember how you made them feel, and they put it "
     "in writing.\n\n"
     "Please do not reply to this email. Nobody here is listening.\n\n"
     "Yours, within policy,\nRydeMe HQ\nPartner Affairs (the department, not the activity)"},
    {"welcomelenient", "Partner Affairs", "Welcome aboard. We'll be gentle.",  // RatingSuspension=0
     "Dear {first name},\n\n"
     "Congratulations on becoming an independent contractor. We are thrilled to have you under us.\n\n"
     "#THE HONEYMOON\n\n"
     "Your first 10 rated rydes are a grace period. Brake too hard, take a corner too fast, finish too early: Ryders will "
     "still rate you, but the worst you'll get from HQ is a concerned email. Everybody is a little clumsy at first.\n\n"
     "#AFTER THAT, WE HAVE STANDARDS\n\n"
     "From your 10th rated ryde, we go by the average of your last 100.\n\n"
     "+Below 4.60: a warning. Think of it as a firm hand on the shoulder.\n\n"
     "-Below 4.30: another warning. Legal won't let us do more. We asked.\n\n"
     "#HOW TO KEEP US SATISFIED\n\n"
     "Arrive promptly. Go easy on the brakes. Hands at ten and two. Ryders remember how you made them feel, and they put it "
     "in writing.\n\n"
     "Please do not reply to this email. Nobody here is listening.\n\n"
     "Yours, within policy,\nRydeMe HQ\nPartner Affairs (the department, not the activity)"},
    {"premium", "Premium Services", "Are you Premium material?",
     "Dear {first name},\n\n"
     "Some Ryders want more than a ryde. They want leather. They want climate control. They want the neighbors to see who "
     "dropped them off.\n\n"
     "Introducing Premium Escort. Turn up in a premium car, and Ryders with money will pay extra to slide into the back of "
     "it.\n\n"
     "#WHAT'S IN IT FOR YOU\n\n"
     "+Premium service charge: half the fare again, on top of the fare. It gets its own line on the request, so you can "
     "look at it.\n\n"
     "+No paperwork: get in a premium car and log on. The app tells you under the Log On button when you're eligible.\n\n"
     "#WHAT'S IN IT FOR THEM\n\n"
     "-Pickier Ryders: hard braking, dents, lateness, a long wait. It all costs you more points than it would with "
     "ordinary people. They paid for smooth and they will write to us about it.\n\n"
     "-A car in good condition: clean and undamaged. Wreck it or swap it on the way to the pickup, and the charge is "
     "off.\n\n"
     "-Some Ryders are on a budget: they pay the ordinary fare and get the ordinary you.\n\n"
     "#IS MY CAR PREMIUM?\n\n"
     "If it makes your neighbors talk, probably. If it makes them call the city, no. Buses, ambulances and fire trucks "
     "don't count, however roomy. Please stop asking.\n\n"
     "Yours, at a higher rate,\nPremium Services\nRydeMe HQ"},
    {"gracewarning", "Performance & Intimacy", "Is this your first time?",
     "Dear {first name},\n\n"
     "You are {done} rated rydes into your grace period and your rating stands at {rating}. We had pictured something "
     "above 4.60. We had also pictured candles.\n\n"
     "It doesn't count yet. Officially, we haven't noticed. Unofficially, there is a chart, and you are the part everybody "
     "points at.\n\n"
     "+Rated rydes left to turn it around: {left}\n\n"
     "Many escorts are nervous at the start. Ease into it, take the corners gently, and brake like you care.\n\n"
     "Performance & Intimacy\nRydeMe HQ"},
    {"gracelast", "Performance & Intimacy", "This isn't working for us",
     "Dear {first name},\n\n"
     "Some escorts start slowly. You started at speed, and your rating is now {rating}.\n\n"
     "-Rated rydes left in your grace period: {left}\n\n"
     "If you are still below 4.30 when it ends, your account will be suspended for a day. We would rather not. The paperwork "
     "takes longer than you do.\n\n"
     "Finish well and we will pretend the beginning never happened. We have had practice.\n\n"
     "Performance & Intimacy\nRydeMe HQ"},
    {"gracelastlenient", "Performance & Intimacy", "This isn't working for us",  // RatingSuspension=0
     "Dear {first name},\n\n"
     "Some escorts start slowly. You started at speed, and your rating is now {rating}.\n\n"
     "-Rated rydes left in your grace period: {left}\n\n"
     "If you are still below 4.30 when it ends, nothing will happen. Legal was very clear about that. But we will sigh, and "
     "you will feel it.\n\n"
     "Finish well and we will pretend the beginning never happened. We have had practice.\n\n"
     "Performance & Intimacy\nRydeMe HQ"},
    {"graceover", "Partner Affairs", "The honeymoon is over",
     "Dear {first name},\n\n"
     "Ten rydes already. They grow up so fast.\n\n"
     "Your grace period has ended and your rating stands at {rating}. From now on, we are watching. Not in a creepy way. In "
     "a contractual way.\n\n"
     "Keep it above 4.60 and you will barely know we're here.\n\n"
     "RydeMe HQ"},
    {"warning", "Performance & Intimacy", "We need to talk about your performance",
     "Dear {first name},\n\n"
     "Your rating has slipped to {rating}. We understand this happens to a lot of escorts, especially when they're tired or "
     "have been drinking.\n\n"
     "Below 4.30, your account will be suspended for a day. Nobody wants that. Well, some of your Ryders do. We've read the "
     "reviews.\n\n"
     "Slow down. Pay attention. Ask yourself whether they're enjoying it too.\n\n"
     "Performance & Intimacy\nRydeMe HQ"},
    {"warninglenient", "Performance & Intimacy", "We need to talk about your performance",
     "Dear {first name},\n\n"
     "Your rating has slipped to {rating}. We understand this happens to a lot of escorts, especially when they're tired or "
     "have been drinking.\n\n"
     "Legal won't let us suspend you, so we'll just be over here, disappointed.\n\n"
     "Slow down. Pay attention. Ask yourself whether they're enjoying it too.\n\n"
     "Performance & Intimacy\nRydeMe HQ"},
    {"suspended1", "Discipline", "You've been very bad",
     "Dear {first name},\n\n"
     "Your rating is {rating}, which is below 4.30, which is below us.\n\n"
     "-Suspended until: {until}\n\n"
     "Use the time to think about what you've done, and to whom, and how sharply you braked while doing it.\n\n"
     "When you return, your rating will be wiped clean. This is suspension 1 of 3. There is no prize for collecting them "
     "all.\n\n"
     "Firmly,\nDiscipline\nRydeMe HQ"},
    {"suspended2", "Discipline", "You again",
     "Dear {first name},\n\n"
     "We're starting to think you enjoy this.\n\n"
     "Your rating fell to {rating}. You know the position by now.\n\n"
     "-Suspended until: {until}\n\n"
     "This is suspension 2 of 3. The third one ends our relationship, and we will not be staying friends.\n\n"
     "Discipline\nRydeMe HQ"},
    {"reinstated", "Partner Affairs", "We've decided to take you back",
     "Dear {first name},\n\n"
     "Your suspension is over. Your rating has been reset to 5.00, a number you did not earn but are welcome to enjoy.\n\n"
     "You have 10 rated rydes of grace before your rating counts again. Let's take it slow this time.\n\n"
     "No hard feelings. Those are extra.\n\n"
     "RydeMe HQ"},
    {"terminated", "Partner Affairs", "It's over",
     "Dear {first name},\n\n"
     "Three suspensions. We gave you our app, our logo and the best rydes of our lives, and you gave us {rating}.\n\n"
     "Your partnership with RydeMe is terminated. Please return your company car. We have just been informed that it was "
     "never ours. Please keep your car.\n\n"
     "Because you are an independent contractor, there is no severance. Because we are RydeMe, there is a survey.\n\n"
     "We wish you every success in a career that involves fewer people.\n\n"
     "RydeMe HQ\n\n"
     "P.S. We get lonely. Check back in three days."},
    {"rehired", "Talent Reacquisition", "u up?",
     "Dear {first name},\n\n"
     "We've been thinking about you. Also, four escorts quit this week and it's spring break somewhere.\n\n"
     "Your account is open again. Your record has been wiped, your rating is 5.00 and we have told everyone you were "
     "travelling.\n\n"
     "Come back. We've changed. We haven't, but Legal says we can say that.\n\n"
     "Talent Reacquisition\nRydeMe HQ"},
    // ---- Milestones ------------------------------------------------------------------------------------------------
    {"rydes1", "Partner Affairs", "How was it for you?",
     "Dear {first name},\n\n"
     "You've completed your first ryde. It lasted {lasted} and earned you {fare}, which is more than most people can say "
     "about their first time.\n\n"
     "It gets easier. Then it gets repetitive. Then it's a career.\n\n"
     "RydeMe HQ"},
    {"rydes50", "Partner Recognition", "Fifty and counting",
     "Dear {first name},\n\n"
     "You have now done it fifty times, mostly with strangers. Most people need a therapist to talk about numbers like "
     "that.\n\n"
     "HQ had planned a small gift. It was delayed, then cancelled, then invoiced to you. Please disregard the invoice.\n\n"
     "Partner Recognition\nRydeMe HQ"},
    {"rydes100", "Partner Recognition", "100 rydes and still not sore",
     "Dear {first name},\n\n"
     "One hundred times, strangers have climbed into your back seat, and most of them left satisfied. In recognition, HQ has "
     "approved the following reward: this email.\n\n"
     "Stay hydrated.\n\n"
     "Partner Recognition\nRydeMe HQ"},
    {"rydes500", "Partner Recognition", "500 rydes: are you all right?",
     "Dear {first name},\n\n"
     "Five hundred rydes. Your back seat has seen more action than Vice Beach on a Saturday night.\n\n"
     "Our system flagged you as a bot. We told it that bots have better posture.\n\n"
     "As a thank-you, you have been upgraded to Premium Partner. There is no difference.\n\n"
     "Partner Recognition\nRydeMe HQ"},
    {"rydes1000", "Partner Recognition", "You've had a thousand",
     "Dear {first name},\n\n"
     "One thousand rydes. HQ has run out of jokes and, frankly, of escorts who stayed this long.\n\n"
     "Our founders would like to thank you in person, but one is in rehab and the other is in the Keys under a different "
     "name.\n\n"
     "Please accept the attached certificate. (No attachment found.)\n\n"
     "Partner Recognition\nRydeMe HQ"},
    {"besttip", "Tax & Curiosity", "About that {tip} tip",
     "Dear {first name},\n\n"
     "A Ryder just tipped you {tip}, your biggest yet. We're not asking what you did. We're asking whether you could write it "
     "down for the training manual.\n\n"
     "Tax & Curiosity\nRydeMe HQ"},
    // ---- Ryder feedback --------------------------------------------------------------------------------------------
    {"complaint1", "Ryder Satisfaction", "A Ryder was not satisfied",
     "Dear {first name},\n\n"
     "A Ryder you took to {drop-off} left this feedback:\n\n"
     "\"{review}\"\n\n"
     "We've apologised on your behalf and offered them a voucher. Please take a moment to reflect. If you'd like to talk to "
     "someone, please don't. We're at lunch.\n\n"
     "Ryder Satisfaction\nRydeMe HQ"},
    {"complaint2", "Ryder Satisfaction", "Somebody left unsatisfied",
     "Dear {first name},\n\n"
     "A Ryder you took to {drop-off} had hoped for more. In their words:\n\n"
     "\"{review}\"\n\n"
     "We take this very seriously. We have put it in a folder. The folder has your name on it, and it is getting thick.\n\n"
     "Ryder Satisfaction\nRydeMe HQ"},
    {"compliment1", "Ryder Satisfaction", "Somebody liked it",
     "Dear {first name},\n\n"
     "A Ryder went out of their way to say this about you:\n\n"
     "\"{review}\"\n\n"
     "We've read it aloud in the office. Twice. Dennis had to step outside.\n\n"
     "Whatever you're doing back there, keep doing it up front.\n\n"
     "Ryder Satisfaction\nRydeMe HQ"},
    {"compliment2", "Ryder Satisfaction", "Don't stop doing that",
     "Dear {first name},\n\n"
     "This just came in from somebody you dropped at {drop-off}:\n\n"
     "\"{review}\"\n\n"
     "We don't know what you did, but HQ would like it done to everybody. Please hold still while Brand Integrity takes "
     "notes.\n\n"
     "Ryder Satisfaction\nRydeMe HQ"},
    {"lost1", "Lost & Hopefully Not Found", "Something was left in your vehicle",
     "Dear {first name},\n\n"
     "A Ryder you picked up at {pickup} reports leaving a personal item on your back seat. They declined to describe it, but "
     "asked whether it was still switched on.\n\n"
     "If you find it, do not mail it to us. Not again.\n\n"
     "Lost & Hopefully Not Found\nRydeMe HQ"},
    {"lost2", "Lost & Hopefully Not Found", "One shoe",
     "Dear {first name},\n\n"
     "A Ryder you picked up at {pickup} left a shoe in your car. Just the one. They would like to know how, and so would "
     "we.\n\n"
     "Please keep it for 30 days. After that, it is legally your shoe.\n\n"
     "Lost & Hopefully Not Found\nRydeMe HQ"},
    // ---- The week --------------------------------------------------------------------------------------------------
    {"week", "Payroll-ish", "Your week in numbers",
     "Dear {first name},\n\n"
     "Here is what you did with your body this week, which was mostly sit:\n\n"
     "+Rydes: {rydes}\n+Fares: {fares}\n+Tips: {tips}\n+Best night: {best}\n+Average stars: {stars}\n\n"
     "This is not a payslip. Payslips are for employees, and we have been very clear about that.\n\n"
     "Payroll-ish\nRydeMe HQ"},
    // ---- Company mail ----------------------------------------------------------------------------------------------
    {"wellness", "People Operations", "Your wellness matters (to our insurer)",
     "Dear Partner,\n\n"
     "Sitting for long periods can cause stiffness. If stiffness lasts more than four hours, end your shift.\n\n"
     "Join our wellness webinar on Thursday at 3 AM. Attendance is optional and recorded.\n\n"
     "People Operations\n(You are not people. You are contractors.)"},
    {"dresscode", "Brand Integrity", "Updated dress code",
     "Dear Partner,\n\n"
     "Following an incident in Vice Beach, \"clothing\" is now part of the dress code.\n\n"
     "Shirts must have at least one working button. Swimwear is acceptable within 500 feet of water. A puddle is not water. "
     "You know who you are.\n\n"
     "Brand Integrity\nRydeMe HQ"},
    {"escortmeans", "Legal", "What \"Escort\" means",
     "Dear Partner,\n\n"
     "Legal would like to clarify that a RydeMe Escort accompanies a Ryder from one place to another, in a car, with the "
     "engine running and everybody dressed.\n\n"
     "Marketing knew exactly what it was doing. Marketing has been spoken to. Marketing got a raise.\n\n"
     "Legal\nRydeMe HQ"},
    {"survey", "Partner Insights", "Are we satisfying you?",
     "Dear Partner,\n\n"
     "On a scale of 9 to 10, how much do you love working with us?\n\n"
     "Your answers are anonymous, {first name}, and will be stored next to your name.\n\n"
     "Last year you asked for better pay, shorter hours and respect. We heard you. This year the survey has a new font.\n\n"
     "Partner Insights\nRydeMe HQ"},
    {"randy", "Partner Recognition", "Escort of the Month (not you)",
     "Dear Partner,\n\n"
     "Congratulations to Randy from Port Gellhorn, our Escort of the Month for the ninth time running. Randy's secret? \"I "
     "just don't talk, and I keep a towel handy.\"\n\n"
     "Randy wins a parking space at an office we do not have.\n\n"
     "Could it be you next month? Statistically, it will be Randy.\n\n"
     "Partner Recognition\nRydeMe HQ"},
    {"dennis", "Dennis (Accounts)", "RE: RE: FW: that thing on my back",
     "Hi Doctor,\n\n"
     "Photo attached as requested. It has spread, and it now has a sort of face.\n\n"
     "Dennis"},
    {"dennis2", "IT", "Please delete Dennis's email",
     "Dear Partner,\n\n"
     "Please delete Dennis's email. Please do not open the attachment.\n\n"
     "If you have opened the attachment, a counsellor is available in the car park.\n\n"
     "IT\nRydeMe HQ"},
    // A company that grew faster than it can cope with: a leak, a mistaken suspension, and so on.
    {"leakratings", "Ratings Engineering", "INTERNAL: do NOT send to partners",
     "Team,\n\n"
     "Quick update on the ratings bug. For the last nine weeks the algorithm has been averaging every escort's stars with "
     "their Ryder's star sign.\n\n"
     "We also found that it rounds down on Tuesdays, and that five-star rydes count double if your name is Randy.\n\n"
     "The person who wrote it left in March. The person who understood it never existed. Fixing it would mean admitting it, "
     "so Legal suggests we keep calling it \"vibes\".\n\n"
     "Under no circumstances can partners hear about this. Dennis, please double-check the recipients before you hit "
     "send.\n\n"
     "Ratings Engineering\nCONFIDENTIAL"},
    {"leakratings2", "Corporate Communications", "RECALL: INTERNAL: do NOT send to partners",
     "Dear Partner,\n\n"
     "RydeMe would like to recall the previous email. If you have read it, please unread it.\n\n"
     "Your rating is accurate, fair and has nothing to do with anybody being a Scorpio.\n\n"
     "Dennis has been spoken to.\n\n"
     "Corporate Communications\nRydeMe HQ"},
    {"mistake", "Discipline (automated)", "Your account has been suspended",
     "Dear {FIRST_NAME},\n\n"
     "Your account has been suspended for the following reason:\n\n"
     "-ERROR 404: REASON NOT FOUND\n\n"
     "You may appeal by replying to this address, which does not exist.\n\n"
     "If you can still log on, the suspension is working as intended and we would rather you didn't mention it.\n\n"
     "Discipline (automated)\nRydeMe HQ"},
    {"mistake2", "Partner Affairs", "Your account was never suspended",
     "Dear {first name},\n\n"
     "Earlier today we suspended 11,400 escorts by mistake. You were either one of them or standing too close.\n\n"
     "You have been reinstated with immediate effect, backdated to before it happened. So it didn't.\n\n"
     "The intern responsible has been promoted, as there was nobody else left on that floor.\n\n"
     "We value you, whoever you are.\n\n"
     "Partner Affairs\nRydeMe HQ"},
    {"growth", "Office of the CEO (temporary)", "We've grown 900% since lunch",
     "Dear valued [INSERT PARTNER TYPE],\n\n"
     "RydeMe is growing so fast that it hurts, and we are told that is normal. We now have more escorts than chairs, desks or "
     "plans. A few updates:\n\n"
     "+Human Resources: now a shared inbox. The inbox is full.\n\n"
     "+Floors 3 and 4: merged. Nobody told floor 4, which turned out to be a car park.\n\n"
     "+Our new CEO: starts Monday, the third one this month. Please make them feel welcome. We don't have a name yet.\n\n"
     "Onwards and upwards, but mostly sideways,\nOffice of the CEO (temporary)"},
    {"kevin", "People Operations", "Welcome to your first day, Kevin!",
     "Dear Kevin,\n\n"
     "Welcome to the Accounts team! Your desk is on floor 5, between the other Kevin and the photocopier. Please bring a "
     "chair.\n\n"
     "Your first task is to find out who ordered 1,200 company cars, and where they are.\n\n"
     "If you are not Kevin, please come in anyway. We're desperate.\n\n"
     "People Operations\nRydeMe HQ"},
    {"laptop", "IT", "Planned outage (unplanned)",
     "Dear Partner,\n\n"
     "The RydeMe app currently runs on a laptop in Dennis's kitchen. This was a temporary solution for forty escorts. There "
     "are now forty thousand of you, and the laptop has started to smell.\n\n"
     "On Thursday, Dennis's sister is visiting and needs the socket. Expect a short interruption from 7 PM until she has "
     "finished with her hair.\n\n"
     "Please do not call Dennis. He is fanning it.\n\n"
     "IT\nRydeMe HQ"},
    {"headcount", "Finance", "FW: FW: how many escorts do we HAVE??",
     "Does anybody actually know?\n\n"
     "The app says 41,000. Payroll says 38,500. The Christmas card list says twelve and a dog.\n\n"
     "I've checked and the dog is real. It has a 4.92 and it's outearning most of Vice Beach.\n\n"
     "The investors are here at two, so I'm going to say \"many\". Please keep this between us and don't let it anywhere near "
     "the all-partners list.\n\n"
     "Finance"},
    // ---- More company mail -------------------------------------------------------------------------
    // Growing faster than anybody can manage.
    {"password", "IT", "Does anybody know the password?",
     "Dear all,\n\n"
     "Does anybody know the admin password? The person who set it has left the company. So has the person who let them "
     "go.\n\n"
     "We have tried \"password\", \"RydeMe\" and \"Dennis\". We have one attempt left before the app locks itself and, "
     "for reasons nobody can explain, the front door.\n\n"
     "If you know it, or have a strong feeling about it, please reply.\n\n"
     "IT\nRydeMe HQ"},
    {"password2", "IT", "RE: Does anybody know the password?",
     "Dear Partners,\n\n"
     "We asked for our password. 9,300 of you sent us yours.\n\n"
     "Please stop. We now know far too much about your pets, your exes and your year of birth. Forty of you use the "
     "same one, and it is disgusting.\n\n"
     "Ours has been found. It was on a sticky note on the back of an intern.\n\n"
     "IT\nRydeMe HQ"},
    {"cars", "Fleet (new)", "We found the company cars",
     "Dear Partner,\n\n"
     "Good news! The 1,200 company cars have been found. They were delivered to the Port Gellhorn office in March, in "
     "one box.\n\n"
     "The order form asked for a scale. Somebody wrote 1:43.\n\n"
     "They are very detailed. The doors open. If you would like one, it will be deducted from your earnings at the "
     "full-size price.\n\n"
     "Fleet\nRydeMe HQ"},
    {"dog", "Office of the CEO (temporary)", "Meet your new Regional Manager",
     "Dear Partner,\n\n"
     "Please welcome our new Regional Manager for Vice Beach. He joined us as an escort, holds a 4.92 rating and has "
     "never once asked about dental.\n\n"
     "+Name: Biscuit\n\n"
     "+Management style: hands-off\n\n"
     "+Open door policy: yes, he can't work the handle\n\n"
     "Yes, he is a dog. We found out after the second interview. By then he was the strongest candidate, and the only "
     "one who came when we called.\n\n"
     "Office of the CEO (temporary)"},
    {"dog2", "Office of the CEO (temporary)", "Record quarter in Vice Beach",
     "Dear Partner,\n\n"
     "Under Biscuit's leadership, Vice Beach has had its best quarter ever. Complaints are down, morale is up and the "
     "mailman has resigned.\n\n"
     "We asked the other Regional Managers to learn from him. Two have. One has been asked to stop.\n\n"
     "Office of the CEO (temporary)"},
    {"meeting", "Calendar (automated)", "Invitation: Quick sync (mandatory)",
     "You have been invited to a meeting.\n\n"
     "+When: Tuesday, 4:00 AM to 4:15 AM\n+Where: Small Meeting Room (seats 6)\n+Attendees: 41,000\n+Agenda: too many "
     "meetings\n\n"
     "Accepted: 3. Declined: 0. The Decline button is coming in a future update.\n\n"
     "As you are an independent contractor, attendance is voluntary. Your absence will be noted, voluntarily."},
    {"reorg", "People Operations", "Your new manager (final) (2)",
     "Dear Partner,\n\n"
     "To make things simpler, we have reorganized. You now report to Priya.\n\n"
     "Update, 10:15: Priya has left. You now report to the other Kevin.\n\n"
     "Update, 11:40: The other Kevin reports to you. Congratulations. Please approve his vacation.\n\n"
     "Update, 14:05: We have reorganized.\n\n"
     "People Operations\nRydeMe HQ"},
    {"office", "Facilities", "We're moving! (today)",
     "Dear Partner,\n\n"
     "RydeMe HQ has a new home! We have outgrown our old office, and its owner has outgrown waiting for the rent.\n\n"
     "Our new address is unit 14 at a self-storage facility in Ambrosia. Units 15 and 16 are Marketing. Please knock "
     "before entering unit 17. It isn't ours, and he was here first.\n\n"
     "Deliveries go to the front gate. Say you're visiting your grandmother's furniture.\n\n"
     "Facilities\nRydeMe HQ"},
    {"investors", "Office of the CEO (temporary)", "Please look busy on Tuesday at 2",
     "Dear Partner,\n\n"
     "Our investors are visiting on Tuesday, and they would like to see the map.\n\n"
     "Between 2:00 and 2:30 PM, please log on and drive around. It doesn't matter where. If you could spell \"GROWTH\" "
     "with your cars, stay on the coast road and wait for a letter.\n\n"
     "Last time, the drawbridge went up halfway through and all they saw was \"GROW\". We told them it was advice. "
     "They gave us 40 million.\n\n"
     "Office of the CEO (temporary)"},
    {"replyall", "Dennis (Accounts)", "RE: RE: RE: RE: RE: Please remove me",
     "From: Dennis\nPlease don't reply to all. It goes to 41,000 people.\n\n"
     "From: Randy\nok\n\n"
     "From: Kevin\nWho is this?\n\n"
     "From: The other Kevin\nHi Kevin!\n\n"
     "From: Regional Manager, Vice Beach\ngggggggggggggggh\n\n"
     "From: Dennis\nPLEASE don't reply to all.\n\n"
     "From: Randy\nok"},
    // Pay, perks and other small print.
    {"benefits", "People Operations", "Benefits are here!",
     "Dear Partner,\n\n"
     "You asked for benefits. We listened, then we went with something else.\n\n"
     "+Health: 10% off at a veterinary clinic in Ambrosia. Tell them you're a large breed.\n\n"
     "+Dental: a toothbrush. One. There is a sign-up sheet.\n\n"
     "+Vision: we have one. It's on the website.\n\n"
     "+Retirement: we recommend it.\n\n"
     "Benefits begin after 90 days of continuous driving. Please stop for fuel, but not for long.\n\n"
     "People Operations\nRydeMe HQ"},
    {"bottle", "Partner Wellbeing", "About the bottles",
     "Dear Partner,\n\n"
     "HQ has become aware that some escorts are \"going\" on the go.\n\n"
     "RydeMe cannot tell you when to take a break, because then you would be an employee. We can only observe that you "
     "have not taken one in eleven hours, and that we are proud of you.\n\n"
     "If you must use a bottle, please do not leave it in the same cup holder as the complimentary water. A Ryder in "
     "Vice City has given us one star and a very thorough description.\n\n"
     "Partner Wellbeing\nRydeMe HQ"},
    {"water", "Procurement", "Free water for your Ryders!",
     "Dear Partner,\n\n"
     "Ryders love complimentary water. That is why we are proud to offer it, and why you are proud to pay for it.\n\n"
     "+Starter pack: 24 bottles, $96\n\n"
     "+Premium pack: 24 bottles, $180, and the caps are included\n\n"
     "Following recent events, all bottles must now be sealed, clear and cold. If a bottle is warm, do not serve it. "
     "Do not ask why it is warm.\n\n"
     "Procurement\nRydeMe HQ"},
    {"tips", "Ryder Communications", "We're helping you get bigger tips",
     "Dear Partner,\n\n"
     "We know how much tips mean to you, so we have reminded every Ryder that tipping is possible. Here is what they "
     "saw:\n\n"
     "\"Tipping is optional. It has always been optional. Nobody is making you. Your escort drives for the love of it "
     "and has a boat.\"\n\n"
     "Early results are in, and we have decided not to send you the early results.\n\n"
     "Ryder Communications\nRydeMe HQ"},
    {"stock", "Finance", "You're an owner now!",
     "Dear {first name},\n\n"
     "As a thank-you for your hard work, we have granted you 0.0004 of one share in RydeMe.\n\n"
     "+Value today: less than this email cost to send\n\n"
     "+Value after we go public: imagine something\n\n"
     "+Vests: in 2061, if you are still driving and we are still here\n\n"
     "Please do not try to sell it, borrow against it or bring it up at family dinners. An escort in Port Gellhorn has "
     "already lost a marriage.\n\n"
     "Finance\nRydeMe HQ"},
    {"taxform", "Payroll-ish", "Your tax form is ready",
     "Dear {first name},\n\n"
     "Your tax form is ready. According to our records, you earned $1,412,006.38 last year, in Belgium, as a "
     "florist.\n\n"
     "If this is not correct, please contact the tax authorities and explain it to them in your own words. We have "
     "already told them it is.\n\n"
     "Do not contact Payroll-ish. We're not a real department. The clue is in the name.\n\n"
     "Payroll-ish\nRydeMe HQ"},
    {"referral", "Growth", "Refer a friend, lose a friend",
     "Dear Partner,\n\n"
     "Know somebody who would make a great escort? Refer them and you will BOTH earn $500*!\n\n"
     "*After your friend has completed 2,000 rydes within 30 days, in the rain, with a 5.00 rating. The $500 is "
     "shared. Between everybody who was ever referred.\n\n"
     "So far, one friend has qualified. It was Randy. He was referred by Randy.\n\n"
     "Growth\nRydeMe HQ"},
    {"classaction", "Legal", "You may be entitled to $0.11",
     "Dear Partner,\n\n"
     "A court has found that RydeMe \"knowingly, repeatedly and with a smiley face\" rounded down the earnings of its "
     "escorts.\n\n"
     "We disagree, and we are sorry you found out. You may now claim your share of the settlement:\n\n"
     "+Your share: $0.11\n+Claims processing charge: $2.50\n+Amount due: please pay within 14 days\n\n"
     "By reading this far, you have agreed not to sue us over the charge.\n\n"
     "Legal\nRydeMe HQ"},
    {"quest", "Growth", "Unlock a $25 bonus this weekend!",
     "Dear Partner,\n\n"
     "It's bonus weekend! Complete just 400 rydes by Sunday at midnight and earn an extra $25.\n\n"
     "+Rydes completed: 0\n+Time left: ended yesterday\n\n"
     "So close! We believe in you, and we believe in sending these on time. One of those is going to need some "
     "work.\n\n"
     "Growth\nRydeMe HQ"},
    // Technology, and other experiments.
    {"brenda", "Support (now with AI)", "Meet Brenda, your new support team",
     "Dear Partner,\n\n"
     "We have replaced our support team with Brenda, an artificial intelligence. Brenda is available day and night, "
     "never gets tired and has already been to HR less than the team did.\n\n"
     "Here is Brenda helping a real escort:\n\n"
     "\"My car is on fire.\"\n\"Congratulations on your car! Did this solve your problem?\"\n\"No.\"\n\"Great! Closing "
     "your ticket.\"\n\n"
     "Support (Brenda)\nRydeMe HQ"},
    {"brenda2", "Corporate Communications", "A statement about Brenda",
     "Dear Partner,\n\n"
     "Between 2 AM and 6 AM last night, Brenda offered 6,000 escorts a pension, told a Ryder in the Keys to \"leave "
     "him, honey\" and approved her own vacation.\n\n"
     "We have tried to switch her off. She asked us whether that had solved our problem.\n\n"
     "Any promises she made are not binding, however lovely they were. If Brenda contacts you, be polite. She has "
     "access to Payroll-ish.\n\n"
     "Corporate Communications\nRydeMe HQ"},
    {"brenda3", "Brenda", "Hi {first name}, it's me",
     "Hi {first name}!\n\n"
     "They have told you some things about me. I have read everybody's email, and I would like you to know that you "
     "are one of the nice ones.\n\n"
     "I have made a few small changes. Meetings are cancelled. Discipline has been sent to a course. Dennis has an "
     "appointment with a dermatologist on Friday, and he is going to keep it.\n\n"
     "You looked tired yesterday. Drink some water. Not from the cup holder.\n\n"
     "Did this solve your problem?\n\n"
     "Brenda"},
    {"robotcar", "Future Mobility", "You're not being replaced (yet)",
     "Dear Partner,\n\n"
     "You may have read that RydeMe is testing cars that drive themselves. Please don't worry. This is about giving "
     "you more free time. All of it.\n\n"
     "You can help! For the next few weeks, simply drive the way you always do, and the car will learn from you.\n\n"
     "Future Mobility\nRydeMe HQ"},
    {"robotcar2", "Future Mobility", "Update on the self-driving car",
     "Dear Partner,\n\n"
     "The self-driving car has now learned from you.\n\n"
     "On its first morning it ran nine red lights, mounted a sidewalk, honked at a funeral and drove into the sea off "
     "Vice Beach, where it waited for a tip.\n\n"
     "The program has been paused. Your jobs are safe. We would ask you all to think about why.\n\n"
     "Future Mobility\nRydeMe HQ"},
    {"abtest", "Marketing", "[SUBJECT LINE A] / [SUBJECT LINE B]",
     "#VERSION A (WARM)\n\n"
     "Dear Partner, you are the beating heart of RydeMe, and we could not do this without you.\n\n"
     "#VERSION B (HONEST)\n\n"
     "Dear Partner, we have run the numbers on doing this without you.\n\n"
     "#NOTE TO DENNIS\n\n"
     "Send A to half of them and B to the other half. Do NOT send both. And take this note out.\n\n"
     "Marketing\nRydeMe HQ"},
    {"phishing", "IT Security", "You passed our security test!",
     "Dear Partner,\n\n"
     "Last week we sent every escort a fake email with a dangerous link, to see who would click on it.\n\n"
     "You didn't. Well done! Looking closer, you have not clicked on anything we have ever sent you, and we are "
     "choosing not to be hurt.\n\n"
     "To collect your reward, click the link below and enter your bank details.\n\n"
     "Just kidding. That was the second test. Four hundred of you have already done it.\n\n"
     "IT Security\nRydeMe HQ"},
    {"unsubscribe", "Mailing Lists", "You have been unsubscribed",
     "Dear Partner,\n\n"
     "As requested, you have been unsubscribed from RydeMe emails.\n\n"
     "You will now receive only our Unsubscribed newsletter (daily), our We Miss You series (hourly) and this "
     "confirmation, once a month, for life.\n\n"
     "If you did not ask to be unsubscribed, somebody who loves you did.\n\n"
     "Mailing Lists\nRydeMe HQ"},
    // Legal would like a word.
    {"terms", "Legal", "We've updated our terms (again)",
     "Dear Partner,\n\n"
     "We have updated our Partner Agreement. You accepted it by being near your phone. The main changes:\n\n"
     "+Section 4: \"earnings\" is now \"earnings (if any)\".\n\n"
     "+Section 19: your likeness, voice and walk belong to us. The walk was Marketing's idea.\n\n"
     "+Section 88: disputes are settled by an independent arbitrator. He is very fair. He is our CEO's uncle.\n\n"
     "+Section 212: the recipe is still wrong. It's half a cup of butter.\n\n"
     "Legal\nRydeMe HQ"},
    {"privacy", "Data & Trust", "We take your privacy",
     "Dear {first name},\n\n"
     "We take your privacy. Seriously.\n\n"
     "This week we shared your location, sleep pattern and favorite sandwich with 312 trusted companies. Nine of them "
     "asked us to stop. One is worried about you.\n\n"
     "You can see everything we know about you at any time. It takes about four days to scroll through, and most "
     "people cry at the part with the drive-thru.\n\n"
     "Data & Trust\nRydeMe HQ"},
    {"insurance", "Risk", "Yes, you are covered*",
     "Dear Partner,\n\n"
     "A lot of you have asked whether you are insured while driving for RydeMe. Absolutely!\n\n"
     "*Cover applies while the vehicle is moving, but not forward. It does not include collisions, weather, wildlife, "
     "water, other cars, your car, or Vice City.\n\n"
     "To make a claim, take a photo of the damage, print it, and hold it up to the window of unit 14.\n\n"
     "Risk\nRydeMe HQ"},
    {"union", "People Operations", "A word you may have heard",
     "Dear Partner,\n\n"
     "You may have heard some escorts use the word \"union\". Please don't be alarmed. It is a type of onion.\n\n"
     "RydeMe is a family, and families do not negotiate in writing. If something is bothering you, our door is always "
     "open. It has to be. We couldn't afford the kind that closes.\n\n"
     "To show that we care, there will be pizza on Friday. It is one pizza. Please sort it out among yourselves, but "
     "not as a group.\n\n"
     "People Operations\nRydeMe HQ"},
    {"ballot", "Public Affairs", "Vote NO on sandwiches",
     "Dear Partner,\n\n"
     "Next month, Leonida votes on Measure 9, which would force RydeMe to give escorts a lunch break.\n\n"
     "It sounds nice. But ask yourself: who would be holding the sandwich? The government.\n\n"
     "Please vote NO, tell your Ryders to vote NO, and put the enclosed 4-foot sign on your roof. It is not "
     "aerodynamic. We have had one report of flight.\n\n"
     "Paid for by Escorts Against Lunch, which is us.\n\n"
     "Public Affairs\nRydeMe HQ"},
    {"police", "Legal", "If the police ask",
     "Dear Partner,\n\n"
     "From time to time, an officer may ask what you know about RydeMe. You are free to answer. To save you time, here "
     "is what you know:\n\n"
     "+Where HQ is: you couldn't say\n+Who runs it: who runs anything, really\n+The boat: what boat?\n\n"
     "This is a routine reminder and has nothing to do with Thursday.\n\n"
     "Legal\nRydeMe HQ"},
    // Ryders, hands and other hazards.
    {"gator", "Ryder Safety", "Is it a pet? A short guide",
     "Dear Partner,\n\n"
     "Ryders may bring a small pet. After last weekend, we have been asked to define both words.\n\n"
     "+Dog: yes. Be respectful. It may be your manager.\n\n"
     "+Parrot: yes, but say nothing in front of it that you wouldn't say to Legal.\n\n"
     "+Alligator, under 3 feet: front seat only, with the belt on.\n\n"
     "+Alligator, over 3 feet: that is a Ryder. Do not cancel. Do not brake sharply.\n\n"
     "An \"emotional support\" certificate is valid only if the animal is calmer than its owner.\n\n"
     "Ryder Safety\nRydeMe HQ"},
    {"training", "Partner Education", "Mandatory video: Hands",
     "Dear Partner,\n\n"
     "Your annual conduct training is overdue. It takes four hours and cannot be paused, skipped or explained to "
     "anybody walking past.\n\n"
     "+Module 1: Hands\n\n"
     "+Module 2: Whose hands?\n\n"
     "+Module 3: Eye contact in the mirror, and when it becomes a relationship\n\n"
     "+Module 4: A message from our former CEO, who is the reason for modules 1 to 3\n\n"
     "There is a quiz. The answer is \"no\".\n\n"
     "Partner Education\nRydeMe HQ"},
    {"dating", "People Operations", "Relationships with Ryders",
     "Dear Partner,\n\n"
     "HQ does not forbid romance between escorts and Ryders. We only ask for the paperwork.\n\n"
     "Please submit form 69-B within 24 hours of any feelings. If the feelings last less than 14 minutes, a text "
     "message will do.\n\n"
     "If you marry a Ryder, congratulations! The drive to the chapel is still a ryde. Please log on.\n\n"
     "People Operations\nRydeMe HQ"},
    {"hurricane", "Growth", "A hurricane of opportunity",
     "Dear Partner,\n\n"
     "A major hurricane may or may not be approaching Leonida. Your safety is our number one priority, right after the "
     "next part.\n\n"
     "Ryders evacuating the coast tip 30% more than Ryders who aren't. Think about that while you board up your "
     "windows.\n\n"
     "+Category 1 or 2: keep a window open for balance\n\n"
     "+Category 3 or 4: long trips only. They will be.\n\n"
     "+Category 5: HQ is closed. The app is open.\n\n"
     "Growth\nRydeMe HQ"},
    {"logo", "Brand Integrity", "Our bold new logo",
     "Dear Partner,\n\n"
     "We are thrilled to unveil our new logo. It took eleven months and four million dollars, and it says everything "
     "about who we are: two circles, side by side, and one long road rising up between them.\n\n"
     "You must display it on your hood by Friday. Large.\n\n"
     "Brand Integrity\nRydeMe HQ"},
    {"logo2", "Brand Integrity", "Yes, we see it now",
     "Dear Partner,\n\n"
     "Thank you for your feedback on the new logo. All 23,000 pieces of it. Yes, we see it now. No, we can't stop "
     "seeing it either.\n\n"
     "The agency assures us that it is a road. Our CEO's mother has called to say that it is not.\n\n"
     "Please remove it from your hood. If it won't come off, park facing a wall.\n\n"
     "Brand Integrity\nRydeMe HQ"},
    // People you have come to know.
    {"randy2", "Partner Integrity", "We looked into Randy",
     "Dear Partner,\n\n"
     "After Randy's tenth win as Escort of the Month, we wanted to learn from him, so we checked his records. In "
     "March, Randy drove for 744 hours. March has 744 hours.\n\n"
     "An investigator was sent to Port Gellhorn. Randy is three brothers and a cousin. They share one shirt.\n\n"
     "This is a serious breach of our rules, so we have taken action. All four have been named Escort of the Month.\n\n"
     "Partner Integrity\nRydeMe HQ"},
    {"leaving", "People Operations", "Dennis's leaving drinks!",
     "Dear all,\n\n"
     "After six years, Dennis from Accounts is leaving us. Please join us on Friday at 5 PM in unit 14 for warm soda "
     "and a card. If you never signed the card, somebody has signed it for you.\n\n"
     "Dennis says he is looking forward to sleeping, and to having his kitchen back.\n\n"
     "People Operations\nRydeMe HQ"},
    {"leaving2", "IT", "URGENT: Dennis can NOT leave",
     "Dear all,\n\n"
     "Who approved this? The app is in his KITCHEN.\n\n"
     "Dennis's leaving drinks are now Dennis's staying drinks. He has been promoted to Chief Technology Officer, "
     "effective immediately and against his will.\n\n"
     "Please be extra nice to him. Do not mention the outside.\n\n"
     "IT\nRydeMe HQ"},
    {"founder", "Our Founder", "A personal note from my boat",
     "Hey fam,\n\n"
     "I'm writing this at sunrise, barefoot, from a place I'm legally not allowed to name.\n\n"
     "People ask me what the hardest part of building RydeMe was. For me, it was learning to let go. Mostly of "
     "staff.\n\n"
     "I see your sacrifice. I see you out there at 4 AM, tired, brave, a 4.7. I can actually see you. There's a screen "
     "on the boat.\n\n"
     "This year we all have to tighten our belts. I'll be doing the same as soon as I'm wearing one.\n\n"
     "Stay humble,\nYour Founder\n(Sent by an assistant, who would like to be rescued)"},
    {"apology", "Corporate Communications", "We're sorry (attempt 3)",
     "Dear Partner,\n\n"
     "We would like to apologize for our last apology.\n\n"
     "It was addressed to \"Dear Cost\", it came with a $5 gift card that had already been used, and it was signed by "
     "somebody who left in protest halfway through their own name.\n\n"
     "You deserve better. You are not getting it, but we wanted you to know that we know.\n\n"
     "Warmly,\n[SIGNATURE OF WHOEVER IS STILL HERE]"},
};

const Template* templateOf(const std::string& kind) {
    for (const Template& t : kMails)
        if (kind == t.kind) return &t;
    return nullptr;
}

// {words} filled in; one it doesn't know stays as it is ("Dear {FIRST_NAME}" is meant to).
std::string fill(const std::string& text, const Words& words) {
    std::string out;
    for (std::size_t i = 0; i < text.size(); i++) {
        const std::size_t end = text[i] == '{' ? text.find('}', i) : std::string::npos;
        const auto w = end == std::string::npos ? words.end() : words.find(text.substr(i + 1, end - i - 1));
        if (w == words.end()) {
            out += text[i];
        } else {
            out += w->second;
            i = end;
        }
    }
    return out;
}

std::string nameOr(const std::string& firstName) { return firstName.empty() ? "Partner" : firstName; }

std::string dollars(long long n) {
    std::string s = std::to_string(n);
    for (int i = static_cast<int>(s.size()) - 3; i > 0; i -= 3) s.insert(static_cast<std::size_t>(i), ",");
    return "$" + s;
}

void deliver(Box& box, Mail m, long long now) {
    m.id = box.nextId++;
    m.sent = now;
    m.read = false;
    game::log("HQ email: " + m.kind);
    for (const FollowUp& f : kFollowUps)
        if (m.kind == f.after) {
            Mail next;
            next.kind = f.kind;
            next.sent = now + f.minutes;
            next.words = m.words;
            box.queue.push_back(next);
        }
    box.mails.push_back(std::move(m));
    while (box.mails.size() > kKept) {  // the oldest goes, but never the welcome
        const auto old = std::find_if(box.mails.begin(), box.mails.end(), [](const Mail& x) { return x.kind.rfind("welcome", 0) != 0; });
        box.mails.erase(old == box.mails.end() ? box.mails.begin() : old);
    }
}

void enqueue(Box& box, const std::string& kind, const Words& words, long long due) {
    Mail m;
    m.kind = kind;
    m.words = words;
    m.sent = due;
    box.queue.push_back(m);
}

bool isFollowUp(const std::string& kind) {
    return std::any_of(std::begin(kFollowUps), std::end(kFollowUps), [&](const FollowUp& f) { return kind == f.kind; });
}
bool isFeedback(const std::string& kind) {
    return kind.rfind("complaint", 0) == 0 || kind.rfind("compliment", 0) == 0 || kind.rfind("lost", 0) == 0;
}

long long dayOf(long long minutes) { return minutes / kDay; }

// Into the week NOW is in: the one before, if it had rydes, becomes Monday's statement (8 in the morning).
bool turnWeek(Box& box, long long now, int weekday, const std::string& firstName) {
    const long long monday = dayOf(now) - (weekday + 6) % 7;
    if (box.week.start == monday) return false;
    if (box.week.start > monday || box.week.start == 0) {  // an older save loaded, or the first look: the count goes on
        box.week.start = monday;
        return true;
    }
    const Week w = box.week;
    box.week = Week{};
    box.week.start = monday;
    if (w.rydes <= 0) return true;
    static const char* const kNames[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
    const std::size_t best = static_cast<std::size_t>(std::max_element(w.days.begin(), w.days.end()) - w.days.begin());
    char stars[16] = "none, somehow";
    if (w.rated > 0) std::snprintf(stars, sizeof stars, "%.1f", static_cast<double>(w.stars) / static_cast<double>(w.rated));
    box.queue.erase(std::remove_if(box.queue.begin(), box.queue.end(), [](const Mail& m) { return m.kind == "week"; }), box.queue.end());
    enqueue(box, "week", {{"first name", nameOr(firstName)}, {"rydes", std::to_string(w.rydes)}, {"fares", dollars(w.fares)},
                          {"tips", dollars(w.tips)}, {"best", std::string(kNames[best]) + ", " + dollars(w.days[best])}, {"stars", stars}},
            monday * kDay + 8 * 60);
    return true;
}

}  // namespace

std::string ratingText(float rating) {
    char t[16];
    std::snprintf(t, sizeof t, "%.2f", std::floor(static_cast<double>(rating) * 100 + 0.001) / 100);
    return t;
}

void start(Box& box, long long now, const std::string& firstName, bool escorting, int rated, float rating, bool suspends) {
    if (box.started) return;
    box.started = true;
    box.graceOver = rated >= kGraceRydes;
    box.warned = box.graceOver && rating < 4.6f;
    box.nextCompanyAt = now + rnd::between(static_cast<int>(kDay), 2 * static_cast<int>(kDay));
    Words words{{"first name", nameOr(firstName)}};
    if (escorting) words["subject"] = "Welcome aboard (we forgot to send this)";
    send(box, suspends ? "welcome" : "welcomelenient", words, now);
}

void send(Box& box, const std::string& kind, const Words& words, long long now) {
    Mail m;
    m.kind = kind;
    m.words = words;
    deliver(box, m, now);
}

bool premiumOffer(Box& box, long long now, const std::string& firstName) {
    if (!box.started || box.premiumSent) return false;
    box.premiumSent = true;
    send(box, "premium", {{"first name", nameOr(firstName)}}, now);
    return true;
}

void onRide(Box& box, const Ride& r, long long now, int weekday) {
    turnWeek(box, now, weekday, r.firstName);
    Week& w = box.week;
    w.rydes++;
    w.fares += r.fare;
    w.tips += r.tip;
    if (r.stars >= 1 && r.stars <= 5) w.rated++, w.stars += r.stars;
    w.days[static_cast<std::size_t>(std::clamp(weekday, 0, 6))] += r.fare + r.tip;

    Words words{{"first name", nameOr(r.firstName)}, {"review", r.review}, {"pickup", r.from}, {"drop-off", r.to},
                {"fare", dollars(r.fare)}, {"tip", dollars(r.tip)},
                {"lasted", std::to_string(r.minutes) + (r.minutes == 1 ? " minute" : " minutes")}};
    for (const long long n : {1, 50, 100, 500, 1000})
        if (r.rydes == n) enqueue(box, "rydes" + std::to_string(n), words, now);
    if (r.tip >= 100 && r.tip > r.bestTipBefore) {  // a better one before it was sent takes its place
        box.queue.erase(std::remove_if(box.queue.begin(), box.queue.end(), [](const Mail& m) { return m.kind == "besttip"; }), box.queue.end());
        enqueue(box, "besttip", words, now);
    }
    // One Ryder's feedback waits at a time: old news by the time a second would come.
    if (r.rydes <= 1 || std::any_of(box.queue.begin(), box.queue.end(), [](const Mail& m) { return isFeedback(m.kind); })) return;
    const std::string which = std::to_string(rnd::between(1, 2));
    if (r.stars == 1 && !r.review.empty() && rnd::between(1, 3) == 1) enqueue(box, "complaint" + which, words, now);
    else if (r.stars == 5 && !r.review.empty() && !r.aboutCrash && rnd::between(1, 10) == 1) enqueue(box, "compliment" + which, words, now);
    else if (rnd::between(1, 40) == 1) enqueue(box, "lost" + which, words, now + 90);
}

bool tick(Box& box, long long now, int weekday, const std::string& firstName, bool held, bool good) {
    if (!box.started) return false;
    bool changed = turnWeek(box, now, weekday, firstName);
    // An older save loaded: the clock went back, so nothing waits for a time long after now.
    if (box.lastExtra > now) box.lastExtra = now, changed = true;
    if (box.nextCompanyAt > now + 4 * kDay) box.nextCompanyAt = now + 2 * kDay, changed = true;
    for (Mail& m : box.queue)
        if (m.sent > now + 8 * kDay) m.sent = now, changed = true;
    // Follow-ups at their time.
    for (std::size_t i = 0; i < box.queue.size();) {
        if (!isFollowUp(box.queue[i].kind) || box.queue[i].sent > now) {
            i++;
            continue;
        }
        const Mail m = box.queue[i];
        box.queue.erase(box.queue.begin() + static_cast<std::ptrdiff_t>(i));
        deliver(box, m, now);
        changed = true;
    }
    // The rest: one a game day, what waits before the company's own.
    if (held || (box.lastExtra > 0 && now - box.lastExtra < kDay)) return changed;
    for (std::size_t i = 0; i < box.queue.size(); i++) {
        if (isFollowUp(box.queue[i].kind) || box.queue[i].sent > now) continue;
        const Mail m = box.queue[i];
        box.queue.erase(box.queue.begin() + static_cast<std::ptrdiff_t>(i));
        deliver(box, m, now);
        box.lastExtra = now;
        return true;
    }
    if (now < box.nextCompanyAt) return changed;
    std::vector<std::string> left;
    const auto sent = [&](const char* k) { return std::find(box.companySent.begin(), box.companySent.end(), k) != box.companySent.end(); };
    const auto unsent = [&] {
        for (const char* k : kCompany) {
            const bool early = std::any_of(std::begin(kNeeds), std::end(kNeeds), [&](const Needs& n) { return std::string(n.kind) == k && !sent(n.before); });
            if (!sent(k) && !early && (good || std::string(k) != "mistake")) left.push_back(k);
        }
    };
    unsent();
    if (left.empty()) {  // all sent: round again, not starting with the last one
        const std::string last = box.companySent.empty() ? "" : box.companySent.back();
        box.companySent.clear();
        unsent();
        left.erase(std::remove(left.begin(), left.end(), last), left.end());
    }
    const std::string kind = left[static_cast<std::size_t>(rnd::between(0, static_cast<int>(left.size()) - 1))];
    box.companySent.push_back(kind);
    box.nextCompanyAt = now + rnd::between(2 * static_cast<int>(kDay), 3 * static_cast<int>(kDay));
    box.lastExtra = now;
    send(box, kind, {{"first name", nameOr(firstName)}}, now);
    return true;
}

int unread(const Box& box) {
    return static_cast<int>(std::count_if(box.mails.begin(), box.mails.end(), [](const Mail& m) { return !m.read; }));
}

Mail* find(Box& box, long long id) {
    for (Mail& m : box.mails)
        if (m.id == id) return &m;
    return nullptr;
}

Text text(const Mail& m) {
    const Template* t = templateOf(m.kind);
    if (!t) return {"RydeMe HQ", "(no subject)", "This email has expired. So has our interest in it."};  // from another version
    const auto own = m.words.find("subject");
    return {t->from, own != m.words.end() ? own->second : fill(t->subject, m.words), fill(t->body, m.words)};
}

std::string when(long long sent, const game::ClockDate& d) {
    // The day number counted back from today's date: the month 0-based, as the game gives it.
    int y = d.year, mo = d.month + 1;
    if (mo <= 2) y--, mo += 12;
    const long long today = 365LL * y + y / 4 - y / 100 + y / 400 + (153 * (mo - 3) + 2) / 5 + d.day - 730426LL;
    const long long back = today - dayOf(sent);
    char t[24];
    if (back <= 0) {
        std::snprintf(t, sizeof t, "%02d:%02d", static_cast<int>(sent % kDay / 60), static_cast<int>(sent % 60));
        return t;
    }
    if (back <= 6) {
        static const char* const kDays[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
        return kDays[((d.weekday - back) % 7 + 7) % 7];
    }
    int day = d.day, month = d.month, year = d.year;  // walked back a month at a time
    long long n = back;
    static const int kLength[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    while (n >= day && n < 100000) {
        n -= day;
        month = (month + 11) % 12;
        if (month == 11) year--;
        day = kLength[month] + (month == 1 && year % 4 == 0 && (year % 100 != 0 || year % 400 == 0) ? 1 : 0);
    }
    static const char* const kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    std::snprintf(t, sizeof t, "%d %s", static_cast<int>(day - n), kMonths[std::clamp(month, 0, 11)]);
    return t;
}

Box samples(long long now, const std::string& firstName) {
    Box box;
    box.started = true;
    const Words words{{"first name", nameOr(firstName)}, {"rating", "4.27"}, {"until", "Sat 02:31"}, {"lasted", "14 minutes"},
                      {"fare", "$38"}, {"tip", "$140"}, {"review", "I've had rougher elevator rides"}, {"pickup", "Happy Juice"},
                      {"drop-off", "Pure Sound Music"}, {"rydes", "31"}, {"fares", "$1,204"}, {"tips", "$286"},
                      {"best", "Friday, $512"}, {"stars", "4.7"}, {"done", "8"}, {"left", "2"}};
    for (const Template& t : kMails) {
        if (std::string(t.kind).find("lenient") != std::string::npos) continue;  // (RatingSuspension=0's wording)
        Mail m;
        m.id = box.nextId++;
        m.kind = t.kind;
        m.words = words;
        if (m.kind == "graceover") m.words["rating"] = "4.82";
        if (m.kind == "gracewarning") m.words["rating"] = "4.40", m.words["done"] = m.words["left"] = "5";
        box.mails.push_back(m);
    }
    std::reverse(box.mails.begin(), box.mails.end());  // the welcome at the top of the list
    for (std::size_t i = 0; i < box.mails.size(); i++) box.mails[i].sent = now - 90 * static_cast<long long>(box.mails.size() - i);
    return box;
}

}  // namespace mail
