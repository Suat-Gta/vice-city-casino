// The test room: where everything stands, placing it, and taking it away again. When the games move to the real casino,
// only plan() has to give other positions.
//
// Positions in the room: x to the right, y ahead, in metres from the middle, as seen from the door.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
#include "natives.h"

namespace room {

constexpr float kPi = 3.14159265f;
constexpr float kWidth = 12.0f, kDepth = 10.0f, kDoor = 2.6f;
constexpr float kMaxSlope = 0.6f;  // the ground may differ this much from the middle
constexpr const char* kOwner = "suat.casino";

struct Place {  // the middle of the room on the ground, and where "ahead" points
    float x = 0, y = 0, z = 0, heading = 0;
};

// 64-bit model keys: tools/model_key.py <name>
enum Model { WALL, CARD_TABLE, WHEEL_TABLE, STOOL, CARDS, CABINET, SCREEN, CHAIR, CARD, CHIP, DEALER_A, DEALER_B, DEALER_C, MODELS };
constexpr uint64_t kKeys[MODELS] = {
    0x6C05145B15DFC4DBull,  // prop_am_wall_plaster_clean_med_mid_01a
    0x1997A027348D34B3ull,  // prop_am_table_dining_02a
    0x2E56DDF776DC5088ull,  // prop_am_table_dining_08a
    0xD751A2BCF06CAFCAull,  // prop_am_chair_stool_01a
    0x8CF6F628FDF2E3E4ull,  // prop_am_playing_cards_01a
    0x35197806F7FEAF03ull,  // prop_am_table_side_small_03a
    0x7B6178E02AEE5083ull,  // prop_am_tv_01a
    0xF543C0376CA45B6Full,  // prop_am_chair_wood_04a
    0xBBACAD5159942593ull,  // prop_am_card_tarot_single_01a
    0x2F4E3F9502F84A6Cull,  // prop_am_chip_casino_01a
    0x15351206AFC0F40Full,  // s_m_x_aa_waitingstaffformal_00
    0xD1C2D92A76D4C40Cull,  // s_f_y_aa_waitingstaffformal_00
    0xF1A4A15A3C5F920Cull,  // s_m_x_aa_barstaffformal_00
};

// ---------- The casino's own objects (props/build_pack.py makes them) ----------
enum Own { BJ_TABLE, BJ_RAIL, ROULETTE_TABLE, WHEEL, WHEEL_CROSS, BALL, SLOT, LEVER, REEL, OWN };
constexpr uint64_t kOwnKeys[OWN] = {
    0xEBBCF4779FEE40F4ull,  // casino_bj_table
    0x50194609FD09C09Eull,  // casino_bj_rail
    0x08E7B3646B73B8C1ull,  // casino_roulette_table
    0x326EAA3A2DFE9EE2ull,  // casino_wheel
    0x0DB1F6C4B3720ED4ull,  // casino_wheel_cross
    0xBB60346B4961D559ull,  // casino_ball
    0x4736E9A3A7157F47ull,  // casino_slot
    0xD0EF4A35093AC5E0ull,  // casino_slot_lever
    0xD8D616311008F6CEull,  // casino_reel
};
// casino_card_s01 ... c13: spades, hearts, diamonds, clubs; ace to king
constexpr uint64_t kCardKeys[52] = {
    0xDA6835DA90AD9E81ull, 0xD91D2FAD206B4E0Bull, 0x45D1DAB9385B77EAull, 0xB90E06A493CAA66Eull,
    0xC24A693719E659AAull, 0xF3A074141B27F014ull, 0xE5095D635C9C9485ull, 0xFBE8F8B3D3B4FAF5ull,
    0x743375BF396D534Bull, 0xCD89632E640B4DBCull, 0x61EFFCAD98A96B3Dull, 0xA5459EB559266A95ull,
    0x0A63E132F2A5E350ull, 0x9DD4EF362D2D17D4ull, 0x7296EFA627A3D216ull, 0x6E51F9E593B028D0ull,
    0x50EB3E813EE058A4ull, 0x8E31A608CFE18463ull, 0xE4D9409E14F28AA0ull, 0xAD71999C3FF5A1A9ull,
    0x714D6903CAF809A4ull, 0xC9F6C6A7B08DB31Cull, 0x493ACCBB567B857Bull, 0xDA95D2B81332ED79ull,
    0xC908BD3E9BF8E1D1ull, 0xDB7A2DC10CAB0156ull, 0x5DC586FD9E77527Cull, 0x605F7B90592B0F3Cull,
    0x3CE653C50A7818FEull, 0xF1156114CF663681ull, 0xFF559BC0F8FAD553ull, 0xEF6E1A8F8BC6D57Aull,
    0x3F83F63CA680C95Cull, 0x250F9AB2EDBF4D3Aull, 0x302405F508EDC6C9ull, 0x832815C7DD5FD040ull,
    0x4AA16C21AF2C6E6Bull, 0x7FEEEF8BCCF47549ull, 0xE59184638D48F500ull, 0x172D1F4012D13DD8ull,
    0xD04EA003C704126Cull, 0x8D01A8E56DA0D3D6ull, 0x901EAF1E791F1286ull, 0xBB359B398FBFA08Full,
    0x3583A199E700A496ull, 0x480E6161733344C8ull, 0xF0410E33E8ABCDEDull, 0x2B5A05C8DCF0AF7Full,
    0xE69CDE510822C7EAull, 0xB41CBBA9EC84539Full, 0x3184846667747AE6ull, 0x8B7089EF2C94A771ull,
};
inline bool modelExists(uint64_t key) { return vh::invoke<BOOL>(0xF848F103C6D37271ull, key) != 0; }  // IS_MODEL_VALID with the whole 64-bit key
inline bool ownObjects() {
    for (uint64_t k : kOwnKeys)
        if (!modelExists(k)) return false;
    for (uint64_t k : kCardKeys)
        if (!modelExists(k)) return false;
    return true;
}

enum Game { NO_GAME, SLOTS, BLACKJACK, ROULETTE, LIVE_BLACKJACK, LIVE_SLOT, LIVE_ROULETTE };  // LIVE_: played at the thing itself
struct Station {
    Game game;
    float x, y;    // where the table stands
    float facing;  // which way a player at the table looks, from "ahead", counter-clockwise
    bool taken = false;  // a guest plays here
};
// The test room, for when the casino files aren't installed.
constexpr Station kTestRoom[] = {
    {SLOTS, -5.2f, -2.4f, kPi / 2},     {SLOTS, -5.2f, -0.4f, kPi / 2},      {SLOTS, -5.2f, 1.6f, kPi / 2},
    {LIVE_BLACKJACK, -1.8f, 2.4f, 0.0f},     {BLACKJACK, 1.9f, 2.4f, 0.0f},       {ROULETTE, 3.7f, -1.6f, -kPi / 2},
};
// The casino. These are the places where hall/hall.py builds the tables and machines into the hall, in metres
// from the middle of its floor. gametest.cpp compares the two.
constexpr Station kCasino[] = {
    {LIVE_BLACKJACK, -10.6f, 4.6f, kPi / 2}, {LIVE_BLACKJACK, -10.6f, -3.4f, kPi / 2}, {LIVE_ROULETTE, 10.4f, -5.4f, 0.0f},
    {LIVE_SLOT, 14.3f, 2.0f, -kPi / 2},  {LIVE_SLOT, 14.3f, 3.45f, -kPi / 2}, {LIVE_SLOT, 14.3f, 4.9f, -kPi / 2}, {LIVE_SLOT, 14.3f, 6.35f, -kPi / 2}, {LIVE_SLOT, 14.3f, 7.8f, -kPi / 2, true},
    {LIVE_SLOT, 8.7f, 2.0f, kPi / 2},    {LIVE_SLOT, 8.7f, 3.45f, kPi / 2},   {LIVE_SLOT, 8.7f, 4.9f, kPi / 2, true}, {LIVE_SLOT, 8.7f, 6.35f, kPi / 2},  {LIVE_SLOT, 8.7f, 7.8f, kPi / 2},
};
constexpr int kMaxStations = 16;
// Who and what else is there: guests, the bartender, the car on the podium.
constexpr uint32_t kShopkeeper = 0x42F05C9B, kSitAtTable = 0x0428DE6D, kBarStool = 0x016476CC, kDrink = 0x68AA60CB, kPhone = 0x8EC5546E;
constexpr uint64_t kShowCar = 0xE2DB600C92AC9F01ull;  // zorrusso
constexpr float kPodium = 0.31f;
struct Extra {
    uint64_t key;
    float x, y, facing;
    uint32_t pose;
    bool seated;
    float seat;  // how high the cushion is
    bool guest;
};
constexpr uint64_t kLady = 0x99639DB7E96597F0ull, kGentleman = 0xC0234446BB032630ull, kSuitMan = 0x37E46824DE0001A9ull, kSuitWoman = 0x05FE32FB3876D61Dull;
constexpr Extra kExtras[] = {
    {0x97E7DFC2839B9C16ull, 0.3f, 9.7f, kPi, kShopkeeper, false, 0, false},  // s_f_y_aa_bartendernine1nine_00
    {kShowCar, 0, 0, 0.6f, 0, false, 0, false},
    {kLady, -9.85f, 3.45f, kPi / 2 - 0.77f, kSitAtTable, true, 0.48f, true},          // the left chair of a blackjack table
    {kGentleman, -9.85f, -4.55f, kPi / 2 - 0.77f, kSitAtTable, true, 0.48f, true},
    {kSuitWoman, 13.32f, 7.8f, -kPi / 2, kSitAtTable, true, 0.635f, true},    // at the two machines that are taken
    {kSuitMan, 9.68f, 4.9f, kPi / 2, kSitAtTable, true, 0.635f, true},
    {kSuitMan, -1.8f, 7.75f, 0, kBarStool, true, 0.825f, true},
    {kLady, -0.6f, 7.75f, 0, kBarStool, true, 0.825f, true},
    {kSuitWoman, 3.2f, -4.9f, 0.58f, kDrink, false, 0, true},                     // looking at the car
    {kGentleman, -4.4f, 4.6f, -2.38f, kPhone, false, 0, true},
};
inline bool g_guests = true;  // the menu's switch, for the next time the casino is furnished
inline bool g_casino = false;  // which of the two
inline int stationCount() { return static_cast<int>(g_casino ? sizeof kCasino / sizeof kCasino[0] : sizeof kTestRoom / sizeof kTestRoom[0]); }
inline const Station& station(int i) { return g_casino ? kCasino[i] : kTestRoom[i]; }
// The interior stands 400 m above the Vice City Casino, out of sight. hall/build_hall.py put it there.
constexpr float kInsideX = -120.0f, kInsideY = 3107.0f, kInsideZ = 400.0f, kInsideHeading = 2.79613f;
constexpr float kArriveX = 0.0f, kArriveY = -9.5f;  // where you come in, looking ahead
// The lobby doors under the big sign, behind two pairs of bollards, and the way out of them.
struct Door { float x, y, z; };
constexpr Door kDoors[] = {{-105.1f, 3115.3f, 1.94f}, {-123.1f, 3121.9f, 1.94f}};
constexpr float kOutHeading = -0.3524f;

inline Vector3 vec(float x, float y, float z) {
    Vector3 v;
    v.x = x;
    v.y = y;
    v.z = z;
    return v;
}
// Turns (x, y) by HEADING, counter-clockwise: straight ahead at heading h is (-sin h, cos h).
inline void turn(float heading, float x, float y, float* ox, float* oy) {
    const float s = std::sin(heading), c = std::cos(heading);
    *ox = x * c - y * s;
    *oy = x * s + y * c;
}
inline Vector3 toWorld(const Place& p, float x, float y) {
    float wx, wy;
    turn(p.heading, x, y, &wx, &wy);
    return vec(p.x + wx, p.y + wy, p.z);
}

// The ground straight below (x, y, from). False where the game has none loaded.
inline bool groundBelow(float x, float y, float from, float* z) {
    alignas(16) float found[4] = {}, normal[4] = {};
    if (!MISC::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD(vec(x, y, from), reinterpret_cast<Any>(found), reinterpret_cast<Any>(normal))) return false;
    if (!std::isfinite(found[0])) return false;
    *z = found[0];
    return true;
}

// Is there flat, loaded ground for the whole room? Sets p->z.
inline bool levelGround(Place* p) {
    float middle;
    if (!groundBelow(p->x, p->y, p->z + 2.5f, &middle)) return false;
    for (int i = -1; i <= 1; ++i)
        for (int j = -1; j <= 1; ++j) {
            const Vector3 at = toWorld(*p, static_cast<float>(i) * kWidth / 2, static_cast<float>(j) * kDepth / 2);
            float z;
            if (!groundBelow(at.x, at.y, middle + 2.5f, &z) || std::fabs(z - middle) > kMaxSlope) return false;
        }
    p->z = middle;
    return true;
}

// A model's size, and where its middle and bottom are seen from its own origin. The native isn't verified in this game,
// so an answer that makes no sense is replaced by a guess.
struct Box {
    float w = 1, d = 1, h = 1, cx = 0, cy = 0, bottom = 0;
    bool known = false;
};
inline Box boxOf(Model m) {
    constexpr float kGuess[MODELS][3] = {{2.0f, 0.2f, 2.5f}, {1.8f, 1.0f, 0.75f}, {2.2f, 1.1f, 0.75f}, {0.45f, 0.45f, 0.75f}, {0.1f, 0.07f, 0.02f},
                                         {0.6f, 0.5f, 0.6f}, {0.8f, 0.3f, 0.6f}, {0.5f, 0.55f, 0.95f}, {0.076f, 0.127f, 0.001f}, {0.043f, 0.043f, 0.004f},
                                         {0.6f, 0.6f, 1.8f}, {0.6f, 0.6f, 1.8f}, {0.6f, 0.6f, 1.8f}};
    alignas(16) float lo[4] = {}, hi[4] = {};
    vh::invoke<void>(0x2FAB58182347222Aull, kKeys[m], reinterpret_cast<Any>(lo), reinterpret_cast<Any>(hi));  // GET_MODEL_DIMENSIONS with the whole 64-bit key
    Box b;
    b.w = hi[0] - lo[0];
    b.d = hi[1] - lo[1];
    b.h = hi[2] - lo[2];
    const auto sane = [](float v) { return std::isfinite(v) && v > 0.0003f && v < 12.0f; };
    const auto near0 = [](float v) { return std::isfinite(v) && std::fabs(v) < 12.0f; };
    b.known = sane(b.w) && sane(b.d) && sane(b.h) && near0(lo[0]) && near0(lo[1]) && near0(lo[2]);
    if (b.known) {
        b.cx = (lo[0] + hi[0]) / 2;
        b.cy = (lo[1] + hi[1]) / 2;
        b.bottom = lo[2];
    } else {
        b.w = kGuess[m][0];
        b.d = kGuess[m][1];
        b.h = kGuess[m][2];
    }
    return b;
}

// The sizes in use: measured once for each build, so the walls, the tables and the places to stand always agree.
inline Box g_box[MODELS];
inline bool isPerson(int m) { return m >= DEALER_A; }

// What the live table needs to find again among the pieces.
enum Role { PLAIN, CARD_PIECE, CHIP_PIECE, LIVE_DEALER, REEL_PIECE, LEVER_PIECE, WHEEL_PIECE, BALL_PIECE, BET_PIECE, CROUPIER };
struct Piece {
    Model model;
    Vector3 pos;
    float heading;
    bool person;
    Role role = PLAIN;
    uint64_t key = 0;     // 0: kKeys[model]
    int station = -1, index = 0;
    uint32_t pose = 0;    // a person's scenario. 0: standing at a counter
    bool seated = false, car = false;
    float seat = 0;       // how high the cushion is
};
// The live table: the middle of its top, the way its player looks, and how far its edge is.
struct Spot {
    float x = 0, y = 0, ground = 0, top = 0, heading = 0, reach = 0.5f;
    float felt = 0;  // how far ahead of the middle the cards lie
};
inline Vector3 placeAt(const Spot& s, float across, float ahead, float up) {  // UP from the floor
    float x, y;
    turn(s.heading, across, ahead, &x, &y);
    return vec(s.x + x, s.y + y, s.ground + up);
}
// Our own reels, lever and cards turn about more than one axis. Headings are radians in this game; that rotations are too
// is measured once, on something whose heading is known.
inline float g_turnUnit = 0;  // 0: not measured yet
inline void measureTurn(Entity e, float heading) {
    if (g_turnUnit != 0) return;
    const float h = std::fabs(std::remainder(heading, 2 * kPi));
    if (h < 0.3f) return;  // too close to zero to tell
    const float z = std::fabs(ENTITY::GET_ENTITY_ROTATION(e, 2).z);
    const float degrees = h * 180 / kPi;
    g_turnUnit = std::fabs(z - degrees) < 2 || std::fabs(z - (360 - degrees)) < 2 ? 180 / kPi : 1;
    logLine(g_turnUnit > 1 ? "[Casino] rotations are in degrees" : "[Casino] rotations are in radians");
}
inline void rotate(Entity e, float pitch, float roll, float heading) {
    const float u = g_turnUnit != 0 ? g_turnUnit : 1;
    ENTITY::SET_ENTITY_ROTATION(e, vec(pitch * u, roll * u, std::remainder(heading, 2 * kPi) * u), 2, TRUE);
}
inline Spot g_spots[kMaxStations];
constexpr float kSeatGap = 0.28f;  // from the edge of the table to the middle of the chair
constexpr int kLiveCards = 14, kLiveChips = 12;

// Half of the table's short side: how far from its middle people can stand.
inline float reach(Model table) {
    const Box& b = g_box[table];
    return (b.w < b.d ? b.w : b.d) / 2;
}
inline Model tableOf(Game g) { return g == ROULETTE ? WHEEL_TABLE : g == BLACKJACK || g == LIVE_BLACKJACK ? CARD_TABLE : CABINET; }

// Where a player stands at a station, in the room's own metres.
inline void playSpot(const Station& s, float* x, float* y) {
    float dx, dy;
    if (g_casino) {
        turn(s.facing, s.game == LIVE_ROULETTE ? 0.45f : 0, s.game == LIVE_BLACKJACK ? -1.65f : s.game == LIVE_ROULETTE ? -1.15f : -1.25f, &dx, &dy);
        *x = s.x + dx;
        *y = s.y + dy;
        return;
    }
    turn(s.facing, 0, -(reach(tableOf(s.game)) + (s.game == LIVE_BLACKJACK ? 1.0f : 0.6f)), &dx, &dy);  // the live table has a chair there
    *x = s.x + dx;
    *y = s.y + dy;
}

// Everything in the room, with its position in the world. All the ground is looked up here, before anything stands on it.
inline std::vector<Piece> plan(const Place& p) {
    std::vector<Piece> all;
    const Box* box = g_box;

    // Puts the middle of a model's footprint at (x, y), its long side along ALONG (0: left to right), LIFT above ground.
    const auto put = [&](Model m, float x, float y, float along, float lift) {
        const Box& b = box[m];
        const float h = p.heading + along + (b.w >= b.d ? 0.0f : kPi / 2);
        Vector3 at = toWorld(p, x, y);
        float z;
        if (!groundBelow(at.x, at.y, p.z + 2.5f, &z) || std::fabs(z - p.z) > kMaxSlope + 0.4f) z = p.z;
        float ox, oy;
        turn(h, b.cx, b.cy, &ox, &oy);
        at.x -= ox;
        at.y -= oy;
        at.z = z - b.bottom + lift;
        all.push_back({m, at, h, false});
    };
    const auto person = [&](Model m, float x, float y, float facing) {
        Vector3 at = toWorld(p, x, y);
        float z;
        if (!groundBelow(at.x, at.y, p.z + 2.5f, &z) || std::fabs(z - p.z) > kMaxSlope + 0.4f) z = p.z;
        at.z = z + 1.0f;
        all.push_back({m, at, p.heading + facing, true});
    };
    // A straight wall from (x1, y1) to (x2, y2), of as many pieces as it takes.
    const auto wall = [&](float x1, float y1, float x2, float y2) {
        const float length = std::hypot(x2 - x1, y2 - y1), along = std::atan2(y2 - y1, x2 - x1);
        const float piece = box[WALL].w > box[WALL].d ? box[WALL].w : box[WALL].d;
        int n = static_cast<int>(std::ceil(length / piece - 0.05f));
        n = n < 1 ? 1 : n > 12 ? 12 : n;
        for (int i = 0; i < n; ++i) {
            const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(n);
            put(WALL, x1 + (x2 - x1) * t, y1 + (y2 - y1) * t, along, 0);
        }
    };
    const float w = kWidth / 2, d = kDepth / 2, gap = kDoor / 2;
    wall(-w, d, w, d);
    wall(-w, -d, -w, d);
    wall(w, -d, w, d);
    wall(-w, -d, -gap, -d);
    wall(gap, -d, w, -d);

    int dealer = DEALER_A;
    for (int number = 0; number < stationCount(); ++number) {
        const Station& s = station(number);
        const Model table = tableOf(s.game);
        put(table, s.x, s.y, s.facing, 0);
        // (across, ahead) from the table as the player at it sees it
        const auto around = [&](float across, float ahead, float* x, float* y) {
            float dx, dy;
            turn(s.facing, across, ahead, &dx, &dy);
            *x = s.x + dx;
            *y = s.y + dy;
        };
        float x, y;
        if (s.game == SLOTS) {
            put(SCREEN, s.x, s.y, s.facing, box[table].h);
            continue;
        }
        if (s.game != LIVE_BLACKJACK) {
            around(0, -0.15f, &x, &y);
            put(CARDS, x, y, s.facing, box[table].h);
        }
        if (s.game == LIVE_BLACKJACK) {
            Spot& live = g_spots[number];
            Vector3 middle = toWorld(p, s.x, s.y);
            if (!groundBelow(middle.x, middle.y, p.z + 2.5f, &live.ground) || std::fabs(live.ground - p.z) > kMaxSlope + 0.4f) live.ground = p.z;
            live.x = middle.x;
            live.y = middle.y;
            live.top = live.ground + box[table].h;
            live.heading = p.heading + s.facing;
            live.reach = reach(table);
            const auto lay = [&](Model m, float across, float ahead, float z, float turned, Role role) {
                float dx, dy, ox, oy;
                turn(live.heading, across, ahead, &dx, &dy);
                turn(live.heading + turned, box[m].cx, box[m].cy, &ox, &oy);
                all.push_back({m, vec(live.x + dx - ox, live.y + dy - oy, z - box[m].bottom), live.heading + turned, false, role});
            };
            lay(CHAIR, 0, -(live.reach + kSeatGap), live.ground, kPi, PLAIN);  // models look towards their own back, as the TVs showed
            for (int i = 0; i < kLiveCards; ++i) lay(CARD, 0.36f, 0.2f, live.top + 0.0012f * static_cast<float>(i), 0, CARD_PIECE);
            for (int i = 0; i < kLiveChips; ++i) lay(CHIP, -0.34f, 0.2f, live.top + 0.0045f * static_cast<float>(i), 0, CHIP_PIECE);
        } else for (int side = -1; side <= 1; side += 2) {  // the middle stays free for the player
            around(static_cast<float>(side) * 0.85f, -(reach(table) + 0.35f), &x, &y);
            put(STOOL, x, y, s.facing, 0);
        }
        around(0, reach(table) + 0.55f, &x, &y);
        person(static_cast<Model>(dealer++), x, y, s.facing + kPi);
        if (s.game == LIVE_BLACKJACK) all.back().role = LIVE_DEALER, all.back().station = number;
    }
    return all;
}

// The casino: only what moves, and the people. The building with its furniture is the interior itself (hall).
inline std::vector<Piece> planCasino(const Place& p) {
    std::vector<Piece> all;
    int dealer = DEALER_A;
    int cards = 0;
    for (int number = 0; number < stationCount(); ++number) {
        const Station& s = station(number);
        Spot& spot = g_spots[number];
        const Vector3 middle = toWorld(p, s.x, s.y);
        spot.x = middle.x;
        spot.y = middle.y;
        spot.ground = p.z;
        spot.heading = p.heading + s.facing;
        const auto add = [&](uint64_t key, float across, float ahead, float up, Role role, int index = 0) {
            Piece piece{WALL, placeAt(spot, across, ahead, up), spot.heading, false};
            piece.role = role;
            piece.key = key;
            piece.station = number;
            piece.index = index;
            all.push_back(piece);
        };
        const auto person = [&](float across, float ahead, Role role) {
            Piece piece{static_cast<Model>(dealer++), placeAt(spot, across, ahead, 1.0f), spot.heading + kPi, true};
            piece.role = role;
            piece.station = number;
            all.push_back(piece);
        };
        if (s.game == LIVE_BLACKJACK) {
            spot.top = p.z + 0.809f;
            spot.reach = 0.90f;
            spot.felt = -0.20f;  // the middle of the cards is a bit before the middle of the table
            if (!cards++) {  // one deck and one set of chips for both tables: they lie where you play
                for (int i = 0; i < 52; ++i) add(kCardKeys[i], 0.36f, 0.1f, 0.809f + 0.00035f * static_cast<float>(i), CARD_PIECE, i);
                for (int i = 0; i < kLiveChips; ++i) add(kKeys[CHIP], -0.34f, 0.1f, 0.809f + 0.0045f * static_cast<float>(i), CHIP_PIECE, i);
            }
            person(0, 0.74f, LIVE_DEALER);
        } else if (s.game == LIVE_ROULETTE) {
            add(kOwnKeys[WHEEL], -0.95f, 0.05f, 0.79f, WHEEL_PIECE);
            add(kOwnKeys[WHEEL_CROSS], -0.95f, 0.05f, 0.79f, WHEEL_PIECE);
            add(kOwnKeys[BALL], -0.95f, 0.33f, 0.90f, BALL_PIECE);
            for (int i = 0; i < 25; ++i) add(kKeys[CHIP], 1.0f + 0.05f * static_cast<float>(i / 6), -0.5f, 0.828f + 0.0045f * static_cast<float>(i % 6), BET_PIECE, i);
            person(-0.3f, 0.95f, CROUPIER);
        } else {
            add(kOwnKeys[LEVER], 0.4f, 0.05f, 1.05f, LEVER_PIECE);
            for (int i = 0; i < 3; ++i) add(kOwnKeys[REEL], 0.172f * static_cast<float>(i - 1), -0.07f, 1.2f, REEL_PIECE, i);
        }
    }
    for (const Extra& e : kExtras) {
        if (e.guest && !g_guests) continue;
        Vector3 at = toWorld(p, e.x, e.y);
        at.z += e.key == kShowCar ? kPodium + 1.0f : 1.0f;
        Piece piece{DEALER_A, at, p.heading + e.facing, e.key != kShowCar};
        piece.key = e.key;
        piece.pose = e.pose;
        piece.seated = e.seated;
        piece.seat = e.seat;
        piece.car = e.key == kShowCar;
        all.push_back(piece);
    }
    return all;
}

// ViceHook's rule for a bone's tag: (ElfHash of the name % 0xFE8F) + 0x170.
constexpr int boneTag(const char* name) {
    uint32_t h = 0;
    for (; *name; ++name) {
        h = (h << 4) + static_cast<uint8_t>(*name);
        const uint32_t g = h & 0xF0000000u;
        if (g) h ^= g >> 24;
        h &= ~g;
    }
    return static_cast<int>(h % 0xFE8F) + 0x170;
}

// ---------- Sitting ----------
// Where a sitting movement puts somebody is not written down anywhere: seen in the game, they sank to the foot of the stool
// and looked aside. So it is measured: the hips say where somebody sits and which way they look. What was off is put right
// and remembered for the next one who takes the same pose.
constexpr float kChairSeat = 0.48f, kSlotSeat = 0.635f, kBarSeat = 0.825f, kHipsAboveSeat = 0.10f;
struct Learned {
    uint32_t pose;
    float across, ahead, up, turned;
};
inline std::vector<Learned> g_learned;
struct Sitter {
    Ped who;
    uint32_t pose;
    Vector3 hips;  // where they belong
    float heading;
    uint64_t asked;
    int tries, refused;
    bool done, held;
    bool guest;     // one of ours, with this mod's name on them
    float wrong;    // at the last look: metres, and half a metre for each radian
    Learned shift;  // their own: several people take the same pose at the same time
};
inline std::vector<Sitter> g_sitters;

inline Learned learned(uint32_t pose) {
    for (const Learned& l : g_learned)
        if (l.pose == pose) return l;
    return {pose, 0, 0, -kHipsAboveSeat, 0};
}
inline void remember(const Learned& shift) {
    for (Learned& l : g_learned)
        if (l.pose == shift.pose) {
            l = shift;
            return;
        }
    g_learned.push_back(shift);
}
inline void askToSit(Sitter& s, uint64_t now) {
    const Learned& l = s.shift;
    float x, y;
    turn(s.heading, l.across, l.ahead, &x, &y);
    TASK::TASK_START_SCENARIO_AT_POSITION(s.who, s.pose, vec(s.hips.x + x, s.hips.y + y, s.hips.z + l.up), std::remainder(s.heading + l.turned, 2 * kPi), -1, FALSE, TRUE, 0, 0, FALSE);
    s.asked = now;
}
inline bool hipsOf(Ped who, Vector3* middle, float* heading) {
    static constexpr int kLeft = boneTag("SKEL_L_THIGH"), kRight = boneTag("SKEL_R_THIGH");
    const Vector3 l = PED::GET_PED_BONE_COORDS(who, kLeft, vec(0, 0, 0)), r = PED::GET_PED_BONE_COORDS(who, kRight, vec(0, 0, 0));
    const float wide = std::hypot(r.x - l.x, r.y - l.y);
    if (!std::isfinite(l.x + l.y + l.z + r.x + r.y + r.z) || wide < 0.06f || wide > 0.5f) return false;
    *middle = vec((l.x + r.x) / 2, (l.y + r.y) / 2, (l.z + r.z) / 2);
    *heading = std::atan2(r.y - l.y, r.x - l.x);  // their right hand side is the x of their own axes
    return true;
}
// At once: walking to a chair never worked. SEAT: the middle of the cushion.
inline void sitAt(Ped who, uint32_t pose, Vector3 seat, float heading, uint64_t now, bool guest = false) {
    seat.z += kHipsAboveSeat;
    Sitter s{who, pose, seat, heading, 0, 0, 0, false, false, guest, 0, learned(pose)};
    askToSit(s, now);
    for (Sitter& old : g_sitters)
        if (old.who == who) {
            old = s;
            return;
        }
    g_sitters.push_back(s);
}
inline void letUp(Ped who) {
    for (size_t i = 0; i < g_sitters.size(); ++i)
        if (g_sitters[i].who == who) {
            if (g_sitters[i].held && ENTITY::DOES_ENTITY_EXIST(who)) ENTITY::FREEZE_ENTITY_POSITION(who, FALSE);
            g_sitters.erase(g_sitters.begin() + static_cast<std::ptrdiff_t>(i));
            return;
        }
}
// Another save, or nobody there: no seat may be corrected any more, the old handles can mean somebody else.
inline void dropSitters() {
    for (const Sitter& s : g_sitters)
        if (s.held && ENTITY::DOES_ENTITY_EXIST(s.who)) ENTITY::FREEZE_ENTITY_POSITION(s.who, FALSE);
    g_sitters.clear();
}
// Whoever isn't near the seat any more was taken elsewhere: never pulled back.
inline bool stillThere(const Sitter& s) {
    if (!ENTITY::DOES_ENTITY_EXIST(s.who)) return false;
    if (s.guest) {
        char owner[65] = {};
        entityOwnerGet(s.who, owner, sizeof owner);
        if (std::strcmp(owner, kOwner) != 0) return false;
    }
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(s.who, FALSE);
    return std::hypot(at.x - s.hips.x, at.y - s.hips.y) < 3.5f && std::fabs(at.z - s.hips.z) < 3.5f;
}
inline bool settled(Ped who) {
    for (const Sitter& s : g_sitters)
        if (s.who == who) return s.done;
    return true;
}
inline void watchSitters(uint64_t now) {
    for (size_t i = 0; i < g_sitters.size(); ++i) {
        Sitter& s = g_sitters[i];
        if (s.done || now - s.asked < 1000) continue;
        if (!stillThere(s)) {
            s.done = true;
            continue;
        }
        if (!TASK::PED_HAS_USE_SCENARIO_TASK(s.who)) {  // right after creation it is sometimes not accepted
            if (++s.refused < 8) askToSit(s, now);
            else s.done = true;
            continue;
        }
        Vector3 at;
        float looks;
        if (!hipsOf(s.who, &at, &looks)) {
            logLine("[Casino] the hips of somebody who sits can't be found: left as they are");
            s.done = true;
            continue;
        }
        float across, ahead;
        turn(-s.heading, s.hips.x - at.x, s.hips.y - at.y, &across, &ahead);
        const float up = s.hips.z - at.z, turned = std::remainder(s.heading - looks, 2 * kPi), off = std::sqrt(across * across + ahead * ahead + up * up);
        char line[160];
        snprintf(line, sizeof line, "[Casino] seat 0x%08X, look %d: to move %.2f across, %.2f ahead, %.2f up, turn %.2f", s.pose, s.tries + 1, across, ahead, up, turned);
        logLine(line);
        const bool right = off < 0.05f && std::fabs(turned) < 0.12f;
        if (right || off > 2.5f) {
            if (right) remember(s.shift);
            s.done = true;
            continue;
        }
        const float wrong = off + 0.5f * std::fabs(turned);
        const bool helps = s.tries == 0 || wrong < 0.7f * s.wrong;
        s.wrong = wrong;
        if (++s.tries < 4 && helps) {
            Learned& l = s.shift;
            l.across = std::clamp(l.across + across, -1.5f, 1.5f);
            l.ahead = std::clamp(l.ahead + ahead, -1.5f, 1.5f);
            l.up = std::clamp(l.up + up, -1.5f, 1.5f);
            l.turned = std::remainder(l.turned + turned, 2 * kPi);
            askToSit(s, now);
            continue;
        }
        // Asking doesn't get them there: moved by hand and held
        const Vector3 is = ENTITY::GET_ENTITY_COORDS(s.who, FALSE);
        ENTITY::FREEZE_ENTITY_POSITION(s.who, TRUE);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(s.who, vec(is.x + s.hips.x - at.x, is.y + s.hips.y - at.y, is.z + up), FALSE, FALSE, FALSE, 0);
        ENTITY::SET_ENTITY_HEADING(s.who, std::remainder(ENTITY::GET_ENTITY_HEADING(s.who) + turned, 2 * kPi));
        s.held = s.done = true;
    }
}

// ---------- What stands in the game now ----------
struct Made {
    Entity e;
    bool tagged;  // carries this mod's name in ViceHook's list
    Role role;
    bool person;
    int station = -1, index = 0;
    bool car = false;
};
inline std::vector<Made> g_made;

// A dealer belongs behind the table. Once landed they are held there, and put back when something moved them anyway.
struct Dealer {
    Made made;
    Vector3 home;
    float heading;
    bool landed;
    int asked;     // how often they were told to stand like a shopkeeper
    int restless;  // how often in a row they had to be put back soon after the last time
    uint64_t putBack;
    uint32_t pose;
    bool seated;   // HOME is the cushion
};
// The car on the podium: it comes down on its wheels, is held there, and turns slowly.
struct ShowCar {
    Made made;
    Vector3 home;
    float heading;
    uint64_t since;
    int tries;
    bool fixed;
};
inline ShowCar g_car;
inline uint64_t g_now;  // of this turn
inline std::vector<Dealer> g_dealers;
inline uint64_t g_nextDealerLook;

// Still there, and still ours? After loading a save the game may give an old handle to something else.
inline bool ours(const Made& m) {
    if (!m.e.valid() || !ENTITY::DOES_ENTITY_EXIST(m.e)) return false;
    if (!m.tagged) return true;
    char owner[65] = {};
    entityOwnerGet(m.e, owner, sizeof owner);
    return std::strcmp(owner, kOwner) == 0;
}
inline void remove(Entity e) {
    alignas(16) Entity gone = e;  // the native takes a pointer and clears it
    ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&gone));
}
// Seen in the game on 2026-12-28: props still exist right after DELETE_ENTITY. So they are looked at again: after a
// second the other native is tried, and what is there after two goes far below the ground, out of sight and out of the way.
struct Going {
    Made made;
    uint64_t since;
    int tries;
};
inline std::vector<Going> g_going;

