// The live blackjack table: the player sits down, the dealer deals card objects, chips move. No game panel, only one
// line at the bottom. The rules are the ones in games.h; the money goes through table::Bank, once per hand.
//
// Cards: the game has no single playing cards. A plain single card of the game is the object that moves, and its face
// is drawn over it, at the place where it lies.
#pragma once
#include <algorithm>
#include <deque>
#include "arms.h"
#include "table.h"

namespace live {

using casino::Blackjack;

constexpr Hash kSit = 0x0428DE6D;       // the scenario "sit on a chair at a table, leaning forward, both hands on it"
constexpr Hash kCamera = 26379945;      // the camera the game's own scripts make
constexpr float kFov = 40.0f;
constexpr float kCardHalfW = 0.038f, kCardHalfL = 0.0635f, kThick = 0.00035f;

inline float g_seatHeight = 0, g_seatDistance = 0;  // set in the menu, to line the player up with the chairs

// Sitting has no end of its own, so who sat down has to be told to get up.
inline Ped g_seated;
inline void sitDown(Ped who, const room::Spot& s, float ahead, float seat) {
    forgetArm(who);
    room::sitAt(who, kSit, room::placeAt(s, 0, ahead - g_seatDistance, seat + g_seatHeight), s.heading, room::g_now);
    g_seated = who;
}
// Every turn while nothing is played. After a change of character the old one only gets up if the room is still there,
// because then the handle still means them.
inline void standUp(Ped now, bool roomThere) {
    if (!g_seated.valid()) return;
    forgetArm(g_seated);
    room::letUp(g_seated);
    if ((g_seated == now || roomThere) && ENTITY::DOES_ENTITY_EXIST(g_seated)) {
        ENTITY::FREEZE_ENTITY_POSITION(g_seated, FALSE);  // whatever became of the list of seats
        TASK::CLEAR_PED_TASKS(g_seated, TRUE, TRUE);      // with its own movement
    }
    g_seated = {};
}

// What the plugin needs of every live game.
struct Game {
    virtual ~Game() = default;
    virtual bool open() const = 0;
    virtual bool busy() const = 0;
    virtual void limits(int64_t least, int64_t most) = 0;
    virtual void press(table::Press p) = 0;
    virtual void tick(float dt) = 0;
    virtual void draw(bool pad) = 0;
    virtual void leave(bool sameWorld) = 0;
};
using room::placeAt;

inline int makeCamera(Vector3 from, Vector3 to, float fov) {
    const float dx = to.x - from.x, dy = to.y - from.y, dz = to.z - from.z;
    const Vector3 turn = room::vec(std::atan2(dz, std::hypot(dx, dy)), 0, std::atan2(-dx, dy));  // radians
    return CAM::CREATE_CAMERA_WITH_PARAMS(kCamera, from, turn, fov, FALSE, 2);
}
inline int64_t nextBet(int64_t bet, int by, int64_t least, int64_t most) {
    int64_t next = bet;
    for (int64_t s : table::kSizes) {
        if (s < least || s > most) continue;
        if (by > 0 && s > bet) return s;
        if (by < 0 && s < bet) next = s;
    }
    return next;
}
inline void bottomLine(const char* left, const char* keys, bool real, int64_t balance, int64_t onTable, const char* message, uint32_t colour) {
    constexpr float y = 0.925f, x = 0.72f;
    ui::rect(-x, y, 2 * x, 0.046f, 0x101417C8);
    ui::text(left, -x + 0.02f, y + 0.009f, 0.025f, ui::kGold);
    if (keys[0]) ui::text(keys, 0.14f, y + 0.011f, 0.021f, ui::kWhite, ui::CENTRE);
    const std::string have = (real ? "Cash " : "Play money ") + (balance < 0 ? std::string("?") : table::money(balance - onTable));
    ui::text(have.c_str(), x - 0.02f, y + 0.011f, 0.021f, ui::kDim, ui::RIGHT);
    if (message[0]) ui::text(message, 0, y - 0.048f, 0.032f, colour, ui::CENTRE);
}

class Live : public Game {
public:
    explicit Live(table::Bank& bank) : bank_(bank) {}

