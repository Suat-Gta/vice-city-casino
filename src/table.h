// Playing at a table: takes the player's presses, runs the rules in games.h, draws the screen, and says what was won or
// lost. It knows nothing about the room or about where the money comes from (Bank).
#pragma once
#include <algorithm>
#include <cstdio>
#include <string>
#include "games.h"
#include "room.h"
#include "ui.h"

namespace table {

using casino::Blackjack;

enum Press { UP, DOWN, LEFT, RIGHT, ACCEPT, BACK, CLEAR, SPIN, LESS, MORE };

constexpr int64_t kSizes[] = {10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000};
constexpr int kSizeCount = static_cast<int>(sizeof kSizes / sizeof kSizes[0]);

// Money is only touched when a round is over, by what was won or lost. So a round that is cut off (the game closes, the
// mods are reloaded) costs nothing.
struct Bank {
    virtual ~Bank() = default;
    virtual bool real() const = 0;                       // the character's own cash?
    virtual int64_t balance(bool real) = 0;              // -1: can't be read
    virtual bool pay(bool real, int64_t net) = 0;        // + won, - lost; false when the game refused
};

inline std::string money(int64_t v) {
    std::string digits = std::to_string(v < 0 ? -v : v);
    for (int i = static_cast<int>(digits.size()) - 3; i > 0; i -= 3) digits.insert(static_cast<size_t>(i), ",");
    return (v < 0 ? "-$" : "$") + digits;
}

class Table {
public:
    explicit Table(Bank& bank) : bank_(bank) {}

    bool open() const { return game_ != room::NO_GAME; }
    void start(room::Game g) {
        game_ = g;
        size_ = clampSize(size_);
        idle();
        say("", 0);
        hand_.clear();
        spots_.clear();
        for (int& r : reel_) r = casino::SEVEN;
        cursor_ = 17;
        button_ = 0;
        balance_ = bank_.balance(bank_.real());
        shown_ = bank_.real();
    }
    // Leaves at once, for whatever reason. Reels or a wheel already turning have their result: it counts. An unfinished
    // hand of blackjack is called off.
    void leave() {
        if (spinning_) finishSpin();
        idle();
        hand_.clear();
        game_ = room::NO_GAME;
    }
    // The plugin is being unloaded, or another save was loaded (its cash has nothing to do with this round): nothing
    // counts, nothing is paid.
    void drop() {
        idle();
        game_ = room::NO_GAME;
    }
    // Every turn, before the presses. A change of limits or of money takes the chips off the roulette board, and waits
    // until a running round is over.
    void limits(int64_t least, int64_t most) {
        if (busy()) return;
        most = most < least ? least : most;
        const bool real = bank_.real();
        if (spots_.total() && (least != least_ || most != most_ || real != boardReal_)) {
            spots_.clear();
            say("The money or the limits changed: the board is cleared", ui::kDim);
        }
        boardReal_ = real;
        least_ = least;
        most_ = most;
        size_ = clampSize(size_);
    }

    void press(Press p) {
        if (!open()) return;
        if (p == BACK) {
            if (busy()) say("Finish this round first", ui::kDim);
            else leave();
            return;
        }
        if (p == LESS || p == MORE) return changeBet(p == MORE ? 1 : -1);
        if (game_ == room::SLOTS) pressSlots(p);
        else if (game_ == room::BLACKJACK) pressBlackjack(p);
        else pressRoulette(p);
    }
    void tick(float dt) {
        if (!open()) return;
        clock_ += dt;
        if (!busy() && (refresh_ -= dt) <= 0) {  // cash can change outside this mod too
            refresh_ = 0.5f;
            shown_ = bank_.real();
            balance_ = bank_.balance(shown_);
        }
        if (spinning_ && clock_ >= (game_ == room::SLOTS ? 1.9f : 4.2f)) finishSpin();
        if (game_ == room::BLACKJACK && hand_.phase == Blackjack::DEALER && clock_ >= 0.7f) {
            clock_ = 0;
            hand_.dealerStep();
            if (hand_.phase == Blackjack::DONE) finishHand();
        }
    }
    void draw(bool pad) {
        if (!open()) return;
        header();
        if (game_ == room::SLOTS) drawSlots();
        else if (game_ == room::BLACKJACK) drawBlackjack();
        else drawRoulette();
        if (message_[0]) ui::text(message_, 0, kY + 0.595f, 0.032f, messageColour_, ui::CENTRE);
        help(pad);
    }

