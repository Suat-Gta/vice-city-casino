// The slot machines and the roulette table, played at the thing itself: reels, a lever, a wheel, a ball and chips that
// are objects of the game. The rules are in games.h; money goes through table::Bank, once per round.
#pragma once
#include <algorithm>
#include <deque>
#include "live.h"

namespace live {

// What a machine and the roulette share: the bet, the money, two cameras, the line at the bottom.
class Stage : public Game {
public:
    explicit Stage(table::Bank& bank) : bank_(bank) {}
    bool open() const override { return on_; }
    bool busy() const override { return staked_ > 0; }
    void limits(int64_t least, int64_t most) override {
        if (busy()) return;
        most = std::max(least, most);
        if (least != least_ || most != most_) limitsChanged();
        least_ = least;
        most_ = most;
        bet_ = std::clamp(bet_, least_, most_);
    }
    int64_t bet() const { return bet_; }

protected:
    table::Bank& bank_;
    casino::Rng rng_;
    room::Spot spot_;
    Ped me_;
    bool on_ = false, real_ = false, wide_ = false;
    int64_t least_ = 10, most_ = 1000, bet_ = 100, staked_ = 0, balance_ = 0;
    float clock_ = 0, refresh_ = 0;
    int cam_[2] = {};
    char message_[96] = {};
    uint32_t colour_ = 0;