    bool open() const override { return state_ != OFF; }
    bool busy() const override { return staked_ > 0; }

    void start(Ped me, const room::Spot& spot, const std::vector<room::Made>& made, int station) {
        me_ = me;
        spot_ = spot;
        cards_.clear();
        chips_.clear();
        dealer_ = {};
        std::vector<room::Made> pieces = made;  // several fibers made them, so in any order
        std::stable_sort(pieces.begin(), pieces.end(), [](const room::Made& a, const room::Made& b) { return a.index < b.index; });
        for (const room::Made& m : pieces) {
            if (m.role == room::PLAIN || !room::ours(m) || (m.role == room::LIVE_DEALER && m.station != station)) continue;
            if (m.role == room::CARD_PIECE) cards_.push_back(m.e);
            else if (m.role == room::CHIP_PIECE) chips_.push_back(m.e);
            else if (m.role == room::LIVE_DEALER) dealer_ = m.e;
        }
        solid_ = room::g_casino && cards_.size() == 52;  // real cards, in the order of kCardKeys
        if (room::g_casino && !solid_) logLine("[Casino] not all 52 cards are there: plain cards with drawn faces instead");
        if (hand_.decks() != (solid_ ? 1u : 6u)) hand_ = Blackjack(solid_ ? 1 : 6);
        hand_.clear();
        steps_.clear();
        clearTable();
        staked_ = 0;
        clock_ = 0;
        refresh_ = 0;
        say("", 0);
        state_ = SITTING;
        sitDown(me, spot, -(spot.reach + room::kSeatGap), room::kChairSeat);
        wide_ = camera(at(1.55f, -1.35f, 0.75f), at(0, -0.1f, 0.2f));
        near_ = camera(at(0, -edge() - 0.12f, 0.95f), at(0, -0.07f, 0));
        ownView_ = wide_ && near_;
        if (!ownView_) {  // never switch to a camera that isn't there: the view would go black
            logLine("[Casino] the game made no camera: playing with the normal view");
            dropCameras();
            return;
        }
        look(true);
        CAM::RENDER_SCRIPT_CAMS(TRUE, TRUE, 600, TRUE, FALSE, 0);
    }
    // Stands up and gives the camera back. An unfinished hand is called off: no money has moved yet.
    // SAMEWORLD false: the room is gone or another save was loaded, so what the old handles point at now isn't ours to
    // move. The player still has to stand up: standUp() does that as soon as it is clear who the player is.
    void leave(bool sameWorld) override {
        if (!open()) return;
        state_ = OFF;
        staked_ = 0;
        steps_.clear();
        hand_.clear();
        if (ownView_) CAM::RENDER_SCRIPT_CAMS(FALSE, TRUE, 600, TRUE, FALSE, 0);
        ownView_ = false;
        dropCameras();
        if (!sameWorld) return;
        standUp(me_, true);
        clearTable();
    }
    void limits(int64_t least, int64_t most) override {
        if (busy()) return;
        least_ = least;
        most_ = std::max(least, most);
        bet_ = std::clamp(bet_, least_, most_);
    }