    // For the tests.
    casino::Rng& rng() { return rng_; }
    Blackjack& hand() { return hand_; }
    casino::Roulette& spots() { return spots_; }
    bool busy() const { return spinning_ || (staked_ > 0); }
    int64_t bet() const { return size_; }
    int number() const { return number_; }
    const int* reels() const { return reel_; }

private:
    static constexpr float kX = -0.62f, kY = 0.13f, kW = 1.24f, kH = 0.72f;
    static constexpr const char* kNoCash = "The game doesn't say how much cash you have";
    Bank& bank_;
    casino::Rng rng_;
    room::Game game_ = room::NO_GAME;
    int64_t least_ = 10, most_ = 1000, size_ = 100, balance_ = 0;
    float clock_ = 0, refresh_ = 0;
    bool spinning_ = false;
    int64_t staked_ = 0;  // above 0: a round is running
    bool roundReal_ = false, shown_ = false, boardReal_ = false;
    char message_[96] = {};
    uint32_t messageColour_ = 0;
    int reel_[3] = {};
    Blackjack hand_;
    int button_ = 0;
    casino::Roulette spots_;
    int cursor_ = 17, number_ = -1;
    std::vector<int> history_;

    void idle() {
        spinning_ = false;
        staked_ = 0;
        clock_ = 0;
        refresh_ = 0;
    }
    void say(const char* s, uint32_t colour) {
        snprintf(message_, sizeof message_, "%s", s);
        messageColour_ = colour;
    }
    int64_t clampSize(int64_t wanted) const {
        int64_t best = least_;
        for (int64_t s : kSizes)
            if (s >= least_ && s <= most_ && s <= wanted) best = s;
        return best;
    }
    void changeBet(int by) {
        if (busy()) return;
        int64_t next = size_;
        if (by > 0) {
            for (int64_t s : kSizes)
                if (s > size_ && s <= most_) { next = s; break; }
        } else {
            for (int64_t s : kSizes)
                if (s < size_ && s >= least_) next = s;
        }
        size_ = next;
    }
    // Starts a round if there is money for it. Which money, is fixed for the whole round.
    bool stake(int64_t amount) {
        const bool real = bank_.real();
        const int64_t have = bank_.balance(real);
        shown_ = real;
        balance_ = have;
        if (have < 0) {
            say(kNoCash, ui::kRed);
            return false;
        }
        if (have < amount) {
            say("Not enough money for this bet", ui::kRed);
            return false;
        }
        roundReal_ = real;
        staked_ = amount;
        say("", 0);
        return true;
    }
    void settle(int64_t net, const char* what) {
        const bool real = roundReal_;
        idle();
        char line[96];
        if (net != 0 && !bank_.pay(real, net)) {
            say("The game refused the payment: this round doesn't count", ui::kRed);
        } else {
            if (net > 0) snprintf(line, sizeof line, "%s  You win %s", what, money(net).c_str());
            else if (net < 0) snprintf(line, sizeof line, "%s  You lose %s", what, money(-net).c_str());
            else snprintf(line, sizeof line, "%s  Your bet comes back", what);
            say(line, net > 0 ? ui::kGold : net < 0 ? ui::kDim : ui::kWhite);
        }
        shown_ = real;
        balance_ = bank_.balance(real);
        refresh_ = 0.5f;
    }

