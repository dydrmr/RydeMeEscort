#include "payments.h"

#include <algorithm>
#include <cstdint>
#include <string>

namespace payments {
namespace {

using game::Account;

constexpr std::uint64_t kEvery = 2000;         // ms between two tries
constexpr std::uint64_t kEveryWhenStuck = 30000;
constexpr std::uint64_t kSettle = 500;         // from the first rise of the balance to reading what arrived
constexpr std::uint64_t kArriveWithin = 10000; // the game books a deposit a moment after it took it
constexpr int kTries = 3;

struct Deposit {  // taken by the game, its arrival being watched
    bool active = false;
    Account account = Account::BuckMe;
    long long amount = 0, before = 0;
    std::uint64_t since = 0, roseAt = 0;
};

struct State {
    long long buckMe = 0, cash = 0;
    int buckMeRefusals = 0, cashRefusals = 0;
    bool buckMeOut = false;  // it took no money: cash is the only way until the next fare for BuckMe
    bool saidWaiting = false;
    std::uint64_t nextAt = 0;
    Deposit deposit;
} g;

std::string dollars(long long n) { return "$" + std::to_string(n); }

void toCash(long long amount, const std::string& why) {
    game::log("money: " + dollars(amount) + " not paid into BuckMe (" + why + "), as cash instead");
    g.buckMeOut = true;
    g.buckMeRefusals = 0;
    g.cash += amount;
}

void waiting(const std::string& why) {
    if (!g.saidWaiting) game::log("money: " + dollars(g.cash) + " still owed (" + why + "): tried again later");
    g.saidWaiting = true;
}

// Pays AMOUNT in. False when the game didn't take it.
bool pay(Account account, long long amount, long long before) {
    if (!game::deposit(account, amount)) return false;
    g.deposit = {true, account, amount, before, game::milliseconds(), 0};
    g.saidWaiting = false;
    return true;
}

// Did the deposit arrive? Only BuckMe can take less than it was given (a full account); the wallet's room was looked
// at first, and its balance is another one when the player switches character.
void watch() {
    Deposit& d = g.deposit;
    const std::uint64_t t = game::milliseconds();
    const long long now = game::balance(d.account);
    const long long rise = now < 0 ? 0 : now - d.before;
    const std::string where = d.account == Account::Cash ? " in cash" : " into BuckMe";
    if (rise > 0) {
        if (!d.roseAt) d.roseAt = t;
        if (rise < d.amount && t - d.roseAt < kSettle) return;
        d.active = false;
        game::log("money: " + dollars(d.amount) + where + " (" + std::to_string(d.before) + " -> " + std::to_string(now) + ")");
        if (d.account == Account::BuckMe && rise < d.amount) toCash(d.amount - rise, "the account is full");
        return;
    }
    if (t - d.since < kArriveWithin) return;
    d.active = false;
    if (d.account == Account::BuckMe && now == d.before) return toCash(d.amount, "the game took it, but it never arrived");
    game::log("money: " + dollars(d.amount) + where + ", taken by the game but not seen in the balance");
}

// False when nothing was paid.
bool payCash() {
    const long long have = game::balance(Account::Cash);
    if (have < 0) return false;  // no character to pay right now
    const long long room = std::max(0LL, kWalletCap - have);
    if (g.cash > room && !g.buckMeOut) {
        game::log("money: pocket cash would pass $20,000, so BuckMe instead");
        g.buckMe += g.cash;
        g.cash = 0;
        return false;
    }
    const long long amount = std::min(g.cash, room);
    if (amount == 0) {
        waiting("the wallet is full and BuckMe takes nothing");
        return false;
    }
    if (pay(Account::Cash, amount, have)) {
        g.cash -= amount;
        g.cashRefusals = 0;
        return true;
    }
    if (++g.cashRefusals < kTries) return false;
    if (g.buckMeOut) {
        waiting("the game takes neither cash nor BuckMe, ViceHook.log says why");
        g.nextAt = game::milliseconds() + kEveryWhenStuck;
        return false;
    }
    g.cashRefusals = 0;
    game::log("money: " + dollars(g.cash) + " in cash refused, so BuckMe instead");
    g.buckMe += g.cash;
    g.cash = 0;
    return false;
}

void payBuckMe() {
    const long long have = game::balance(Account::BuckMe);
    const long long amount = std::min(g.buckMe, kMostAtOnce);
    if (have >= 0 && pay(Account::BuckMe, amount, have)) {
        g.buckMe -= amount;
        g.buckMeRefusals = 0;
        return;
    }
    if (++g.buckMeRefusals < kTries) return;
    const long long all = g.buckMe;
    g.buckMe = 0;
    toCash(all, "refused, ViceHook.log says why");
}

}  // namespace

void owe(Account account, long long amount) {
    if (amount <= 0) return;
    if (account == Account::Cash) {
        g.cash += amount;
    } else {
        g.buckMe += amount;
        g.buckMeOut = false;  // tried again with each new fare
    }
    g.nextAt = 0;
}

void update() {
    if (g.deposit.active) return watch();
    if (g.buckMe <= 0 && g.cash <= 0) return;
    const std::uint64_t t = game::milliseconds();
    if (t < g.nextAt) return;
    g.nextAt = t + kEvery;
    if (g.cash > 0 && payCash()) return;  // one at a time: the next once this one has arrived
    if (g.buckMe > 0) payBuckMe();
}

void reset() { g = {}; }

}  // namespace payments