    void press(table::Press p) override {
        using namespace table;
        if (!open()) return;
        if (p == LESS || p == MORE) return look(!wideView_);
        if (p == BACK) {
            if (busy()) say("Finish this hand first", ui::kDim);
            else leave(true);
            return;
        }
        if (state_ == BETTING) {
            if (p == UP || p == RIGHT) stepBet(1);
            else if (p == DOWN || p == LEFT) stepBet(-1);
            else if (p == ACCEPT) deal();
        } else if (state_ == CHOICE) {
            if (p == ACCEPT) {
                gesture(false);
                hand_.hit();
                lay(false);
                state_ = PLAYING;
            } else if (p == SPIN) {
                gesture(true);
                hand_.stand();
                state_ = PLAYING;
            } else if (p == CLEAR && hand_.canDouble()) {
                if (bank_.balance(real_) < staked_ * 2) return say("Not enough money to double", ui::kRed);
                staked_ *= 2;
                putChips();
                hand_.doubleDown();
                lay(false);
                state_ = PLAYING;
            } else return;
            say("", 0);
        }
    }
    void tick(float dt) override {
        if (!open()) return;
        clock_ += dt;
        if (state_ == SITTING) return sitting();
        if (state_ == BETTING && (refresh_ -= dt) <= 0) readMoney();
        if (steps_.empty()) return next();
        run(steps_.front(), dt);
    }
    void draw(bool pad) override {
        if (!open()) return;
        if (!solid_) {
            for (const Laid& c : dealerCards_) face(c);
            for (const Laid& c : playerCards_) face(c);
        }
        line(pad);
    }

    // For the tests.
    Blackjack& hand() { return hand_; }
    int64_t bet() const { return bet_; }
    bool choosing() const { return state_ == CHOICE; }
    bool betting() const { return state_ == BETTING && steps_.empty(); }
    size_t cardsDown() const { return shown(playerCards_).size() + shown(dealerCards_).size(); }
    Vector3 at(float across, float ahead, float up) const { return placeAt(spot_, across, ahead + spot_.felt, spot_.top - spot_.ground + up); }

private:
    enum State { OFF, SITTING, BETTING, PLAYING, CHOICE, PAYING };
    enum Kind { CARD, CHIP, TAP, WAVE, TURN, PAUSE };
    struct Laid {
        casino::Card card;
        Vector3 pos;
        bool faceUp = true, landed = false;
        bool mine = false;
    };
    struct Step {
        Kind kind;
        int index;  // which card on the table (CARD, TURN) or which chip
        Vector3 from, to;
        float length, t;
        bool byDealer;
        bool begun;
    };

    table::Bank& bank_;
    casino::Rng rng_;
    Blackjack hand_;
    State state_ = OFF;
    Ped me_, dealer_;
    room::Spot spot_;
    std::vector<Entity> cards_, chips_;
    std::vector<Vector3> chipAt_;
    std::vector<int> betChips_;
    std::vector<Laid> playerCards_, dealerCards_;
    std::deque<Step> steps_;
    int used_ = 0;                       // cards taken from the deck
    int wide_ = 0, near_ = 0;
    bool solid_ = false, ownView_ = false, wideView_ = true, real_ = false;
    bool reachLogged_[2] = {};
    int64_t least_ = 10, most_ = 1000, bet_ = 100, staked_ = 0, balance_ = 0;
    float clock_ = 0, refresh_ = 0;
    char message_[96] = {};
    uint32_t colour_ = 0;

    void say(const char* s, uint32_t colour) {
        snprintf(message_, sizeof message_, "%s", s);
        colour_ = colour;
    }
    void readMoney() {
        refresh_ = 0.5f;
        real_ = bank_.real();
        balance_ = bank_.balance(real_);
    }
    void stepBet(int by) {
        bet_ = nextBet(bet_, by, least_, most_);
        say("", 0);
    }