    // ---------- Slots ----------
    void pressSlots(Press p) {
        if (p == UP) changeBet(1);
        else if (p == DOWN) changeBet(-1);
        else if ((p == ACCEPT || p == SPIN) && !busy() && stake(size_)) {
            for (int& r : reel_) r = casino::spinReel(rng_);
            spinning_ = true;
            clock_ = 0;
        }
    }
    void finishSpin() {
        spinning_ = false;
        if (game_ == room::SLOTS) {
            const int back = casino::slotsPay(reel_[0], reel_[1], reel_[2]);
            settle(staked_ * back - staked_, back >= 75 ? "JACKPOT!" : back ? "Winner!" : "No luck.");
        } else {
            char what[48];
            snprintf(what, sizeof what, "%d %s.", number_, number_ == 0 ? "green" : casino::isRed(number_) ? "red" : "black");
            history_.insert(history_.begin(), number_);
            if (history_.size() > 10) history_.pop_back();
            settle(spots_.net(number_), what);
        }
    }

    // ---------- Blackjack ----------
    void pressBlackjack(Press p) {
        if (!busy()) {
            if (p == UP) changeBet(1);
            else if (p == DOWN) changeBet(-1);
            else if ((p == ACCEPT || p == SPIN) && stake(size_)) {
                hand_.deal(size_, rng_);
                button_ = 0;
                clock_ = 0;
                if (hand_.phase == Blackjack::DONE) finishHand();
            }
            return;
        }
        if (hand_.phase != Blackjack::PLAYER) return;
        const int buttons = hand_.canDouble() ? 3 : 2;
        if (p == LEFT) button_ = std::max(0, button_ - 1);
        else if (p == RIGHT) button_ = std::min(buttons - 1, button_ + 1);
        else if (p == ACCEPT) {
            if (button_ == 0) hand_.hit();
            else if (button_ == 1) hand_.stand();
            else {
                if (bank_.balance(roundReal_) < staked_ * 2) return say("Not enough money to double", ui::kRed);
                staked_ *= 2;
                hand_.doubleDown();
            }
            say("", 0);
            clock_ = 0;
            button_ = std::min(button_, hand_.canDouble() ? 2 : 1);
            if (hand_.phase == Blackjack::DONE) finishHand();
        }
    }
    void finishHand() {
        static constexpr const char* kWords[] = {"", "Blackjack!", "You beat the dealer.", "A tie.", "The dealer wins.", "Bust."};
        settle(hand_.net(), kWords[hand_.result]);
    }

    // ---------- Roulette ----------
    void pressRoulette(Press p) {
        if (busy()) return;
        if (p == LEFT || p == RIGHT || p == UP || p == DOWN) {
            cursor_ = casino::moveOnBoard(cursor_, p == LEFT ? -1 : p == RIGHT, p == UP ? -1 : p == DOWN);
        } else if (p == ACCEPT) {
            const int64_t have = bank_.balance(bank_.real());
            if (have < 0) say(kNoCash, ui::kRed);
            else if (spots_.chips[cursor_] + size_ > most_) say("That is the most you can put there", ui::kDim);
            else if (spots_.total() + size_ > have) say("Not enough money for another chip", ui::kRed);
            else {
                spots_.chips[cursor_] += size_;
                say("", 0);
            }
        } else if (p == CLEAR) {
            spots_.clear();
            say("", 0);
        } else if (p == SPIN) {
            if (spots_.total() == 0) say("Put a chip on the table first", ui::kDim);
            else if (stake(spots_.total())) {
                number_ = rng_.below(37);
                spinning_ = true;
                clock_ = 0;
            }
        }
    }