// Takes everything away. Never waits: also used while the plugin is being unloaded.
inline void clear(uint64_t now) {
    for (const Made& m : g_made) {
        if (!ours(m)) continue;
        if (m.car) {  // never with the player in it: then it is left to them, and an earlier run's leftovers go at the next start
            const Ped me = PLAYER::PLAYER_PED_ID();
            if (me.valid() && PED::IS_PED_IN_VEHICLE(me, m.e, FALSE, FALSE, FALSE)) {
                VEHICLE::SET_VEHICLE_DOORS_LOCKED(m.e, 1);
                ENTITY::FREEZE_ENTITY_POSITION(m.e, FALSE);
                logLine("[Casino] the player sits in the show car: it stays");
                continue;
            }
        }
        remove(m.e);
        g_going.push_back({m, now, 0});
    }
    g_made.clear();
    for (const Dealer& d : g_dealers)
        if (d.seated) letUp(d.made.e);
    g_dealers.clear();
    g_car = {};
}
// Every turn: did what was deleted really go?
inline void watchGoing(uint64_t now) {
    g_now = now;
    if (g_going.empty()) return;
    int late = 0, sunk = 0;
    for (size_t i = 0; i < g_going.size();) {
        Going& g = g_going[i];
        const uint64_t due = g.tries ? 2000 : 1000;
        if (now - g.since < due) {
            ++i;
            continue;
        }
        const bool there = ours(g.made);
        if (there && g.tries == 0) {
            alignas(16) Entity gone = g.made.e;
            if (g.made.car) VEHICLE::DELETE_VEHICLE(reinterpret_cast<Any>(&gone));
            else if (g.made.person) PED::DELETE_PED(reinterpret_cast<Any>(&gone));
            else OBJECT::DELETE_OBJECT(reinterpret_cast<Any>(&gone));
            g.tries = 1;
            ++late;
            ++i;
            continue;
        }
        if (there) {
            Vector3 at = ENTITY::GET_ENTITY_COORDS(g.made.e, FALSE);
            at.z = std::min(at.z - 150, -200.0f);  // below the map, also from the casino 400 m up
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g.made.e, at, FALSE, FALSE, FALSE, 0);
            ++sunk;
        }
        g_going[i] = g_going.back();
        g_going.pop_back();
    }
    char line[120];
    if (late) {
        snprintf(line, sizeof line, "[Casino] %d piece(s) still there a second after deleting: trying the other way", late);
        logLine(line);
    }
    if (sunk) {
        snprintf(line, sizeof line, "[Casino] %d piece(s) can't be deleted: put below the ground", sunk);
        logLine(line);
    }
    if (g_going.empty() && !sunk) logLine("[Casino] everything that was deleted is gone");
}
inline void watchDealers(uint64_t now) {
    if (now < g_nextDealerLook) return;
    g_nextDealerLook = now + 400;
    for (Dealer& d : g_dealers) {
        if (!ours(d.made)) continue;
        if (d.seated) {
            if (d.made.tagged && d.asked < 10 && settled(d.made.e) && !TASK::PED_HAS_USE_SCENARIO_TASK(d.made.e)) {  // also when they lost it later
                ++d.asked;
                sitAt(d.made.e, d.pose, d.home, d.heading, now, d.made.tagged);
            }
            continue;
        }
        const Vector3 at = ENTITY::GET_ENTITY_COORDS(d.made.e, FALSE);
        if (d.landed && d.asked < 10 && d.restless < 3 && !TASK::PED_HAS_USE_SCENARIO_TASK(d.made.e)) {
            ++d.asked;  // right after creation it is sometimes not accepted
            TASK::TASK_START_SCENARIO_IN_PLACE_HASH(d.made.e, d.pose, -1, TRUE, 0, d.heading, FALSE);
        }
        if (!d.landed) {  // where they stand now is their place, as far as the height goes
            d.home.z = at.z;
            d.landed = true;
        } else {
            const float turned = std::remainder(ENTITY::GET_ENTITY_HEADING(d.made.e) - d.heading, 2 * kPi);
            if (std::hypot(at.x - d.home.x, at.y - d.home.y) < 0.15f && std::fabs(at.z - d.home.z) < 0.3f && std::fabs(turned) < 0.2f) continue;
            // The pose itself may shift them a little: then it would be stopped and started for ever. After three times in
            // quick succession they do without it.
            const bool soon = d.putBack && now - d.putBack < 4000;
            d.restless = soon ? d.restless + 1 : d.restless >= 3 ? 3 : 0;
            d.putBack = now;
            if (d.restless == 3 && soon) logLine("[Casino] a dealer keeps moving out of place: standing without the shopkeeper pose");
            if (d.restless >= 3 || std::hypot(at.x - d.home.x, at.y - d.home.y) > 0.5f) TASK::CLEAR_PED_TASKS(d.made.e, TRUE, TRUE);
            if (!soon) d.asked = 0;
        }
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(d.made.e, d.home, FALSE, FALSE, FALSE, 0);
        ENTITY::SET_ENTITY_HEADING(d.made.e, d.heading);
        ENTITY::FREEZE_ENTITY_POSITION(d.made.e, TRUE);
    }
}
inline void watchCar(float dt) {
    if (!g_car.made.e.valid() || !ours(g_car.made)) return;
    const Entity e = g_car.made.e;
    if (g_car.fixed) {
        g_car.heading = std::remainder(g_car.heading + 0.15f * dt, 2 * kPi);
        ENTITY::SET_ENTITY_HEADING(e, g_car.heading);
        return;
    }
    if (!g_car.since) g_car.since = g_now;
    if (g_now - g_car.since < 2500) return;
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(e, FALSE);
    if ((std::hypot(at.x - g_car.home.x, at.y - g_car.home.y) > 0.5f || std::fabs(at.z - g_car.home.z) > 1.2f)) {  // it slid or fell: again
        Vector3 to = g_car.home;
        if (++g_car.tries < 3) {
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(e, to, FALSE, FALSE, FALSE, 0);
            g_car.since = g_now;
            return;
        }
        to.z -= 0.4f;  // held about where its wheels touch the podium
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(e, to, FALSE, FALSE, FALSE, 0);
        logLine("[Casino] the car doesn't stay on the podium by itself: held there");
    }
    ENTITY::FREEZE_ENTITY_POSITION(e, TRUE);
    g_car.fixed = true;
}
// What an earlier run of this mod may have left. Not the pieces (four at most) the game was still making when the mods were
// reloaded: nobody had their handles yet.
inline void clearLeftovers(uint64_t now) {
    Entity old[256];
    int n = entitiesOwnedBy(kOwner, old, 256);
    if (n > 256) n = 256;
    for (int i = 0; i < n; ++i)
        if (ENTITY::DOES_ENTITY_EXIST(old[i])) {
            g_going.push_back({{old[i], true, PLAIN, ENTITY::IS_ENTITY_A_PED(old[i]) != 0, -1, 0, ENTITY::IS_ENTITY_A_VEHICLE(old[i]) != 0}, now, 0});
            remove(old[i]);
        }
}
inline void keep(Entity e, Role role = PLAIN, bool person = false, int station = -1, int index = 0) { g_made.push_back({e, entityOwnerSet(e, kOwner) != 0, role, person, station, index}); }