    // ---------- Places on the table ----------
    float edge() const { return spot_.reach + spot_.felt; }  // of the table, from the middle of the cards
    float depth() const { return std::min(edge(), 0.55f); }
    Vector3 deckPlace() const { return at(0.30f, depth() * 0.80f, 0); }
    Vector3 chipHome(int i) const {  // the first half is the player's pile, the rest the dealer's
        const int half = static_cast<int>(chips_.size()) / 2;
        const bool mine = i < half;
        const int n = mine ? i : i - half;
        return at((mine ? 0.27f : -0.34f) + 0.05f * static_cast<float>(n / 3), depth() * (mine ? -0.62f : 0.6f), 0.0045f * static_cast<float>(n % 3));
    }
    Vector3 cardPlace(bool mine, int i) const {
        const float n = static_cast<float>(i);
        return mine ? at(-0.10f + 0.045f * n, depth() * -0.34f, 0.0015f * (n + 1)) : at(-0.13f + 0.085f * n, depth() * 0.50f, 0.0015f);
    }
    static void place(Entity e, Vector3 pos) {
        if (e.valid()) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(e, pos, FALSE, FALSE, FALSE, 0);
    }
    // A real card: ROLL 0 is face up, half a turn is face down. Its own zero point is under its face-up side.
    void lie(Entity e, Vector3 pos, float roll) const {
        if (!e.valid()) return;
        const float up = std::cos(roll);
        pos.z += kThick * (1 - up) / 2 + 0.03175f * std::fabs(std::sin(roll));
        room::rotate(e, 0, roll, spot_.heading);
        place(e, pos);
    }
    Entity solidCard(const casino::Card& c) const { return cards_[static_cast<size_t>(c.suit * 13 + c.rank - 1)]; }
    void clearTable() {
        for (size_t i = 0; i < cards_.size(); ++i) {
            Vector3 p = deckPlace();
            p.z += (solid_ ? kThick : 0.0012f) * static_cast<float>(cards_.size() - i);
            if (solid_) lie(cards_[i], p, room::kPi);
            else place(cards_[i], p);
        }
        chipAt_.resize(chips_.size());
        for (size_t i = 0; i < chips_.size(); ++i) place(chips_[i], chipAt_[i] = chipHome(static_cast<int>(i)));
        betChips_.clear();
        playerCards_.clear();
        dealerCards_.clear();
        used_ = 0;
    }

    // ---------- Sitting down and the camera ----------
    void sitting() {
        if (clock_ < 1.5f || (!room::settled(me_) && clock_ < 7)) return;
        if (!TASK::PED_HAS_USE_SCENARIO_TASK(me_)) logLine("[Casino] the game didn't take the sitting movement: playing on without it");
        prepareArm(me_);
        prepareArm(dealer_);
        state_ = BETTING;
        look(false);
        readMoney();
    }
    static int camera(Vector3 from, Vector3 to) { return makeCamera(from, to, kFov); }
    void dropCameras() {
        if (wide_) CAM::DESTROY_CAM(wide_, FALSE);
        if (near_) CAM::DESTROY_CAM(near_, FALSE);
        wide_ = near_ = 0;
    }
    void look(bool wide) {
        if (!ownView_) return;
        wideView_ = wide;
        CAM::SET_CAM_ACTIVE(wide ? near_ : wide_, FALSE);
        CAM::SET_CAM_ACTIVE(wide ? wide_ : near_, TRUE);
    }

