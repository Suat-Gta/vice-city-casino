// Checks the rules and the odds of the three games. No game needed.
#include <cmath>
#include <cstdio>
#include <set>
#include "games.h"
using namespace casino;

static int g_failed, g_run;
static void check(bool ok, const char* what) {
    ++g_run;
    if (!ok) ++g_failed;
    printf("%s %s\n", ok ? "pass" : "FAIL", what);
}

static void slots() {
    long back = 0, hits = 0;
    for (int a = 0; a < SYMBOLS; ++a)
        for (int b = 0; b < SYMBOLS; ++b)
            for (int c = 0; c < SYMBOLS; ++c) {
                const long ways = static_cast<long>(kReelWeight[a]) * kReelWeight[b] * kReelWeight[c];
                back += ways * slotsPay(a, b, c);
                hits += slotsPay(a, b, c) ? ways : 0;
            }
    int weights = 0;
    for (int w : kReelWeight) weights += w;
    check(weights == kReelTotal, "slots: the reel weights add up");
    printf("     slots pay back %.2f%% exactly, a win on %.1f%% of spins\n", back / 80.0, hits / 80.0);
    check(back == 7580, "slots: 94.75% comes back");
    check(slotsPay(SEVEN, SEVEN, SEVEN) == 250 && slotsPay(CHERRY, BAR, CHERRY) == 2 && slotsPay(CHERRY, BAR, BELL) == 0 &&
              slotsPay(CHERRY, CHERRY, CHERRY) == 6 && slotsPay(BAR, BAR, BELL) == 0, "slots: the pay table");
    Rng rng(1);
    int seen[SYMBOLS] = {};
    for (int i = 0; i < 2000000; ++i) ++seen[spinReel(rng)];
    bool fair = true;
    for (int s = 0; s < SYMBOLS; ++s) fair = fair && std::abs(seen[s] / 2e6 - kReelWeight[s] / 20.0) < 0.002;
    check(fair, "slots: symbols fall as often as their weights say");
}

static Card c(int rank) { return Card{rank, 0}; }
// Dealt in the order player, dealer, player, dealer; then as drawn.
static Blackjack hand(std::vector<Card> cards) {
    static Rng rng(2);
    Blackjack b;
    b.stack(cards);
    b.deal(10, rng);
    return b;
}
static void finishDealer(Blackjack& b) {
    for (int i = 0; b.phase == Blackjack::DEALER && i < 30; ++i) b.dealerStep();
}
static void blackjack() {
    check(valueOf({c(1), c(6)}).total == 17 && valueOf({c(1), c(6)}).soft, "blackjack: ace and 6 is a soft 17");
    check(valueOf({c(1), c(6), c(13)}).total == 17 && !valueOf({c(1), c(6), c(13)}).soft, "blackjack: with a king it is a hard 17");
    check(valueOf({c(1), c(1), c(9)}).total == 21, "blackjack: two aces and 9 is 21");
    Blackjack b = hand({c(1), c(9), c(13), c(9)});
    check(b.phase == Blackjack::DONE && b.result == Blackjack::BLACKJACK && b.net() == 15, "blackjack: pays 3 to 2 at once");
    b = hand({c(1), c(1), c(13), c(12)});
    check(b.result == Blackjack::PUSH && b.net() == 0, "blackjack: two blackjacks is a push");
    b = hand({c(10), c(1), c(10), c(12)});
    check(b.phase == Blackjack::DONE && b.net() == -10, "blackjack: the dealer's blackjack ends the hand before a double");
    b = hand({c(10), c(10), c(6), c(7), c(9)});
    b.hit();
    check(b.result == Blackjack::BUST && b.net() == -10, "blackjack: 25 is bust");
    b = hand({c(10), c(1), c(8), c(6)});
    b.stand();
    finishDealer(b);
    check(b.dealer.size() == 2 && b.result == Blackjack::WIN && b.net() == 10, "blackjack: the dealer stands on a soft 17");
    b = hand({c(5), c(10), c(6), c(6), c(10), c(10)});
    check(b.canDouble(), "blackjack: two cards can be doubled");
    b.doubleDown();
    finishDealer(b);
    check(b.bet == 20 && b.player.size() == 3 && b.net() == 20, "blackjack: a won double pays twice");
    b = hand({c(2), c(10), c(3), c(6), c(4)});
    b.hit();
    const int64_t before = b.bet;
    b.doubleDown();
    check(!b.canDouble() && b.bet == before && b.player.size() == 3, "blackjack: no double after a third card");
    b = hand({c(10), c(10), c(5), c(7), c(6)});
    b.hit();
    check(b.phase == Blackjack::DEALER, "blackjack: 21 stands by itself");

    // Plain sound play without splits loses about 1% of the bet.
    Rng rng(3);
    Blackjack g;
    double won = 0;
    const int hands = 3000000;
    bool sane = true;
    for (int i = 0; i < hands; ++i) {
        g.deal(10, rng);
        while (g.phase == Blackjack::PLAYER) {
            const HandValue v = valueOf(g.player);
            const int up = g.dealer[0].rank > 10 ? 10 : g.dealer[0].rank;  // 1 is an ace
            const bool weak = up >= 2 && up <= 6;
            if (g.canDouble() && !v.soft && ((v.total == 11 && up != 1) || (v.total == 10 && up != 1 && up != 10) || (v.total == 9 && up >= 3 && up <= 6))) g.doubleDown();
            else if (v.soft ? v.total <= 17 || (v.total == 18 && (up >= 9 || up == 1)) : v.total <= 11 || (v.total == 12 && !(up >= 4 && up <= 6)) || (v.total <= 16 && !weak)) g.hit();
            else g.stand();
        }
        finishDealer(g);
        sane = sane && g.phase == Blackjack::DONE && g.result != Blackjack::NONE;
        won += g.net() / 10.0;
    }
    printf("     blackjack: sound play loses %.2f%% of the bet over %d hands\n", -100 * won / hands, hands);
    check(sane, "blackjack: every hand ends with a result");
    check(won / hands < -0.002 && won / hands > -0.02, "blackjack: the house edge is that of a real table");
}

