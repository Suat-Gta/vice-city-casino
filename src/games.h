// The rules of the three games, and nothing else: no game functions, no drawing. rulestest.cpp checks the odds.
// Money is whole dollars. Every bet is a multiple of 10, so blackjack's 3 to 2 always comes out even.
#pragma once
#include <cstdint>
#include <random>
#include <vector>

namespace casino {

struct Rng {
    std::mt19937_64 engine;
    Rng() {
        std::random_device device;
        std::seed_seq seed{device(), device(), device(), device(), device(), device()};
        engine.seed(seed);
    }
    explicit Rng(uint64_t seed) : engine(seed) {}
    int below(int n) { return std::uniform_int_distribution<int>(0, n - 1)(engine); }
};

// ---------- Slots: three equal reels ----------
enum Symbol { SEVEN, BAR, BELL, PLUM, ORANGE, CHERRY, SYMBOLS };
constexpr int kReelWeight[SYMBOLS] = {1, 2, 3, 4, 4, 6};  // out of 20 on each reel
constexpr int kReelTotal = 20;
constexpr int kThreePays[SYMBOLS] = {250, 75, 30, 15, 10, 6};  // what comes back, times the bet
constexpr int kTwoCherriesPay = 2;

inline int spinReel(Rng& rng) {
    int n = rng.below(kReelTotal);
    for (int s = 0; s < SYMBOLS; ++s) {
        if (n < kReelWeight[s]) return s;
        n -= kReelWeight[s];
    }
    return CHERRY;
}
// What comes back, times the bet: 0 is a loss, 2 is twice the bet (the bet included).
inline int slotsPay(int a, int b, int c) {
    if (a == b && b == c) return kThreePays[a];
    return (a == CHERRY) + (b == CHERRY) + (c == CHERRY) == 2 ? kTwoCherriesPay : 0;
}

// ---------- Blackjack: six decks, dealer stands on every 17, blackjack pays 3 to 2, no splitting ----------
struct Card {
    int rank = 1;  // 1 ace ... 11 jack, 12 queen, 13 king
    int suit = 0;  // 0 spades, 1 hearts, 2 diamonds, 3 clubs
};
struct HandValue {
    int total = 0;
    bool soft = false;  // an ace counts as 11
};
inline HandValue valueOf(const std::vector<Card>& hand) {
    HandValue v;
    int aces = 0;
    for (const Card& c : hand) {
        v.total += c.rank > 10 ? 10 : c.rank;
        aces += c.rank == 1;
    }
    if (aces && v.total + 10 <= 21) {
        v.total += 10;
        v.soft = true;
    }
    return v;
}
inline bool isBlackjack(const std::vector<Card>& hand) { return hand.size() == 2 && valueOf(hand).total == 21; }

class Blackjack {
public:
    // With one deck, no card is twice on the table: it is shuffled before every hand.
    explicit Blackjack(size_t decks = 6) : decks_(decks) {}
    enum Phase { BETTING, PLAYER, DEALER, DONE };
    enum Result { NONE, BLACKJACK, WIN, PUSH, LOSE, BUST };

    std::vector<Card> player, dealer;
    size_t decks() const { return decks_; }
    Phase phase = BETTING;
    Result result = NONE;
    int64_t bet = 0;
    bool doubled = false;

    void deal(int64_t stake, Rng& rng) {
        if (decks_ == 1 ? !stacked_ : shoe_.size() < decks_ * 52 / 4) shuffle(rng);
        stacked_ = false;
        player.clear();
        dealer.clear();
        bet = stake;
        doubled = false;
        result = NONE;
        phase = PLAYER;
        for (int i = 0; i < 2; ++i) {
            player.push_back(draw());
            dealer.push_back(draw());
        }
        if (isBlackjack(player) || isBlackjack(dealer)) finish();
    }
    bool canDouble() const { return phase == PLAYER && player.size() == 2; }
    void hit() {
        if (phase != PLAYER) return;
        player.push_back(draw());
        const int total = valueOf(player).total;
        if (total > 21) finish();
        else if (total == 21) phase = DEALER;
    }
    void stand() {
        if (phase == PLAYER) phase = DEALER;
    }
    void doubleDown() {
        if (!canDouble()) return;
        bet *= 2;
        doubled = true;
        player.push_back(draw());
        if (valueOf(player).total > 21) finish();
        else phase = DEALER;
    }
    // One card, or the end of the hand. The screen calls it with a pause in between.
    void dealerStep() {
        if (phase != DEALER) return;
        if (valueOf(dealer).total < 17) dealer.push_back(draw());
        else finish();
    }
    // Won (+) or lost (-) once the hand is done.
    int64_t net() const {
        switch (result) {
            case BLACKJACK: return bet * 3 / 2;
            case WIN: return bet;
            case LOSE:
            case BUST: return -bet;
            default: return 0;
        }
    }
    void clear() {
        player.clear();
        dealer.clear();
        phase = BETTING;
        result = NONE;
        bet = 0;
        doubled = false;
    }
    void stack(const std::vector<Card>& nextFirst) {  // tests: the next cards, in order
        shoe_.assign(decks_ * 52, Card{});
        stacked_ = true;
        for (size_t i = 0; i < nextFirst.size(); ++i) shoe_[shoe_.size() - 1 - i] = nextFirst[i];
    }

private:
    size_t decks_;
    bool stacked_ = false;
    std::vector<Card> shoe_;