    // ---------- A hand ----------
    void add(Kind kind, int index, Vector3 from, Vector3 to, float length, bool byDealer) { steps_.push_back({kind, index, from, to, length, 0, byDealer, false}); }
    void pause(float length) { add(PAUSE, 0, {}, {}, length, false); }
    void gesture(bool wave) {  // a tap on the table for a card, a wave over it to stand
        const Vector3 p = at(0.14f, depth() * -0.62f, 0.02f);
        add(wave ? WAVE : TAP, 0, p, p, 0.7f, false);
    }
    void putChips() {  // about as many chips as the bet is high
        int n = 1;
        for (int64_t s : table::kSizes) n += s < bet_ ? 1 : 0;
        n = (n + 1) / 2;
        const int half = static_cast<int>(chips_.size()) / 2;
        for (int i = 0; i < half && n > 0; ++i) {
            if (std::find(betChips_.begin(), betChips_.end(), i) != betChips_.end()) continue;
            betChips_.push_back(i);
            --n;
            const float k = static_cast<float>(betChips_.size() - 1);
            add(CHIP, i, chipAt_[static_cast<size_t>(i)], at(-0.02f, depth() * -0.70f, 0.0045f * k), 0.28f, false);
        }
    }
    void lay(bool dealers, bool faceUp = true) {  // the newest card of that hand
        const std::vector<casino::Card>& hand = dealers ? hand_.dealer : hand_.player;
        std::vector<Laid>& laid = dealers ? dealerCards_ : playerCards_;
        if (laid.size() >= hand.size()) return;
        const int i = static_cast<int>(laid.size());
        Laid c;
        c.card = hand[static_cast<size_t>(i)];
        c.pos = deckPlace();
        c.faceUp = faceUp;
        c.mine = !dealers;
        laid.push_back(c);
        add(CARD, dealers ? 100 + i : i, deckPlace(), cardPlace(!dealers, i), 0.55f, true);
    }
    Laid& laidAt(int index) { return index >= 100 ? dealerCards_[static_cast<size_t>(index - 100)] : playerCards_[static_cast<size_t>(index)]; }
    void deal() {
        readMoney();
        if (balance_ < 0) return say("The game doesn't say how much cash you have", ui::kRed);
        if (balance_ < bet_) return say("Not enough money for this bet", ui::kRed);
        clearTable();
        staked_ = bet_;
        hand_.deal(bet_, rng_);
        say("", 0);
        putChips();
        lay(false);  // each hand has two cards already: they are laid one by one
        lay(true);
        lay(false);
        lay(true, false);
        state_ = PLAYING;
    }
    // Nothing is moving any more: what comes now?
    void next() {
        if (state_ == PLAYING) {
            if (hand_.phase == Blackjack::PLAYER) {
                state_ = CHOICE;
            } else if (dealerCards_.size() > 1 && !dealerCards_[1].faceUp) {
                add(TURN, 101, dealerCards_[1].pos, dealerCards_[1].pos, 0.6f, true);
            } else if (hand_.phase == Blackjack::DEALER) {
                hand_.dealerStep();
                lay(true);
                pause(0.25f);
            } else {
                settle();
            }
        } else if (state_ == PAYING) {
            clearTable();
            state_ = BETTING;
            refresh_ = 0;
        }
    }
    void settle() {
        static constexpr const char* kWords[] = {"", "Blackjack!", "You beat the dealer.", "A tie.", "The dealer wins.", "Bust."};
        const int64_t net = hand_.net();
        const char* what = kWords[hand_.result];
        staked_ = 0;
        state_ = PAYING;
        char text[96];
        if (net != 0 && !bank_.pay(real_, net)) {
            say("The game refused the payment: this hand doesn't count", ui::kRed);
            pause(2.5f);
            return;
        }
        balance_ = bank_.balance(real_);
        if (net > 0) snprintf(text, sizeof text, "%s  You win %s", what, table::money(net).c_str());
        else if (net < 0) snprintf(text, sizeof text, "%s  You lose %s", what, table::money(-net).c_str());
        else snprintf(text, sizeof text, "%s  Your bet comes back", what);
        say(text, net > 0 ? ui::kGold : ui::kWhite);
        pause(0.9f);
        const int half = static_cast<int>(chips_.size()) / 2;
        if (net > 0)  // the dealer lays as many chips beside yours
            for (size_t i = 0; i < betChips_.size() && half + static_cast<int>(i) < static_cast<int>(chips_.size()); ++i) {
                const int c = half + static_cast<int>(i);
                add(CHIP, c, chipAt_[static_cast<size_t>(c)], at(0.05f, depth() * -0.70f, 0.0045f * static_cast<float>(i)), 0.35f, true);
            }
        if (net < 0 && !betChips_.empty())
            for (size_t i = 0; i < betChips_.size(); ++i) {  // beside the dealer's own pile, one on the other
                Vector3 to = chipHome(half);
                to.z += 0.0045f * static_cast<float>(3 + i);
                add(CHIP, betChips_[i], {}, to, 0.35f, true);
            }
        pause(1.6f);
    }