// Measures every model. One the game doesn't know the size of yet is made once, so that it gets loaded. WAITs.
template <class KeepGoing>
bool measure(const Place& p, KeepGoing keepGoing, uint64_t now) {
    std::string guessed;
    for (int i = 0; i < MODELS; ++i) {
        const Model m = static_cast<Model>(i);
        if (isPerson(i)) continue;
        g_box[i] = boxOf(m);
        if (g_box[i].known) continue;
        if (!keepGoing()) return false;
        Entity sample;
        if (spawnObject(kKeys[i], vec(p.x, p.y, p.z), &sample) && sample.valid()) {
            keep(sample);
            ENTITY::FREEZE_ENTITY_POSITION(sample, TRUE);
            g_box[i] = boxOf(m);
            clear(now);
        }
        if (!g_box[i].known) guessed += " " + std::to_string(i);
    }
    logLine(guessed.empty() ? "[Casino] all sizes come from the game" : ("[Casino] sizes guessed for models" + guessed).c_str());
    return true;
}

// ---------- Building ----------
// Making one thing takes the game about a tenth of a second, most of it waiting. So several script fibers take pieces from
// the same list. They run in turns, never at the same moment: only at a WAIT can another one go on.
struct Work {
    std::vector<Piece> pieces;
    size_t next = 0;
    int inHand = 0, refused = 0;
    bool stopped = false;
};
inline std::shared_ptr<Work> g_work;