    virtual void limitsChanged() {}
    Vector3 at(float across, float ahead, float up) const { return placeAt(spot_, across, ahead, up); }
    void say(const char* s, uint32_t colour) {
        snprintf(message_, sizeof message_, "%s", s);
        colour_ = colour;
    }
    // STAND: where the player stands. SEATED: on the stool of a machine instead.
    void begin(Ped me, const room::Spot& spot, bool seated, Vector3 stand, Vector3 a, Vector3 aTo, Vector3 b, Vector3 bTo) {
        me_ = me;
        spot_ = spot;
        on_ = true;
        staked_ = 0;
        clock_ = refresh_ = 0;
        say("", 0);
        if (seated) {
            sitDown(me, spot, -0.98f, room::kSlotSeat);
        } else {
            forgetArm(me);
            ENTITY::SET_ENTITY_COORDS(me, room::vec(stand.x, stand.y, spot.ground + 1.0f), FALSE, FALSE, FALSE, FALSE, 0);
            ENTITY::SET_ENTITY_HEADING(me, spot.heading);
        }
        cam_[0] = makeCamera(a, aTo, 50.0f);
        cam_[1] = makeCamera(b, bTo, 50.0f);
        if (!cam_[0] || !cam_[1]) {
            logLine("[Casino] the game made no camera: playing with the normal view");
            dropCameras();
            return;
        }
        wide_ = true;
        look(false);
        CAM::RENDER_SCRIPT_CAMS(TRUE, TRUE, 500, TRUE, FALSE, 0);
    }
    void end() {
        if (cam_[0]) CAM::RENDER_SCRIPT_CAMS(FALSE, TRUE, 500, TRUE, FALSE, 0);
        dropCameras();
        on_ = false;
        staked_ = 0;
    }
    void dropCameras() {
        for (int& c : cam_) {
            if (c) CAM::DESTROY_CAM(c, FALSE);
            c = 0;
        }
    }
    void look(bool second) {
        if (!cam_[0] || second == wide_) return;
        wide_ = second;
        CAM::SET_CAM_ACTIVE(cam_[second ? 0 : 1], FALSE);
        CAM::SET_CAM_ACTIVE(cam_[second ? 1 : 0], TRUE);
    }
    void readMoney() {
        refresh_ = 0.5f;
        real_ = bank_.real();
        balance_ = bank_.balance(real_);
    }
    bool stake(int64_t amount) {
        readMoney();
        if (balance_ < 0) return say("The game doesn't say how much cash you have", ui::kRed), false;
        if (balance_ < amount) return say("Not enough money for this bet", ui::kRed), false;
        staked_ = amount;
        say("", 0);
        return true;
    }
    void settle(int64_t net, const char* what) {
        staked_ = 0;
        if (net != 0 && !bank_.pay(real_, net)) return say("The game refused the payment: this round doesn't count", ui::kRed);
        balance_ = bank_.balance(real_);
        char text[96];
        if (net > 0) snprintf(text, sizeof text, "%s  You win %s", what, table::money(net).c_str());
        else if (net < 0) snprintf(text, sizeof text, "%s  You lose %s", what, table::money(-net).c_str());
        else snprintf(text, sizeof text, "%s  Your bet comes back", what);
        say(text, net > 0 ? ui::kGold : ui::kWhite);
    }
    void stepBet(int by) {
        bet_ = nextBet(bet_, by, least_, most_);
        say("", 0);
    }
    void bottom(const char* left, const char* keys, int64_t onTable) const { bottomLine(left, keys, real_, balance_, onTable, message_, colour_); }
};

// ---------- Slot machine ----------
constexpr int kStrip[10] = {0, 5, 4, 1, 3, 2, 5, 4, 3, 5};  // the symbols on a reel, as drawn by props/make_picture.ps1
constexpr float kReelUp = 1.2f, kReelAhead = -0.07f, kReelStep = 0.172f;
constexpr float kLeverAcross = 0.4f, kLeverUp = 1.05f, kLeverAhead = 0.05f;

class Slots : public Stage {
public:
    using Stage::Stage;
    void start(Ped me, const room::Spot& spot, const std::vector<room::Made>& made, int station) {
        lever_ = {};
        for (Entity& r : reel_) r = {};
        for (const room::Made& m : made) {
            if (m.station != station || !room::ours(m)) continue;
            if (m.role == room::LEVER_PIECE) lever_ = m.e;
            if (m.role == room::REEL_PIECE && m.index >= 0 && m.index < 3) reel_[m.index] = m.e;
        }
        begin(me, spot, true, {}, placeAt(spot, 0.30f, -0.62f, 1.46f), placeAt(spot, 0, 0, 1.17f), placeAt(spot, 1.2f, -1.9f, 1.6f), placeAt(spot, 0, -0.3f, 1.1f));
        spinning_ = false;
        for (int i = 0; i < 3; ++i) turn(i, angle_[i] = 0);
        readMoney();
    }
    // Reels that turn have their result: it counts, unless another save was loaded.
    void leave(bool sameWorld) override {
        if (!on_) return;
        if (spinning_ && sameWorld) finish();
        if (sameWorld) pull(0);
        spinning_ = false;
        end();
        if (sameWorld) standUp(me_, true);
    }
    void drop() {
        spinning_ = false;
        if (on_) end();
    }
    void press(table::Press p) override {
        if (!on_) return;
        if (p == table::LESS || p == table::MORE) return look(!wide_);
        if (spinning_) return;
        if (p == table::BACK) leave(true);
        else if (p == table::UP || p == table::RIGHT) stepBet(1);
        else if (p == table::DOWN || p == table::LEFT) stepBet(-1);
        else if ((p == table::ACCEPT || p == table::SPIN) && stake(bet_)) {
            for (int i = 0; i < 3; ++i) {
                symbol_[i] = casino::spinReel(rng_);
                int stops[10], n = 0;
                for (int k = 0; k < 10; ++k)
                    if (kStrip[k] == symbol_[i]) stops[n++] = k;
                const float turnOf = 2 * room::kPi;
                from_[i] = std::fmod(angle_[i], turnOf);
                float to = -turnOf * static_cast<float>(stops[rng_.below(n)]) / 10;
                while (to < from_[i]) to += turnOf;
                to_[i] = to + turnOf * static_cast<float>(4 + 2 * i);
            }
            spinning_ = true;
            clock_ = 0;
        }
    }
    void tick(float dt) override {
        if (!on_) return;
        clock_ += dt;
        if (!spinning_) {
            if ((refresh_ -= dt) <= 0) readMoney();
            return;
        }
        const float down = clock_ < 0.35f ? clock_ / 0.35f : clock_ < 0.9f ? 1 - (clock_ - 0.35f) / 0.55f : 0;
        pull(down);
        if (down > 0 && room::settled(me_)) reachFor(me_, at(kLeverAcross + 0.04f, kLeverAhead - 0.4f * std::sin(1.2f * down), kLeverUp + 0.4f * std::cos(1.2f * down)));
        for (int i = 0; i < 3; ++i) {
            const float t = std::clamp((clock_ - 0.3f) / (1.5f + 0.6f * static_cast<float>(i)), 0.0f, 1.0f), left = (1 - t) * (1 - t);
            turn(i, angle_[i] = to_[i] - (to_[i] - from_[i]) * left);
        }
        if (clock_ >= 3.2f) finish();
    }
    void draw(bool pad) override {
        if (!on_) return;
        char left[64];
        snprintf(left, sizeof left, "Bet %s", table::money(bet_).c_str());
        bottom(left, spinning_ ? "" : pad ? "A  Spin    D-pad  Bet    LB  View    B  Leave" : "Enter  Spin    Up / Down  Bet    Q  View    Backspace  Leave", staked_);
    }
    const int* symbols() const { return symbol_; }

private:
    Entity lever_, reel_[3];
    bool spinning_ = false;
    int symbol_[3] = {};
    float angle_[3] = {}, from_[3] = {}, to_[3] = {};