    // ---------- Drawing ----------
    void header() {
        ui::rect(kX, kY, kW, kH, ui::kPanel);
        ui::rect(kX, kY, kW, 0.006f, ui::kGold);
        const char* name = game_ == room::SLOTS ? "SLOTS" : game_ == room::BLACKJACK ? "BLACKJACK" : "ROULETTE";
        ui::text(name, kX + 0.03f, kY + 0.022f, 0.04f, ui::kWhite);
        const std::string have = balance_ < 0 ? "?" : money(balance_ - (busy() ? staked_ : 0));
        ui::text(have.c_str(), kX + kW - 0.03f, kY + 0.018f, 0.034f, ui::kWhite, ui::RIGHT);
        ui::text(shown_ ? "YOUR CASH" : "PLAY MONEY", kX + kW - 0.03f, kY + 0.056f, 0.018f, shown_ ? ui::kGold : ui::kDim, ui::RIGHT);
        const std::string bet = (game_ == room::ROULETTE ? "Chip " : "Bet ") + money(game_ == room::BLACKJACK && busy() ? staked_ : size_);
        ui::text(bet.c_str(), 0, kY + 0.024f, 0.032f, ui::kGold, ui::CENTRE);
        if (game_ == room::ROULETTE) {
            const std::string on = "On the table " + money(spots_.total());
            ui::text(on.c_str(), 0, kY + 0.06f, 0.018f, ui::kDim, ui::CENTRE);
        }
    }
    void help(bool pad) {
        const char* s;
        if (game_ == room::SLOTS) s = pad ? "A  Spin     D-pad up / down  Bet     B  Leave" : "Enter  Spin     Up / Down  Bet     Backspace  Leave";
        else if (game_ == room::ROULETTE) s = pad ? "D-pad  Move     A  Place chip     Y  Spin     X  Clear     LB / RB  Chip     B  Leave"
                                                  : "Arrows  Move     Enter  Place chip     Space  Spin     C  Clear     Q / E  Chip     Backspace  Leave";
        else if (busy()) s = pad ? "D-pad left / right  Choose     A  Confirm" : "Left / Right  Choose     Enter  Confirm";
        else s = pad ? "A  Deal     D-pad up / down  Bet     B  Leave" : "Enter  Deal     Up / Down  Bet     Backspace  Leave";
        ui::rect(kX, kY + kH - 0.052f, kW, 0.052f, 0x000000A0);
        ui::text(s, 0, kY + kH - 0.039f, 0.021f, ui::kDim, ui::CENTRE);
    }