inline void finish(const Piece& piece, Entity e) {
    keep(e, piece.role, piece.person, piece.station, piece.index);
    g_made.back().car = piece.car;
    if (piece.car) {  // loose until it has come down on its wheels
        VEHICLE::SET_VEHICLE_DOORS_LOCKED(e, 2);
        ENTITY::SET_ENTITY_INVINCIBLE(e, TRUE);
        g_car = {g_made.back(), piece.pos, piece.heading, 0, 0, false};
        return;
    }
    if (piece.person) {  // not frozen: they first have to land
        PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(e, TRUE);
        ENTITY::SET_ENTITY_INVINCIBLE(e, TRUE);
        PED::SET_PED_CAN_RAGDOLL(e, FALSE);  // a punch doesn't knock them over
        PED::SET_PED_CAN_RAGDOLL_FROM_PLAYER_IMPACT(e, FALSE);
        Dealer d{g_made.back(), piece.pos, piece.heading, false, 0, 0, 0, piece.pose ? piece.pose : kShopkeeper, piece.seated};
        if (d.seated) d.home.z += piece.seat - 1.0f;
        g_dealers.push_back(d);
        return;
    }
    // It was loose for a few frames and may have tipped or dropped: fix it, then put it exactly where it belongs.
    ENTITY::FREEZE_ENTITY_POSITION(e, TRUE);
    ENTITY::SET_ENTITY_ROTATION(e, vec(0, 0, 0), 2, TRUE);  // upright; zero is zero in degrees and in radians
    ENTITY::SET_ENTITY_HEADING(e, piece.heading);
    measureTurn(e, piece.heading);
    if (g_casino && piece.role == CARD_PIECE) rotate(e, 0, kPi, piece.heading);  // face down until they are dealt
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(e, piece.pos, FALSE, FALSE, FALSE, 0);
    ENTITY::FREEZE_ENTITY_POSITION(e, TRUE);
}
// Makes the next piece of the list. False when there is none. WAITs: script fibers only.
inline bool workOne() {
    const std::shared_ptr<Work> work = g_work;  // stays alive while this waits, also when the list is given up
    if (!work || work->stopped || work->next >= work->pieces.size()) return false;
    const Piece piece = work->pieces[work->next++];
    ++work->inHand;
    Entity e;
    const uint64_t key = piece.key ? piece.key : kKeys[piece.model];
    const BOOL ok = piece.car ? spawnVehicle(key, piece.pos, piece.heading, &e) : piece.person ? spawnPed(key, piece.pos, piece.heading, &e) : spawnObject(key, piece.pos, &e);
    --work->inHand;
    if (!ok || !e.valid()) {
        ++work->refused;
        char line[96];
        snprintf(line, sizeof line, "[Casino] the game refused model %d (0x%016llX)", piece.model, static_cast<unsigned long long>(key));
        logLine(line);
    } else if (work->stopped) {  // given up meanwhile: nobody waits for this one
        Made late{e, entityOwnerSet(e, kOwner) != 0, piece.role, piece.person};
        late.car = piece.car;
        remove(e);
        g_going.push_back({late, g_now, 0});
    } else {
        finish(piece, e);
    }
    return true;
}
inline void stopWork() {
    if (g_work) g_work->stopped = true;
    g_work.reset();
}

// Builds the room. WAITs: script loop only. Stops when keepGoing() says so. Returns how many pieces the game refused, or
// -1 when it was stopped.
template <class KeepGoing>
int build(const Place& p, KeepGoing keepGoing, uint64_t now) {
    clear(now);
    if (!g_casino && !measure(p, keepGoing, now)) return -1;  // the casino needs no sizes
    const std::shared_ptr<Work> work = std::make_shared<Work>();
    work->pieces = g_casino ? planCasino(p) : plan(p);
    g_work = work;
    while (work->next < work->pieces.size() || work->inHand) {
        if (!keepGoing()) {
            stopWork();
            return -1;
        }
        if (!workOne()) WAIT(0);
    }
    g_work.reset();
    return work->refused;
}

}  // namespace room