    void turn(int i, float a) const {
        if (reel_[i].valid()) room::rotate(reel_[i], a, 0, spot_.heading);
    }
    void pull(float down) const {  // towards the player
        if (lever_.valid()) room::rotate(lever_, 1.2f * down, 0, spot_.heading);
    }
    void finish() {
        spinning_ = false;
        for (int i = 0; i < 3; ++i) turn(i, angle_[i] = to_[i]);
        const int back = casino::slotsPay(symbol_[0], symbol_[1], symbol_[2]);
        settle(staked_ * back - staked_, back >= 75 ? "JACKPOT!" : back ? "Winner!" : "No luck.");
    }
};

// ---------- Roulette ----------
constexpr float kWheelAcross = -0.95f, kWheelAhead = 0.05f, kWheelUp = 0.79f, kBoardUp = 0.828f;

class LiveRoulette : public Stage {
public:
    using Stage::Stage;
    void start(Ped me, const room::Spot& spot, const std::vector<room::Made>& made) {
        wheel_.clear();
        chips_.clear();
        ball_ = dealer_ = {};
        for (const room::Made& m : made) {
            if (!room::ours(m)) continue;
            if (m.role == room::WHEEL_PIECE) wheel_.push_back(m.e);
            else if (m.role == room::BALL_PIECE) ball_ = m.e;
            else if (m.role == room::BET_PIECE) chips_.push_back(m.e);
            else if (m.role == room::CROUPIER) dealer_ = m.e;
        }
        begin(me, spot, false, placeAt(spot, 0.45f, -1.05f, 0), placeAt(spot, 0.40f, -0.62f, 2.15f), placeAt(spot, 0.40f, 0.03f, kBoardUp), placeAt(spot, kWheelAcross + 0.30f, -0.62f, 1.62f), placeAt(spot, kWheelAcross, kWheelAhead, 0.86f));
        board_.clear();
        state_ = BETTING;
        cursor_ = 17;
        rest();
        moveCursor();
        readMoney();
    }
    void leave(bool sameWorld) override {
        if (!on_) return;
        if (state_ == TURNING && sameWorld) finish();
        state_ = BETTING;
        board_.clear();
        if (sameWorld) rest();
        end();
    }
    void drop() {
        board_.clear();
        state_ = BETTING;
        if (on_) end();
    }
    void press(table::Press p) override {
        using namespace table;
        if (!on_) return;
        if (state_ != BETTING) return;
        if (bank_.real() != real_ && board_.total()) {  // chips laid with other money never play
            clear();
            readMoney();
        }
        if (p == BACK) leave(true);
        else if (p == LESS || p == MORE) stepBet(p == MORE ? 1 : -1);
        else if (p == ACCEPT) put(cursor_, bet_);
        else if (p == CLEAR) {
            clear();
            say("", 0);
        } else if (p == SPIN) spin();
        else {
            cursor_ = casino::moveOnBoard(cursor_, p == LEFT ? -1 : p == RIGHT, p == UP ? -1 : p == DOWN);
            moveCursor();
        }
    }
    void tick(float dt) override {
        if (!on_) return;
        clock_ += dt;
        if (state_ == BETTING) {
            if ((refresh_ -= dt) <= 0 && !board_.total()) readMoney();
            glide(dt);
            return;
        }
        // The wheel turns one way, the ball runs the other way and falls into its pocket, then goes round with the wheel.
        const float t = std::min(1.0f, clock_ / kRun), slow = (1 - t) * (1 - t);
        phase_ += dt * (0.5f + 2.2f * slow);
        const float pocket = phase_ - 2 * room::kPi * static_cast<float>(pocketOf(number_)) / 37;
        const float drop = std::clamp((t - 0.72f) / 0.28f, 0.0f, 1.0f);
        setWheel();
        setBall(pocket - slow * 9 * 2 * room::kPi, 0.375f - 0.10f * drop, 0.135f - 0.03f * drop + 0.012f * std::fabs(std::sin(drop * 9)) * (1 - drop));
        if (clock_ < 0.8f) reachFor(dealer_, at(kWheelAcross + 0.1f, 0.4f, 1.0f));
        if (state_ == TURNING && clock_ >= kRun + 0.5f) {
            finish();
            state_ = SHOWING;
            shown_ = 0;
        } else if (state_ == SHOWING && (shown_ += dt) > 3.0f) {
            last_ = board_;
            clear();
            state_ = BETTING;
            look(false);
            moveCursor();
        }
    }
    void draw(bool pad) override {
        if (!on_) return;
        char left[96];
        if (state_ == BETTING) snprintf(left, sizeof left, "%s     Chip %s     On the table %s", name(cursor_).c_str(), table::money(bet_).c_str(), table::money(board_.total()).c_str());
        else snprintf(left, sizeof left, "On the table %s", table::money(board_.total()).c_str());
        bottom(left, state_ != BETTING ? "" : pad ? "A Chip   Y Spin   X Clear   LB / RB Value   B Leave" : "Enter Chip   Space Spin   C Clear   Q / E Value   Backspace Leave", board_.total() && state_ != SHOWING ? board_.total() : 0);
    }
    casino::Roulette& board() { return board_; }
    int number() const { return number_; }
    bool betting() const { return on_ && state_ == BETTING; }
    static int pocketOf(int number) {
        for (int i = 0; i < 37; ++i)
            if (casino::kWheel[i] == number) return i;
        return 0;
    }
    // Where a spot lies on the felt, from the middle of the table (props/make_picture.ps1 draws the same board).
    static void onFelt(int s, float* across, float* ahead) {
        float x, y;  // pixels of the drawn board
        if (s == 0) x = 64, y = 240;
        else if (s <= 36) x = 100 + 72 * (static_cast<float>((s - 1) / 3) + 0.5f), y = 96 + 96 * (static_cast<float>(2 - (s - 1) % 3) + 0.5f);
        else if (s <= casino::DOZEN3) x = 100 + 288 * (static_cast<float>(s - casino::DOZEN1) + 0.5f), y = 96 + 96 * 3.5f;
        else x = 100 + 144 * (static_cast<float>(s - casino::LOW) + 0.5f), y = 96 + 96 * 4.5f;
        *across = -0.42f + x / 588.5f;
        *ahead = 0.57f - y / 589.5f;
    }

private:
    enum State { BETTING, TURNING, SHOWING };
    static constexpr float kRun = 6.0f;
    std::vector<Entity> wheel_, chips_;  // chip 0 hovers over the chosen spot; the others are laid
    Entity ball_, dealer_;
    casino::Roulette board_, last_;
    State state_ = BETTING;
    int cursor_ = 17, number_ = 0, used_ = 1;
    int stack_[casino::SPOTS] = {};
    float phase_ = 0, shown_ = 0;
    Vector3 cursorAt_, cursorTo_;