    void shuffle(Rng& rng) {
        shoe_.clear();
        for (size_t d = 0; d < decks_; ++d)
            for (int s = 0; s < 4; ++s)
                for (int r = 1; r <= 13; ++r) shoe_.push_back(Card{r, s});
        for (int i = static_cast<int>(shoe_.size()) - 1; i > 0; --i) std::swap(shoe_[i], shoe_[rng.below(i + 1)]);
    }
    Card draw() {  // a hand never needs more cards than are left when it starts
        const Card c = shoe_.back();
        shoe_.pop_back();
        return c;
    }
    void finish() {
        phase = DONE;
        const int mine = valueOf(player).total, theirs = valueOf(dealer).total;
        const bool myBlackjack = isBlackjack(player), theirBlackjack = isBlackjack(dealer);
        if (mine > 21) result = BUST;
        else if (myBlackjack && theirBlackjack) result = PUSH;
        else if (myBlackjack) result = BLACKJACK;
        else if (theirBlackjack) result = LOSE;
        else if (theirs > 21 || mine > theirs) result = WIN;
        else result = mine == theirs ? PUSH : LOSE;
    }
};

// ---------- Roulette: a single zero ----------
// Where a chip can lie: 0 to 36 the numbers, then the dozens and the even-money bets.
enum Spot { DOZEN1 = 37, DOZEN2, DOZEN3, LOW, EVEN, RED, BLACK, ODD, HIGH, SPOTS };
constexpr int kWheel[37] = {0,  32, 15, 19, 4,  21, 2,  25, 17, 34, 6,  27, 13, 36, 11, 30, 8,  23, 10,
                            5,  24, 16, 33, 1,  20, 14, 31, 9,  22, 18, 29, 7,  28, 12, 35, 3,  26};

inline bool isRed(int n) {
    switch (n) {
        case 1: case 3: case 5: case 7: case 9: case 12: case 14: case 16: case 18:
        case 19: case 21: case 23: case 25: case 27: case 30: case 32: case 34: case 36: return true;
        default: return false;
    }
}
// What comes back for each dollar on SPOT when NUMBER falls, the dollar included.
inline int rouletteReturns(int spot, int number) {
    if (spot <= 36) return spot == number ? 36 : 0;
    if (number == 0) return 0;
    switch (spot) {
        case DOZEN1: case DOZEN2: case DOZEN3: return (number - 1) / 12 == spot - DOZEN1 ? 3 : 0;
        case LOW: return number <= 18 ? 2 : 0;
        case HIGH: return number >= 19 ? 2 : 0;
        case EVEN: return number % 2 == 0 ? 2 : 0;
        case ODD: return number % 2 == 1 ? 2 : 0;
        case RED: return isRed(number) ? 2 : 0;
        case BLACK: return isRed(number) ? 0 : 2;
        default: return 0;
    }
}
struct Roulette {
    int64_t chips[SPOTS] = {};
    int64_t total() const {
        int64_t t = 0;
        for (int64_t c : chips) t += c;
        return t;
    }
    int64_t net(int number) const {
        int64_t back = 0;
        for (int s = 0; s < SPOTS; ++s) back += chips[s] * rouletteReturns(s, number);
        return back - total();
    }
    void clear() {
        for (int64_t& c : chips) c = 0;
    }
};
// The next spot when the player presses a direction. The board: 0 at the left, twelve columns of three numbers (3 on
// top), the dozens below, the even-money bets at the bottom.
inline int moveOnBoard(int spot, int dx, int dy) {
    if (spot == 0) return dx > 0 ? 2 : dy > 0 ? static_cast<int>(DOZEN1) : 0;
    if (spot <= 36) {
        const int column = (spot - 1) / 3, row = 2 - (spot - 1) % 3;
        if (dx < 0) return column == 0 ? 0 : spot - 3;
        if (dx > 0) return column == 11 ? spot : spot + 3;
        if (dy < 0) return row == 0 ? spot : spot + 1;
        if (dy > 0) return row == 2 ? DOZEN1 + column / 4 : spot - 1;
        return spot;
    }
    if (spot <= DOZEN3) {
        const int d = spot - DOZEN1;
        if (dx < 0) return d == 0 ? 0 : spot - 1;
        if (dx > 0) return d == 2 ? spot : spot + 1;
        if (dy < 0) return d * 12 + 4;
        if (dy > 0) return LOW + d * 2;
        return spot;
    }
    const int o = spot - LOW;
    if (dx < 0) return o == 0 ? spot : spot - 1;
    if (dx > 0) return o == 5 ? spot : spot + 1;
    if (dy < 0) return DOZEN1 + o / 2;
    return spot;
}

}  // namespace casino