    static void symbol(int s, float cx, float cy, float r) {
        switch (s) {
            case casino::SEVEN: ui::text("7", cx, cy - r * 1.15f, r * 2.1f, 0xD3202EFF, ui::CENTRE); break;
            case casino::BAR:
                ui::rect(cx - r, cy - r * 0.42f, r * 2, r * 0.84f, ui::kInk);
                ui::text("BAR", cx, cy - r * 0.38f, r * 0.66f, ui::kGold, ui::CENTRE);
                break;
            case casino::BELL: {
                const float p[] = {cx - r * 0.85f, cy + r * 0.5f, cx - r * 0.6f, cy + r * 0.25f, cx - r * 0.5f, cy - r * 0.35f, cx - r * 0.2f, cy - r * 0.75f,
                                   cx + r * 0.2f, cy - r * 0.75f, cx + r * 0.5f, cy - r * 0.35f, cx + r * 0.6f, cy + r * 0.25f, cx + r * 0.85f, cy + r * 0.5f};
                ui::circle(cx, cy + r * 0.6f, r * 0.2f, 0x9A6A10FF);
                ui::circle(cx, cy - r * 0.8f, r * 0.14f, 0x9A6A10FF);
                ui::poly(p, 8, 0xE2A41BFF);
                break;
            }
            case casino::PLUM:
                ui::ellipse(cx, cy + r * 0.1f, r * 0.68f, r * 0.8f, 0x6C2C91FF);
                ui::ellipse(cx - r * 0.25f, cy - r * 0.2f, r * 0.14f, r * 0.24f, 0x9A62BBFF);
                ui::line(cx, cy - r * 0.65f, cx + r * 0.2f, cy - r, r * 0.12f, 0x3F6B2AFF);
                break;
            case casino::ORANGE:
                ui::circle(cx, cy, r * 0.8f, 0xF08A1DFF);
                ui::circle(cx - r * 0.25f, cy - r * 0.25f, r * 0.15f, 0xF8B566FF);
                ui::ellipse(cx + r * 0.2f, cy - r * 0.82f, r * 0.28f, r * 0.12f, 0x3F8B2AFF);
                break;
            default:
                ui::line(cx - r * 0.42f, cy + r * 0.3f, cx + r * 0.15f, cy - r * 0.85f, r * 0.09f, 0x3F6B2AFF);
                ui::line(cx + r * 0.45f, cy + r * 0.4f, cx + r * 0.15f, cy - r * 0.85f, r * 0.09f, 0x3F6B2AFF);
                ui::circle(cx - r * 0.42f, cy + r * 0.4f, r * 0.4f, 0xC4182BFF);
                ui::circle(cx + r * 0.45f, cy + r * 0.5f, r * 0.4f, 0xDD2438FF);
                break;
        }
    }
    void drawSlots() {
        constexpr float w = 0.19f, h = 0.27f, y = kY + 0.17f, step = 0.215f, left = -0.555f;
        ui::rect(left - 0.02f, y - 0.02f, step * 2 + w + 0.04f, h + 0.04f, 0x5A1620FF);
        for (int i = 0; i < 3; ++i) {
            const float x = left + step * static_cast<float>(i);
            const bool turning = spinning_ && clock_ < 0.9f + 0.5f * static_cast<float>(i);
            const int s = turning ? (static_cast<int>(clock_ * 16) * 5 + i * 2) % casino::SYMBOLS : reel_[i];
            ui::rect(x, y, w, h, turning ? 0xDAD6CCFF : 0xF7F3E8FF);
            symbol(s, x + w / 2, y + h / 2, 0.075f);
        }
        // The pay table
        constexpr float px = 0.16f;
        ui::text("PAYS, TIMES YOUR BET", px, y - 0.02f, 0.02f, ui::kDim);
        for (int s = 0; s <= casino::SYMBOLS; ++s) {
            const float ry = y + 0.03f + 0.041f * static_cast<float>(s);
            const bool two = s == casino::SYMBOLS;
            for (int i = 0; i < (two ? 2 : 3); ++i) {
                const float ix = px + 0.022f + 0.046f * static_cast<float>(i);
                ui::rect(ix - 0.02f, ry - 0.018f, 0.04f, 0.036f, 0xF7F3E8FF);
                symbol(two ? static_cast<int>(casino::CHERRY) : s, ix, ry, 0.014f);
            }
            char pays[16];
            snprintf(pays, sizeof pays, "%d", two ? casino::kTwoCherriesPay : casino::kThreePays[s]);
            ui::text(pays, px + 0.40f, ry - 0.014f, 0.026f, ui::kWhite, ui::RIGHT);
        }
    }