    void limitsChanged() override {  // chips laid under other limits don't play
        last_.clear();
        if (!on_ || state_ != BETTING || !board_.total()) return;
        clear();
        say("The limits changed: the board is cleared", ui::kDim);
    }
    static std::string name(int s) {
        static constexpr const char* kNames[] = {"1st 12", "2nd 12", "3rd 12", "1 to 18", "Even", "Red", "Black", "Odd", "19 to 36"};
        return s <= 36 ? "Number " + std::to_string(s) : kNames[s - casino::DOZEN1];
    }
    Vector3 spotAt(int s, float up) const {
        float x, y;
        onFelt(s, &x, &y);
        return at(x, y, kBoardUp + up);
    }
    static void place(Entity e, Vector3 p) {
        if (e.valid()) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(e, p, FALSE, FALSE, FALSE, 0);
    }
    Vector3 pile(size_t i) const { return at(1.0f + 0.05f * static_cast<float>((i - 1) / 6), -0.50f, kBoardUp + 0.0045f * static_cast<float>((i - 1) % 6)); }
    void rest() {
        for (size_t i = 1; i < chips_.size(); ++i) place(chips_[i], pile(i));
        if (!chips_.empty()) place(chips_[0], at(0.95f, -0.50f, kBoardUp));
        setWheel();
        setBall(phase_ - 2 * room::kPi * static_cast<float>(pocketOf(number_)) / 37, 0.275f, 0.105f);
        used_ = 1;
        for (int& s : stack_) s = 0;
    }
    void setWheel() const {
        for (Entity e : wheel_) ENTITY::SET_ENTITY_HEADING(e, spot_.heading + phase_);
    }
    void setBall(float angle, float r, float up) const { place(ball_, at(kWheelAcross - r * std::sin(angle), kWheelAhead + r * std::cos(angle), kWheelUp + up)); }
    void moveCursor() {
        cursorTo_ = spotAt(cursor_, 0.035f + 0.0045f * static_cast<float>(stack_[cursor_]));
        if (cursorAt_.x == 0 && cursorAt_.y == 0) cursorAt_ = cursorTo_;
    }
    void glide(float dt) {
        const float k = std::min(1.0f, dt * 14);
        cursorAt_ = room::vec(cursorAt_.x + (cursorTo_.x - cursorAt_.x) * k, cursorAt_.y + (cursorTo_.y - cursorAt_.y) * k, cursorAt_.z + (cursorTo_.z - cursorAt_.z) * k);
        if (!chips_.empty()) place(chips_[0], cursorAt_);
    }
    bool put(int spot, int64_t amount) {
        if (!board_.total()) readMoney();
        if (balance_ < 0) return say("The game doesn't say how much cash you have", ui::kRed), false;
        if (board_.chips[spot] + amount > most_) return say("That is the most you can put there", ui::kDim), false;
        if (board_.total() + amount > balance_) return say("Not enough money for another chip", ui::kRed), false;
        board_.chips[spot] += amount;
        if (used_ < static_cast<int>(chips_.size())) place(chips_[static_cast<size_t>(used_++)], spotAt(spot, 0.0045f * static_cast<float>(stack_[spot]++)));
        moveCursor();
        reachFor(me_, spotAt(spot, 0.03f));
        say("", 0);
        return true;
    }
    void clear() {
        board_.clear();
        rest();
        moveCursor();
    }
    void spin() {
        if (!board_.total()) {
            if (!last_.total()) return say("Put a chip on the table first", ui::kDim);
            const casino::Roulette again = last_;  // an empty board: the same bets as last time
            for (int s = 0; s < casino::SPOTS; ++s)
                if (again.chips[s] && !put(s, again.chips[s])) return clear();
            return;
        }
        const int64_t amount = board_.total();
        if (!stake(amount)) return;
        number_ = rng_.below(37);
        state_ = TURNING;
        clock_ = 0;
        if (!chips_.empty()) place(chips_[0], at(0.95f, -0.50f, kBoardUp));
        look(true);
    }
    void finish() {
        char what[48];
        snprintf(what, sizeof what, "%d %s.", number_, number_ == 0 ? "green" : casino::isRed(number_) ? "red" : "black");
        settle(board_.net(number_), what);
    }
};

}  // namespace live