static void roulette() {
    bool exact = true;
    for (int spot = 0; spot < SPOTS; ++spot) {
        int back = 0;
        for (int n = 0; n <= 36; ++n) back += rouletteReturns(spot, n);
        exact = exact && back == 36;
    }
    check(exact, "roulette: every bet pays back 36 of 37 (97.30%)");
    std::set<int> wheel(kWheel, kWheel + 37);
    bool alternates = true;
    for (int i = 2; i < 37; ++i) alternates = alternates && isRed(kWheel[i]) != isRed(kWheel[i - 1]);
    check(wheel.size() == 37 && *wheel.begin() == 0 && *wheel.rbegin() == 36 && alternates, "roulette: the wheel has each number once, colours in turn");
    Roulette r;
    r.chips[17] = 10;
    r.chips[BLACK] = 50;
    r.chips[DOZEN1] = 20;
    check(r.net(17) == 360 + 100 - 80 && r.net(0) == -80 && r.net(3) == 60 - 80, "roulette: several bets at once");
    std::set<int> reached{0};
    for (size_t before = 0; before != reached.size();) {
        before = reached.size();
        for (int spot : std::set<int>(reached))
            for (int d = 0; d < 4; ++d) reached.insert(moveOnBoard(spot, d == 0 ? -1 : d == 1, d == 2 ? -1 : d == 3));
    }
    check(reached.size() == SPOTS && *reached.begin() == 0 && *reached.rbegin() == SPOTS - 1, "roulette: every spot can be reached, none is outside the board");
    check(moveOnBoard(1, 0, -1) == 2 && moveOnBoard(3, 0, -1) == 3 && moveOnBoard(1, 0, 1) == DOZEN1 && moveOnBoard(36, 0, 1) == 35, "roulette: up and down follow the board");
    Rng rng(4);
    int seen[37] = {};
    for (int i = 0; i < 3700000; ++i) ++seen[rng.below(37)];
    bool fair = true;
    for (int n : seen) fair = fair && std::abs(n - 100000) < 1600;
    check(fair, "roulette: every number falls equally often");
}

int main() {
    slots();
    blackjack();
    roulette();
    printf("%s: %d of %d\n", g_failed ? "FAILED" : "PASS", g_run - g_failed, g_run);
    return g_failed ? 1 : 0;
}