    static void card(const casino::Card& c, float x, float y) {
        static constexpr const char* kRanks[] = {"", "A", "2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K"};
        static constexpr const char* kSuits[] = {"\xE2\x99\xA0", "\xE2\x99\xA5", "\xE2\x99\xA6", "\xE2\x99\xA3"};
        const uint32_t ink = c.suit == 1 || c.suit == 2 ? 0xC4182BFF : ui::kInk;
        ui::rect(x + 0.003f, y + 0.004f, 0.095f, 0.135f, 0x00000060);
        ui::rect(x, y, 0.095f, 0.135f, 0xF7F3E8FF);
        ui::text(kRanks[c.rank], x + 0.01f, y + 0.004f, 0.036f, ink);
        ui::text(kSuits[c.suit], x + 0.055f, y + 0.055f, 0.06f, ink, ui::CENTRE);
    }
    void cards(const std::vector<casino::Card>& hand, float y, bool hideSecond) {
        const int n = static_cast<int>(hand.size());
        const float step = std::min(0.105f, 0.72f / static_cast<float>(std::max(1, n)));
        const float x0 = -(step * static_cast<float>(n - 1) + 0.095f) / 2;
        for (int i = 0; i < n; ++i) {
            const float x = x0 + step * static_cast<float>(i);
            if (i == 1 && hideSecond) {
                ui::rect(x, y, 0.095f, 0.135f, 0x7E1F2CFF);
                ui::frame(x + 0.007f, y + 0.007f, 0.081f, 0.121f, 0.003f, ui::kGold);
            } else {
                card(hand[static_cast<size_t>(i)], x, y);
            }
        }
    }
    void drawBlackjack() {
        ui::rect(kX + 0.03f, kY + 0.095f, kW - 0.06f, 0.49f, ui::kFelt);
        if (hand_.phase == Blackjack::BETTING) {
            ui::text("Blackjack pays 3 to 2", 0, kY + 0.27f, 0.036f, ui::kGold, ui::CENTRE);
            ui::text("The dealer stands on 17", 0, kY + 0.32f, 0.026f, ui::kWhite, ui::CENTRE);
            return;
        }
        const bool hidden = hand_.phase == Blackjack::PLAYER;
        char label[48];
        const casino::HandValue mine = casino::valueOf(hand_.player);
        if (hidden) snprintf(label, sizeof label, "DEALER");
        else snprintf(label, sizeof label, "DEALER  %d", casino::valueOf(hand_.dealer).total);
        ui::text(label, 0, kY + 0.105f, 0.022f, ui::kWhite, ui::CENTRE);
        cards(hand_.dealer, kY + 0.135f, hidden);
        snprintf(label, sizeof label, mine.soft && mine.total < 21 ? "YOU  %d or %d" : "YOU  %d", mine.soft && mine.total < 21 ? mine.total - 10 : mine.total, mine.total);
        ui::text(label, 0, kY + 0.305f, 0.022f, ui::kWhite, ui::CENTRE);
        cards(hand_.player, kY + 0.335f, false);
        if (!hidden) return;
        static constexpr const char* kButtons[] = {"Hit", "Stand", "Double"};
        const int n = hand_.canDouble() ? 3 : 2;
        for (int i = 0; i < n; ++i) {
            const float x = (static_cast<float>(i) - static_cast<float>(n - 1) / 2) * 0.2f;
            const bool on = i == button_;
            ui::rect(x - 0.09f, kY + 0.505f, 0.18f, 0.055f, on ? ui::kGold : 0x0A2F22FF);
            ui::text(kButtons[i], x, kY + 0.515f, 0.03f, on ? ui::kInk : ui::kWhite, ui::CENTRE);
        }
    }

