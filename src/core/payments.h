// What the player is still owed, and paying it: through game::balance and game::deposit (ViceHook's moneyGet and
// moneyAdd). A deposit the game took is never made twice.
#pragma once
#include "game.h"

namespace payments {

constexpr long long kWalletCap = 20000;        // the most pocket cash the game holds: what goes over it is lost
constexpr long long kMostAtOnce = 16777216;    // into BuckMe in one deposit

void owe(game::Account account, long long dollars);
// Each tick, on a script fiber, while the player is alive.
void update();
void reset();

}  // namespace payments