    // ---------- Moving things ----------
    void run(Step& s, float dt) {
        if (!s.begun) {
            s.begun = true;
            if (s.kind == CHIP) s.from = chipAt_[static_cast<size_t>(s.index)];
        }
        s.t += dt;
        const float t = std::min(1.0f, s.t / s.length), ease = t * t * (3 - 2 * t);
        Vector3 p = room::vec(s.from.x + (s.to.x - s.from.x) * ease, s.from.y + (s.to.y - s.from.y) * ease, s.from.z + (s.to.z - s.from.z) * ease);
        if (s.kind == CARD || s.kind == CHIP) p.z += 0.03f * std::sin(room::kPi * t);
        if (s.kind == CARD) {
            Laid& c = laidAt(s.index);
            c.pos = p;
            const size_t object = static_cast<size_t>(used_);
            if (solid_) lie(solidCard(c.card), p, c.faceUp ? room::kPi * (1 - std::clamp((t - 0.35f) / 0.5f, 0.0f, 1.0f)) : room::kPi);  // it turns over on its way
            else if (object < cards_.size()) place(cards_[object], p);
        } else if (s.kind == CHIP) {
            place(chips_[static_cast<size_t>(s.index)], chipAt_[static_cast<size_t>(s.index)] = p);
        } else if (s.kind == TAP) {
            p.z += 0.05f * std::fabs(std::cos(2 * room::kPi * t));
        } else if (s.kind == WAVE) {
            const Vector3 q = at(0.14f + 0.12f * std::sin(2 * room::kPi * t), depth() * -0.62f, 0.07f);
            p = q;
        } else if (s.kind == TURN) {
            if (t > 0.5f) laidAt(s.index).faceUp = true;
            if (solid_) lie(solidCard(laidAt(s.index).card), p, room::kPi * (1 - ease));
        }
        if (s.kind != PAUSE) reach(s.byDealer ? dealer_ : me_, p, s.byDealer, t);
        if (t < 1) return;
        if (s.kind == CARD) {
            laidAt(s.index).landed = true;
            ++used_;
        }
        steps_.pop_front();
    }
    // The hand follows what is moved. The log says once how near it came.
    void reach(Ped who, Vector3 to, bool byDealer, float t) {
        if (!who.valid() || !ENTITY::DOES_ENTITY_EXIST(who)) return;
        to.z += 0.03f;
        reachFor(who, to);
        if (t < 0.9f || reachLogged_[byDealer]) return;
        reachLogged_[byDealer] = true;
        const Vector3 hand = PED::GET_PED_BONE_COORDS(who, kRightHand, room::vec(0, 0, 0));
        char text[120];
        snprintf(text, sizeof text, "[Casino] the %s's hand came within %.2f m of what it moves", byDealer ? "dealer" : "player",
                 std::sqrt((hand.x - to.x) * (hand.x - to.x) + (hand.y - to.y) * (hand.y - to.y) + (hand.z - to.z) * (hand.z - to.z)));
        logLine(text);
    }