    static uint32_t colourOf(int n) { return n == 0 ? ui::kGreen : casino::isRed(n) ? ui::kRed : ui::kBlack; }
    void wheel(float cx, float cy, float r) {
        constexpr float kTurn = 6.2831853f, kSlice = kTurn / 37;
        const float top = -kTurn / 4;
        ui::circle(cx, cy, r * 1.08f, 0x5B3A1CFF);
        int pocket = 0;
        for (int i = 0; i < 37; ++i) {
            if (casino::kWheel[i] == number_) pocket = i;
            const float a = top + (static_cast<float>(i) - 0.5f) * kSlice, b = a + kSlice;
            const float p[] = {cx, cy, cx + r * std::cos(a), cy + r * std::sin(a), cx + r * std::cos(b), cy + r * std::sin(b)};
            ui::poly(p, 3, colourOf(casino::kWheel[i]));
        }
        ui::circle(cx, cy, r * 0.62f, 0x3A2714FF);
        ui::circle(cx, cy, r * 0.12f, ui::kGold);
        if (number_ < 0) return;
        float left = 0;
        if (spinning_) {
            const float t = std::min(1.0f, clock_ / 3.8f);
            left = (1 - t) * (1 - t) * kTurn * 7;
        }
        const float a = top + static_cast<float>(pocket) * kSlice - left;
        ui::circle(cx + r * 0.86f * std::cos(a), cy + r * 0.86f * std::sin(a), r * 0.065f, 0xFFFFFFFF);
        if (!spinning_) {
            char n[8];
            snprintf(n, sizeof n, "%d", number_);
            ui::rect(cx - 0.032f, cy - 0.027f, 0.064f, 0.054f, colourOf(number_));
            ui::text(n, cx, cy - 0.022f, 0.04f, ui::kWhite, ui::CENTRE);
        }
    }
    // Where a spot is on the board.
    static void spotBox(int s, float* x, float* y, float* w, float* h) {
        constexpr float left = -0.51f, top = kY + 0.325f, cw = 0.085f, ch = 0.05f;
        if (s == 0) { *x = left - 0.07f; *y = top; *w = 0.07f; *h = ch * 3; }
        else if (s <= 36) { *x = left + cw * static_cast<float>((s - 1) / 3); *y = top + ch * static_cast<float>(2 - (s - 1) % 3); *w = cw; *h = ch; }
        else if (s <= casino::DOZEN3) { *x = left + cw * 4 * static_cast<float>(s - casino::DOZEN1); *y = top + ch * 3; *w = cw * 4; *h = ch; }
        else { *x = left + cw * 2 * static_cast<float>(s - casino::LOW); *y = top + ch * 4; *w = cw * 2; *h = ch; }
    }
    void drawRoulette() {
        wheel(-0.40f, kY + 0.195f, 0.105f);
        ui::text("LAST NUMBERS", -0.22f, kY + 0.125f, 0.018f, ui::kDim);
        for (size_t i = 0; i < history_.size(); ++i) {
            const float x = -0.22f + 0.058f * static_cast<float>(i);
            char n[8];
            snprintf(n, sizeof n, "%d", history_[i]);
            ui::rect(x, kY + 0.155f, 0.052f, 0.045f, colourOf(history_[i]));
            ui::text(n, x + 0.026f, kY + 0.162f, 0.028f, ui::kWhite, ui::CENTRE);
        }
        ui::text("Number pays 35 to 1    Dozen 2 to 1    Others 1 to 1", -0.22f, kY + 0.235f, 0.02f, ui::kDim);
        static constexpr const char* kNames[] = {"1st 12", "2nd 12", "3rd 12", "1 to 18", "Even", "Red", "Black", "Odd", "19 to 36"};
        for (int s = 0; s < casino::SPOTS; ++s) {
            float x, y, w, h;
            spotBox(s, &x, &y, &w, &h);
            const uint32_t fill = s <= 36 ? colourOf(s) : s == casino::RED ? ui::kRed : s == casino::BLACK ? ui::kBlack : ui::kFelt;
            ui::rect(x, y, w, h, 0xD8D2C4FF);
            ui::rect(x + 0.0015f, y + 0.0015f, w - 0.003f, h - 0.003f, fill);
            char n[8];
            snprintf(n, sizeof n, "%d", s);
            const float middle = s > 0 && s <= 36 && spots_.chips[s] ? x + 0.022f : x + w / 2;  // beside the chip
            ui::text(s <= 36 ? n : kNames[s - casino::DOZEN1], middle, y + h / 2 - 0.015f, 0.025f, ui::kWhite, ui::CENTRE);
        }
        for (int s = 0; s < casino::SPOTS; ++s) {
            if (!spots_.chips[s]) continue;
            float x, y, w, h;
            spotBox(s, &x, &y, &w, &h);
            const int64_t c = spots_.chips[s];
            char n[16];
            if (c >= 1000) snprintf(n, sizeof n, c % 1000 ? "%.1fk" : "%.0fk", static_cast<double>(c) / 1000);
            else snprintf(n, sizeof n, "%d", static_cast<int>(c));
            const float cx = x + w - 0.022f, cy = y + h / 2;
            ui::circle(cx, cy, 0.021f, ui::kWhite);
            ui::circle(cx, cy, 0.018f, 0x2459A8FF);
            ui::text(n, cx, cy - 0.009f, 0.015f, ui::kWhite, ui::CENTRE);
        }
        if (!spinning_) {
            float x, y, w, h;
            spotBox(cursor_, &x, &y, &w, &h);
            ui::frame(x - 0.003f, y - 0.003f, w + 0.006f, h + 0.006f, 0.005f, ui::kGold);
        }
    }
};

}  // namespace table
