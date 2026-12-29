// Paying the player (src/core/payments.cpp) against a stand-in for the game's accounts.
//   g++ -std=c++17 -Isrc/core src/core/payments.cpp tests/payments_test.cpp -o payments_test && ./payments_test
#undef NDEBUG
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>

#include "payments.h"

using game::Account;

static std::uint64_t t = 1000;
static long long wallet, buckMe, buckMeRoom;
static long long walletComing, buckMeComing;  // taken, not booked yet
static bool takesCash, takesBuckMe, books;
static std::vector<std::pair<Account, long long>> taken;

namespace game {
std::uint64_t milliseconds() { return t; }
void log(const std::string&) {}
long long balance(Account a) { return a == Account::Cash ? wallet : buckMe; }
bool deposit(Account a, long long n) {
    if (!(a == Account::Cash ? takesCash : takesBuckMe)) return false;
    taken.push_back({a, n});
    (a == Account::Cash ? walletComing : buckMeComing) += n;
    return true;
}
}  // namespace game

static void start(long long cash, long long bank) {
    payments::reset();
    wallet = cash, buckMe = bank, buckMeRoom = 1000000000;
    walletComing = buckMeComing = 0;
    takesCash = takesBuckMe = books = true;
    taken.clear();
}

static void run(int ms) {  // the game books what it took 100 ms later
    for (int i = 0; i < ms; i += 100) {
        payments::update();
        t += 100;
        if (!books) continue;
        wallet = std::min(payments::kWalletCap, wallet + walletComing);
        const long long fits = std::min(buckMeComing, buckMeRoom);
        buckMe += fits, buckMeRoom -= fits;
        walletComing = buckMeComing = 0;
    }
}

int main() {
    // A fare and a cash tip: each once, exactly.
    start(100, 5000);
    payments::owe(Account::BuckMe, 80);
    payments::owe(Account::Cash, 15);
    run(20000);
    assert(wallet == 115 && buckMe == 5080 && taken.size() == 2);

    // A second fare during the first one's wait.
    start(0, 0);
    payments::owe(Account::BuckMe, 80);
    run(100);
    payments::owe(Account::BuckMe, 20);
    run(20000);
    assert(buckMe == 100 && wallet == 0);

    // Cash that would pass $20,000 goes to BuckMe whole; exactly $20,000 still fits.
    start(19990, 0);
    payments::owe(Account::Cash, 10);
    run(5000);
    assert(wallet == 20000 && buckMe == 0);
    payments::owe(Account::Cash, 50);
    run(5000);
    assert(wallet == 20000 && buckMe == 50);

    // No BuckMe account: cash after three refusals, and BuckMe again once it is open.
    start(0, 0);
    takesBuckMe = false;
    payments::owe(Account::BuckMe, 80);
    run(3000);
    assert(wallet == 0);
    run(10000);
    assert(wallet == 80 && buckMe == 0);
    takesBuckMe = true;
    payments::owe(Account::BuckMe, 30);
    run(10000);
    assert(wallet == 80 && buckMe == 30);

    // BuckMe with room for part of it: the rest as cash.
    start(0, 0);
    buckMeRoom = 50;
    payments::owe(Account::BuckMe, 80);
    run(10000);
    assert(buckMe == 50 && wallet == 30);

    // BuckMe that takes it but books nothing: cash.
    start(0, 700);
    buckMeRoom = 0;
    payments::owe(Account::BuckMe, 80);
    run(5000);
    assert(wallet == 0);
    run(15000);
    assert(buckMe == 700 && wallet == 80);

    // Both full: owed until there is room, nothing lost and nothing paid over the cap.
    start(20000, 0);
    takesBuckMe = false;
    payments::owe(Account::BuckMe, 80);
    run(60000);
    assert(wallet == 20000 && taken.empty());
    wallet = 19950;
    run(5000);
    assert(wallet == 20000);
    wallet = 1000;
    run(5000);
    assert(wallet == 1030);

    // Cash refused: BuckMe. Both refused: owed, then paid once the game takes it again.
    start(0, 0);
    takesCash = false;
    payments::owe(Account::Cash, 15);
    run(20000);
    assert(buckMe == 15 && wallet == 0);
    start(0, 0);
    takesCash = takesBuckMe = false;
    payments::owe(Account::Cash, 15);
    run(60000);
    takesCash = true;
    run(40000);
    assert(wallet == 15 && buckMe == 0);

    // Cash taken but never seen (another character's wallet by then): not paid twice.
    start(500, 0);
    books = false;
    payments::owe(Account::Cash, 15);
    run(60000);
    assert(taken.size() == 1);

    // No character right now: waits.
    start(-1, 0);
    payments::owe(Account::Cash, 15);
    run(10000);
    assert(taken.empty());
    wallet = 0;
    run(5000);
    assert(wallet == 15);

    // Over the most BuckMe takes at once: in parts.
    start(0, 0);
    payments::owe(Account::BuckMe, payments::kMostAtOnce + 5);
    run(10000);
    assert(buckMe == payments::kMostAtOnce + 5 && taken.size() == 2);

    std::puts("payments: all passed");
}