    // ---------- What is drawn ----------
    static bool onScreen(Vector3 p, float* x, float* y) {
        alignas(16) float sx[4] = {}, sy[4] = {};
        if (!GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD(p, reinterpret_cast<Any>(sx), reinterpret_cast<Any>(sy))) return false;
        if (!std::isfinite(sx[0]) || !std::isfinite(sy[0]) || std::fabs(sx[0]) > 4 || std::fabs(sy[0]) > 4) return false;
        *x = (sx[0] - 0.5f) * ui::g_aspect;  // ui.h's measure: window heights from the middle
        *y = sy[0];
        return true;
    }
    Vector3 onCard(const Laid& c, float across, float ahead) const {
        float x, y;
        room::turn(spot_.heading, across, ahead, &x, &y);
        return room::vec(c.pos.x + x, c.pos.y + y, c.pos.z + 0.002f);
    }
    bool quad(const Laid& c, float w, float l, uint32_t colour) const {
        const float corner[4][2] = {{-w, l}, {w, l}, {w, -l}, {-w, -l}};
        float xy[8];
        for (int i = 0; i < 4; ++i)
            if (!onScreen(onCard(c, corner[i][0], corner[i][1]), &xy[i * 2], &xy[i * 2 + 1])) return false;
        ui::poly(xy, 4, colour);
        return true;
    }
    void mark(const Laid& c, const char* text, float across, float ahead, float size, uint32_t ink) const {
        float x, y, x2, y2;
        if (!onScreen(onCard(c, across, ahead), &x, &y) || !onScreen(onCard(c, across, ahead + size), &x2, &y2)) return;
        const float high = std::hypot(x2 - x, y2 - y) * 1.35f;  // a line of text is a bit higher than its letters
        if (high > 0.006f) ui::text(text, x, y - high / 2, high, ink, ui::CENTRE);
    }
    void face(const Laid& c) const {
        static constexpr const char* kRanks[] = {"", "A", "2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K"};
        static constexpr const char* kSuits[] = {"\xE2\x99\xA0", "\xE2\x99\xA5", "\xE2\x99\xA6", "\xE2\x99\xA3"};
        if (!quad(c, kCardHalfW + 0.0012f, kCardHalfL + 0.0012f, 0x1B1D2290)) return;  // an edge, for cards that overlap
        quad(c, kCardHalfW, kCardHalfL, 0xF7F3E8FF);
        if (!c.faceUp || !c.landed) {
            quad(c, kCardHalfW - 0.004f, kCardHalfL - 0.004f, 0x2A4C9AFF);
            quad(c, kCardHalfW - 0.010f, kCardHalfL - 0.010f, 0x4F74C4FF);
            return;
        }
        const uint32_t ink = c.card.suit == 1 || c.card.suit == 2 ? 0xC4182BFF : ui::kInk;
        mark(c, kRanks[c.card.rank], -0.022f, 0.044f, 0.026f, ink);
        mark(c, kSuits[c.card.suit], -0.022f, 0.019f, 0.022f, ink);
        mark(c, kSuits[c.card.suit], 0.010f, -0.020f, 0.048f, ink);
    }
    static std::vector<casino::Card> shown(const std::vector<Laid>& laid) {
        std::vector<casino::Card> cards;
        for (const Laid& c : laid)
            if (c.landed && c.faceUp) cards.push_back(c.card);
        return cards;
    }
    void line(bool pad) const {
        char left[96] = "", keys[128] = "";
        const std::vector<casino::Card> mine = shown(playerCards_), theirs = shown(dealerCards_);
        const casino::HandValue v = casino::valueOf(mine);
        if (state_ == SITTING) snprintf(left, sizeof left, "Blackjack");
        else if (mine.empty()) snprintf(left, sizeof left, "Bet %s", table::money(staked_ ? staked_ : bet_).c_str());
        else snprintf(left, sizeof left, "Bet %s     You %s%d     Dealer %d", table::money(staked_ ? staked_ : hand_.bet).c_str(), v.soft && v.total < 21 ? "soft " : "", v.total, casino::valueOf(theirs).total);
        if (state_ == BETTING) snprintf(keys, sizeof keys, "%s", pad ? "A  Deal    D-pad  Bet    LB  View    B  Stand up" : "Enter  Deal    Up / Down  Bet    Q  View    Backspace  Stand up");
        else if (state_ == CHOICE && hand_.canDouble()) snprintf(keys, sizeof keys, "%s", pad ? "A  Card    Y  Stand    X  Double" : "Enter  Card    Space  Stand    C  Double");
        else if (state_ == CHOICE) snprintf(keys, sizeof keys, "%s", pad ? "A  Card    Y  Stand" : "Enter  Card    Space  Stand");
        bottomLine(left, keys, real_, balance_, staked_, message_, colour_);
    }
};

}  // namespace live
