// Casino (.asi) for GTA VI: a test room with slots, blackjack and roulette.
//
//   games.h   the rules and the odds
//   table.h   playing on a screen: presses, rounds, the pictures (slots, roulette, the second blackjack table)
//   live.h    the live blackjack tables: sitting down, a dealer who deals card objects, chips
//   machines.h the live slot machines and the live roulette
//   arms.h    arms that reach for cards, chips and levers
// With the casino files installed (props/ and hall/) you go in through the doors of the Vice City Casino, to a
// hall of its own. Without them there is only the test room, made of the game's own props.
//   room.h    the room: where everything stands, building it, taking it away
//   this file the menu, the keys, the money, and the loop that ties it together
//
// Everything happens in one loop on ViceHook's script fiber (scriptMain). Kerosene's functions run between its turns and
// only leave a note of what is wanted: building the room and travelling have to wait for the game, which they may not.
#include <cstdio>
#include <cstdlib>
#include <string>
#include "kerosene_addon.h"
#include "live.h"
#include "machines.h"
#include "natives.h"
#include "room.h"
#include "table.h"

#define MOD_ID "suat.casino"  // never change it: Kerosene keeps the settings under this name
#define MOD_NAME "Casino"
#define MOD_VERSION "0.6"

#ifdef CASINO_TEST
uint64_t testClock();
static uint64_t nowMs() { return testClock(); }
#else
static uint64_t nowMs() { return GetTickCount64(); }
#endif

static HMODULE g_module;
static const KeroseneApiV1* g_kerosene;  // not null while Kerosene is running this mod

constexpr DWORD kPlayKey = 'U';
constexpr int64_t kPlayMoney = 10000;
// The Vice City Casino, as Kerosene landed there on 2026-12-28: held at 40 m, ground at 5.9.
constexpr float kNearCasinoX = -173.1f, kNearCasinoY = 3108.8f, kNearCasinoHold = 40.0f;

// ---------- What is wanted (menu, keys) and what is so ----------
static bool g_roomWanted, g_askBuild, g_askGo, g_askPlay, g_stop;
static bool g_known;    // whether the casino files are there has been looked up
static bool g_inside;   // the player came in through the doors
static bool g_triedOut;  // the casino was closed with the player in it: they have been taken to the doors once
static uint64_t g_loadedAt;  // when the player was last seen appearing: a save made inside starts 400 m up
static const char* g_doorText;  // what the key does at a door, while the player stands at one
static bool g_playMoney = true;
static int g_least = 0, g_most = 6;  // places in table::kSizes: $10 and $1,000
static int64_t g_chips = kPlayMoney;
static int g_light = 1, g_lightOn;  // the casino lighting that is chosen, and the one that was asked for
static bool g_lightSet;             // the game took it: then it is ours to switch off

static bool g_haveSpot, g_built, g_building;
static room::Place g_spot;
static int g_failures;
static uint64_t g_nextTry, g_nextCheck;
static int g_marker;
static int g_playingAt = -1, g_nearest = -1;
static float g_playX[room::kMaxStations], g_playY[room::kMaxStations];
static int g_healthAtTable;
static Ped g_frozen;  // the player, while travelling
static Vector3 g_cameFrom;
static Ped g_atTable;  // who sat down

static bool g_menuOpen, g_hideAll, g_padInUse, g_syncRoomRow;
static uint64_t g_holdInputUntil, g_deafUntil;
static char g_playKeyName[96] = "U";
static KeroHotkey g_playHotkey;
static KeroItem g_roomRow;
static int g_vicePage, g_viceRoomRow;

static void notice(const char* text) {
    showNotification(text);
    char line[200];
    snprintf(line, sizeof line, "[Casino] %s", text);
    logLine(line);
}

// ---------- The spot and the play money, in the mod's own file ----------
static std::wstring g_file;

static void save() {
    if (g_file.empty()) return;
    char text[200];
    const int n = snprintf(text, sizeof text, "casino 1\nchips %lld\nspot %d %.3f %.3f %.3f %.5f\n", static_cast<long long>(g_chips), g_haveSpot ? 1 : 0,
                           g_spot.x, g_spot.y, g_spot.z, g_spot.heading);
    const std::wstring half = g_file + L".new";
    const HANDLE f = CreateFileW(half.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD written = 0;
    const bool ok = WriteFile(f, text, static_cast<DWORD>(n), &written, nullptr) && written == static_cast<DWORD>(n);
    CloseHandle(f);
    if (ok) MoveFileExW(half.c_str(), g_file.c_str(), MOVEFILE_REPLACE_EXISTING);
}
static void load() {
    const HANDLE f = CreateFileW(g_file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    char text[256] = {};
    DWORD got = 0;
    const BOOL ok = ReadFile(f, text, sizeof text - 1, &got, nullptr);
    CloseHandle(f);
    long long chips = 0;
    int have = 0;
    room::Place p;
    if (!ok || sscanf_s(text, "casino 1\nchips %lld\nspot %d %f %f %f %f", &chips, &have, &p.x, &p.y, &p.z, &p.heading) != 6) return;
    if (chips >= 0 && chips <= 1000000000000LL) g_chips = chips;
    const auto sane = [](float v) { return std::isfinite(v) && std::fabs(v) < 20000.0f; };
    if (have == 1 && sane(p.x) && sane(p.y) && sane(p.z) && sane(p.heading)) {
        g_spot = p;
        g_haveSpot = true;
    }
}

// ---------- Money ----------
struct GameBank : table::Bank {
    bool real() const override { return !g_playMoney; }
    int64_t balance(bool real) override { return real ? moneyGet(VH_MONEY_WALLET) : g_chips; }
    bool pay(bool real, int64_t net) override {
        if (!real) {
            g_chips += net;
            if (g_chips < 0) g_chips = 0;
            save();
            return true;
        }
        const bool ok = moneyAdd(VH_MONEY_WALLET, net) != 0;
        char line[96];
        snprintf(line, sizeof line, "[Casino] cash %+lld: %s", static_cast<long long>(net), ok ? "done" : "refused");
        logLine(line);
        return ok;
    }
};
static GameBank g_bank;
static table::Table g_table(g_bank);
static live::Live g_live(g_bank);
static live::Slots g_slots(g_bank);
static live::LiveRoulette g_roulette(g_bank);
static live::Game* const kLive[] = {&g_live, &g_slots, &g_roulette};

static bool playing() {
    for (const live::Game* g : kLive)
        if (g->open()) return true;
    return g_table.open();
}
static bool inRound() {
    for (const live::Game* g : kLive)
        if (g->busy()) return true;
    return g_table.busy();
}
static room::Place place() {
    if (!room::g_casino) return g_spot;
    room::Place p;
    p.x = room::kInsideX;
    p.y = room::kInsideY;
    p.z = room::kInsideZ;
    p.heading = room::kInsideHeading;
    return p;
}

// ---------- Presses ----------
static table::Press g_presses[32];
static int g_pressCount;

static void push(table::Press p) {
    if (g_pressCount < 32) g_presses[g_pressCount++] = p;
}
struct KeyPress {
    DWORD key;
    table::Press press;
    bool repeats;
};
static constexpr KeyPress kKeys[] = {
    {VK_UP, table::UP, true},         {VK_DOWN, table::DOWN, true},    {VK_LEFT, table::LEFT, true}, {VK_RIGHT, table::RIGHT, true},
    {VK_RETURN, table::ACCEPT, false}, {VK_BACK, table::BACK, false},  {VK_ESCAPE, table::BACK, false}, {'C', table::CLEAR, false},
    {VK_SPACE, table::SPIN, false},   {'Q', table::LESS, false},       {'E', table::MORE, false},
};
struct PadPress {
    uint32_t kerosene;
    DWORD vice;
    table::Press press;
};
static constexpr PadPress kPad[] = {
    {KEROSENE_PAD_UP, VK_GAMEPAD_DPAD_UP, table::UP},       {KEROSENE_PAD_DOWN, VK_GAMEPAD_DPAD_DOWN, table::DOWN},
    {KEROSENE_PAD_LEFT, VK_GAMEPAD_DPAD_LEFT, table::LEFT}, {KEROSENE_PAD_RIGHT, VK_GAMEPAD_DPAD_RIGHT, table::RIGHT},
    {KEROSENE_PAD_A, VK_GAMEPAD_A, table::ACCEPT},          {KEROSENE_PAD_B, VK_GAMEPAD_B, table::BACK},
    {KEROSENE_PAD_X, VK_GAMEPAD_X, table::CLEAR},           {KEROSENE_PAD_Y, VK_GAMEPAD_Y, table::SPIN},
    {KEROSENE_PAD_LB, VK_GAMEPAD_LEFT_SHOULDER, table::LESS}, {KEROSENE_PAD_RB, VK_GAMEPAD_RIGHT_SHOULDER, table::MORE},
};

// ---------- The room ----------
static void showRoomSwitch() {  // the menu's switch follows when the room goes off by itself
    if (g_viceRoomRow) menuItemSet(g_vicePage, g_viceRoomRow, g_roomWanted);
    g_syncRoomRow = true;  // Kerosene's row is changed from Kerosene's own turn
}
static void roomOff() {
    g_roomWanted = false;
    showRoomSwitch();
}
// COUNTS: a spin that is running is paid out. Not when the world changed under it: then the cash is another save's.
static void leaveTable(bool counts = true) {
    if (counts && g_table.open()) g_table.leave();
    else g_table.drop();
    for (live::Game* g : kLive) g->leave(counts);  // a hand of blackjack that isn't over costs nothing; a spin has its result
    if (g_playingAt >= 0) g_holdInputUntil = nowMs() + 300;  // the press that closed the screen is not for the game
    g_playingAt = -1;
}
static void removeRoom(bool counts = true) {
    leaveTable(counts);
    room::clear(nowMs());
    g_built = false;
    g_nearest = -1;
}
static void markerOn(bool on) {
    if (!on && g_marker) {
        mapMarkerRemove(g_marker);
        g_marker = 0;
    } else if (on && !g_marker) {
        const Vector3 at = room::g_casino ? room::vec(room::kDoors[0].x, room::kDoors[0].y, room::kDoors[0].z) : room::vec(g_spot.x, g_spot.y, g_spot.z);
        g_marker = mapMarkerAdd(at, VH_MARKER_OBJECTIVE);
        if (g_marker) mapMarkerColour(g_marker, VH_MARKER_COLOUR_GOLD);
        else logLine("[Casino] the game made no map marker");
    }
}
static float distanceTo(Vector3 p, float x, float y) { return std::hypot(p.x - x, p.y - y); }

// While the furniture is placed nothing else is watched: stop if the player drops out of the interior meanwhile.
static bool stillInside() {
    if (!room::g_casino) return true;
    const Ped me = PLAYER::PLAYER_PED_ID();
    return me.valid() && std::fabs(ENTITY::GET_ENTITY_COORDS(me, FALSE).z - room::kInsideZ) < 8;
}
static void tryBuild() {
    g_building = true;
    const uint64_t begun = nowMs();
    const int refused = room::build(place(), [] { return g_roomWanted && !g_stop && !g_askBuild && !g_askGo && stillInside(); }, nowMs());
    g_building = false;
    if (refused < 0) return room::clear(nowMs());
    const int made = static_cast<int>(room::g_made.size());
    char line[120];
    snprintf(line, sizeof line, "[Casino] room: %d pieces made, %d refused, %llu ms", made, refused,
             static_cast<unsigned long long>(nowMs() - begun));
    logLine(line);
    if (made < refused) {
        room::clear(nowMs());
        if (++g_failures >= 3) {
            notice("Casino: the game refuses to build the room. Try another place.");
            roomOff();
        }
        g_nextTry = nowMs() + 3000;
        return;
    }
    for (int i = 0; i < room::stationCount(); ++i) room::playSpot(room::station(i), &g_playX[i], &g_playY[i]);
    g_failures = 0;
    g_built = true;
    g_nextCheck = nowMs() + 2000;
    room::g_nextDealerLook = nowMs() + 1500;  // time to land
    notice(refused ? "Casino: ready, but some pieces are missing" : "Casino: ready to play");
}
// True when it had to wait for the game: the frame has moved on.
static bool keepRoom(Vector3 me) {
    if (!g_roomWanted) {
        if (g_built) removeRoom();
        markerOn(false);
        return false;
    }
    if (!room::g_casino && !g_haveSpot) {
        notice("Casino: first pick a place with Build room here");
        roomOff();
        return false;
    }
    markerOn(true);
    const room::Place p = place();
    // The casino lies right above its own building: the height counts too.
    const float away = distanceTo(me, p.x, p.y) + (room::g_casino ? std::fabs(me.z - p.z) : 0);
    if (g_built) {
        if (away > 200) {  // it comes back when you do
            removeRoom(false);
            markerOn(false);  // loading a save may have brought you here and taken it: made again on the next turn
            return false;
        }
        if (nowMs() >= g_nextCheck) {        // loading a save takes everything away
            g_nextCheck = nowMs() + 2000;
            size_t there = 0;
            for (const room::Made& m : room::g_made) there += room::ours(m) ? 1 : 0;
            if (there * 2 < room::g_made.size()) {
                removeRoom(false);
                markerOn(false);  // gone with the rest: made again on the next turn
            }
        }
    } else if (away < 60 && nowMs() >= g_nextTry && ENTITY::HAS_COLLISION_LOADED_AROUND_POSITION(room::vec(p.x, p.y, p.z))) {
        tryBuild();
        g_askPlay = false;  // pressed while things were still being placed
        return true;
    }
    return false;
}

static bool onFoot(Ped me) {
    if (!PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE)) return true;
    notice("Casino: get out of the vehicle first");
    return false;
}
static void buildHere(Ped me) {
    if (room::g_casino) return notice("Casino: the real casino is installed, so the test room isn't needed");
    if (!onFoot(me)) return;
    if (g_built) {  // the old room would be in the way. If the new place is no good, it is built again
        removeRoom();
        WAIT(200);
        if (!g_roomWanted) return;  // switched off meanwhile
    }
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(me, FALSE);
    room::Place p;
    p.heading = ENTITY::GET_ENTITY_HEADING(me);
    float dx, dy;
    room::turn(p.heading, 0, room::kDepth / 2 + 2, &dx, &dy);  // the door is 2 m in front of you
    p.x = at.x + dx;
    p.y = at.y + dy;
    p.z = at.z;
    if (!room::levelGround(&p)) return notice("Casino: the ground ahead isn't flat enough. It needs 12 by 10 metres.");
    markerOn(false);
    g_spot = p;
    g_haveSpot = true;
    save();
    g_failures = 0;
    g_nextTry = 0;
    g_roomWanted = true;
    showRoomSwitch();
}

// ---------- Light and air ----------
// The lighting the game itself has for rooms, over that of the street and the weather, while the player is inside. The
// exposures are those of the game's files: the casino's own gambling rooms are made darker than the street, its entrance
// much brighter. The hall is lit by small lamps, so it needs the bright one.
struct Lighting {
    const char* menu;
    const char* name;
    float exposure;
};
static constexpr Lighting kLights[] = {{"Lamps only", nullptr, 0}, {"Bright casino", "id12_cas1_entrance", 2.0f}, {"Hotel lobby", "sb01_hot_1_bespoke_lobby", 1.5f}, {"Private room", "ID12b_Cas_1_Bespoke_CEO_Room", 0}, {"Dim casino", "ID12b_Cas_1_Bespoke_Gambling_A", -0.5f}};
constexpr int kLightCount = sizeof kLights / sizeof kLights[0];
// What the game counts with, by name. The wind grows with the height: 30 to 50 km/h at 500 m, and the hall hangs at 400 m.
// These are the seven zeros of the game's own "no wind".
static constexpr const char* kStill[] = {"wind_speed_mult", "wind_convection_ground_speed_kmh", "wind_convection_onoffshore_speed_kmh", "wind_prevailing_speed_min_at_bottom_falloff_kmh",
                                         "wind_prevailing_speed_max_at_bottom_falloff_kmh", "wind_prevailing_speed_min_at_top_falloff_kmh", "wind_prevailing_speed_max_at_top_falloff_kmh"};
enum LightVar { V_EXPOSURE, V_LAMPS, V_BOUNCE, V_SUN, V_SKY, V_SKY_G, V_SKY_B, V_WARM, LIGHT_VARS };
static constexpr const char* kLightVars[LIGHT_VARS] = {"postfx_exposure", "light_intensity_mult", "indirect_light_local_lights_multiplier", "light_dir_mult", "indirect_light_sky_global_multiplier",
                                                       "ambient_sky_color_mult_g", "ambient_sky_color_mult_b", "color_temperature_target"};
static float g_brightness = 0, g_lampPower = 1, g_warmth = 0.7f;  // the menu's sliders
static bool g_airSet, g_lightDirty;
static uint32_t joaat(const char* s) {
    uint32_t h = 0;
    for (; *s; ++s) {
        h += static_cast<uint8_t>(*s >= 'A' && *s <= 'Z' ? *s + 32 : *s);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    return h + (h << 15);
}
static void hold(const char* name, float value) {
    if (timecycleVarSet(joaat(name), value)) return;
    char line[120];
    snprintf(line, sizeof line, "[Casino] the game doesn't know the value %s", name);
    logLine(line);
}
static void airAndLight() {
    const float v[LIGHT_VARS] = {kLights[g_light].exposure + g_brightness, g_lampPower, 1.6f, 0.0f, 0.35f, 0.80f, 0.58f, g_warmth};
    for (int i = 0; i < LIGHT_VARS; ++i) hold(kLightVars[i], v[i]);
    if (!g_airSet)
        for (const char* n : kStill) hold(n, 0);
    g_airSet = true;
    g_lightDirty = false;
}
static void lightOff() {
    if (g_lightSet) timecycleClear();
    g_lightSet = false;
    g_lightOn = 0;
    if (!g_airSet) return;
    g_airSet = false;
    for (const char* n : kLightVars) timecycleVarClear(joaat(n));
    for (const char* n : kStill) timecycleVarClear(joaat(n));
}
// True when it had to wait for the game: the frame has moved on.
static bool keepLight() {
    if (!g_inside) {
        lightOff();
        return false;
    }
    if (!g_airSet || g_lightDirty) airAndLight();
    if (g_light == g_lightOn) return false;
    if (!g_light) {
        if (g_lightSet) timecycleClear();
        g_lightSet = false;
        g_lightOn = 0;
        return false;
    }
    g_lightOn = g_light;  // also if the game refuses: not asked again
    g_lightSet = true;  // before the call: it waits, and the mods may be reloaded meanwhile
    if (!timecycleSet(joaat(kLights[g_light].name), 1.0f)) {
        g_lightSet = false;
        logLine("[Casino] the game doesn't know this lighting: only the lamps light the hall");
    }
    return true;
}

// ---------- Travelling ----------
static void put(Ped who, Vector3 to) { ENTITY::SET_ENTITY_COORDS(who, to, FALSE, FALSE, FALSE, FALSE, 0); }
static void letGo() {
    if (g_frozen.valid() && ENTITY::DOES_ENTITY_EXIST(g_frozen)) ENTITY::FREEZE_ENTITY_POSITION(g_frozen, FALSE);
    g_frozen = {};
}
// Waits until the ground below (x, y, LOOK) has loaded, with the player held at height HOLD. WAITs: script loop only.
// EXPECTED: only ground at about that height counts (the interior lies right above the real casino). NAN: any.
static bool waitForGround(float x, float y, float hold, float look, float expected, float* z, uint64_t most) {
    const uint64_t end = nowMs() + most;
    int seen = 0;
    while (nowMs() < end && !g_stop) {
        WAIT(100);
        STREAMING::REQUEST_COLLISION_AT_COORD(room::vec(x, y, hold));
        const bool there = ENTITY::HAS_COLLISION_LOADED_AROUND_POSITION(room::vec(x, y, hold)) && room::groundBelow(x, y, look, z) && !(std::fabs(*z - expected) > 1.5f);  // false for NAN
        seen = there ? seen + 1 : 0;
        if (seen >= 5) return true;  // for half a second: the first answer can be too early
    }
    return false;
}
// Takes the player to (x, y), held at HOLD until the ground below LOOK is there. Otherwise back to where they were.
static bool travel(Ped me, float x, float y, float hold, float look, float expected, float heading, bool turn, uint64_t most) {
    const Vector3 from = ENTITY::GET_ENTITY_COORDS(me, FALSE);
    g_cameFrom = from;
    g_frozen = me;
    ENTITY::FREEZE_ENTITY_POSITION(me, TRUE);
    put(me, room::vec(x, y, hold));
    float z = 0;
    const bool arrived = waitForGround(x, y, hold, look, expected, &z, most);
    if (arrived) {
        put(me, room::vec(x, y, z + 1.0f));
        if (turn) ENTITY::SET_ENTITY_HEADING(me, heading);
    } else {
        put(me, from);
        waitForGround(from.x, from.y, from.z, from.z + 1.0f, NAN, &z, 5000);  // don't drop them through ground that isn't back yet
    }
    letGo();
    g_askPlay = false;  // pressed on the way: not meant for where you are now
    return arrived;
}
static bool goOutside(Ped me) {  // to the pavement before the doors
    const room::Door& d = room::kDoors[0];
    float dx, dy;
    room::turn(room::kOutHeading, 0, 2.5f, &dx, &dy);
    const bool there = travel(me, d.x + dx, d.y + dy, d.z + 1.5f, d.z + 2.0f, d.z, room::kOutHeading, true, 12000);
    if (there) g_inside = false;
    return there;
}
static void goInside(Ped me) {
    const Vector3 in = room::toWorld(place(), room::kArriveX, room::kArriveY);
    if (travel(me, in.x, in.y, room::kInsideZ + 1.2f, room::kInsideZ + 1.5f, room::kInsideZ, room::kInsideHeading, true, 15000)) {
        g_inside = true;
        g_failures = 0;
        g_nextTry = 0;
    } else {
        notice("Casino: the inside didn't load. Run install.ps1 again.");
    }
}
static void goToRoom(Ped me) {
    if (!onFoot(me)) return;
    if (room::g_casino) {
        if (!g_roomWanted) {
            g_roomWanted = true;
            showRoomSwitch();
        }
        if (!goOutside(me)) notice("Casino: the doors didn't load, so you are back where you were");
        return;
    }
    float x = kNearCasinoX, y = kNearCasinoY, look = kNearCasinoHold, hold = kNearCasinoHold;
    if (g_haveSpot) {
        const Vector3 door = room::toWorld(g_spot, 0, -room::kDepth / 2 - 2);
        x = door.x;
        y = door.y;
        look = g_spot.z + 2.5f;
        hold = g_spot.z + 1.5f;
    }
    const bool arrived = travel(me, x, y, hold, look, NAN, g_spot.heading, g_haveSpot, 10000);
    if (!arrived) notice("Casino: no ground found there, so you are back where you were");
    else if (!g_haveSpot) notice("Casino: you are near the casino. Find open, flat ground, then use Build room here.");
    else if (!g_roomWanted) notice("Casino: this is the place. Turn the room on to see it.");
}

static void prompt(const char* what) {
    if (g_hideAll || g_menuOpen) return;
    char line[160];
    if (g_playKeyName[0]) snprintf(line, sizeof line, "%s   %s", g_playKeyName, what);
    else snprintf(line, sizeof line, "To play, give Casino a key in F4 > Addons > Casino");
    const float w = getTextWidth(line, 0.028f) * ui::g_aspect + 0.05f;
    ui::rect(-w / 2, 0.80f, w, 0.05f, ui::kPanel);
    ui::rect(-w / 2, 0.80f, w, 0.004f, ui::kGold);
    ui::text(line, 0, 0.809f, 0.028f, ui::kWhite, ui::CENTRE);
}

// The doors of the casino. True when the player went through one: the frame has moved on.
static bool watchDoors(Ped me, Vector3 at) {
    g_doorText = nullptr;
    if (!room::g_casino) return false;
    if (g_playingAt >= 0) {
        if (g_roomWanted || !g_built) return false;
        leaveTable();  // closed in the middle of a game: a spin that is running counts, then out through the doors
    }
    const room::Place in = place();
    float x, y;
    room::turn(-in.heading, at.x - in.x, at.y - in.y, &x, &y);
    const float off = std::hypot(x, y);
    const bool overhead = off < 60 && at.z > 60;  // anywhere above the building
    const bool walking = overhead && !PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE);  // whoever flies past has nothing to do with it
    const bool high = walking && std::fabs(at.z - in.z) < 8 && off < 25;
    const bool fell = walking && !high && at.z < in.z - 7 && (g_inside || (off < 25 && nowMs() - g_loadedAt < 20000));
    if (fell) {
        logLine("[Casino] the player fell out of the interior: taken to the doors");
        goOutside(me);
        return true;
    }
    g_inside = high;  // also after the mods were reloaded in here
    if (high && !g_roomWanted && g_built && !g_triedOut) {  // closed with the player in it: first out, then the walls may go
        g_triedOut = true;
        goOutside(me);
        return true;
    }
    if (g_roomWanted) g_triedOut = false;
    int door = -1;
    if (high && std::hypot(x - room::kArriveX, y - room::kArriveY) < 0.9f) g_doorText = "Leave the casino";
    else if (!high && g_roomWanted)
        for (const room::Door& d : room::kDoors)
            if (distanceTo(at, d.x, d.y) < 3.0f && std::fabs(at.z - d.z) < 3) door = 0;
    if (door >= 0) g_doorText = "Enter the casino";
    if (!g_doorText) return false;
    if (!g_askPlay) {
        prompt(g_doorText);
        return false;
    }
    g_askPlay = false;
    if (!onFoot(me)) return true;
    if (high) goOutside(me);
    else goInside(me);
    return true;
}

// ---------- At the tables ----------
// Out of play money: the house gives new, so that nobody stands before a table that refuses them.
static void keepPlaying() {
    if (!g_playMoney || inRound() || g_chips >= table::kSizes[g_least]) return;
    g_chips = std::max(kPlayMoney, table::kSizes[g_least]);
    save();
    notice("Casino: out of play money. The house gives you new play money.");
}
// Has the room vanished? Three pieces tell: one alone can have been deleted by hand.
static bool roomGone() {
    const size_t n = room::g_made.size();
    return n < 3 || room::ours(room::g_made[0]) + room::ours(room::g_made[n / 2]) + room::ours(room::g_made[n - 1]) < 2;
}
static void watchTables(Ped me, Vector3 at, float dt) {
    if (!g_built) {
        g_nearest = -1;
        g_askPlay = false;
        return;
    }
    // Where the player stands, in the room's own metres.
    const room::Place p = place();
    float x, y;
    room::turn(-p.heading, at.x - p.x, at.y - p.y, &x, &y);
    const bool sameFloor = std::fabs(at.z - p.z) < 3;
    const int health = ENTITY::GET_ENTITY_HEALTH(me);

    if (g_playingAt >= 0) {
        const float off = std::hypot(x - g_playX[g_playingAt], y - g_playY[g_playingAt]);
        if (me != g_atTable || off > 50 || roomGone()) {  // another save, or another character
            leaveTable(false);
            return;
        }
        if (health <= 0 || health < g_healthAtTable || off > 3.0f || !sameFloor) {
            leaveTable();
            return;
        }
        g_healthAtTable = health;
        keepPlaying();
        g_table.limits(table::kSizes[g_least], table::kSizes[g_most]);
        for (live::Game* g : kLive) g->limits(table::kSizes[g_least], table::kSizes[g_most]);
        const int n = g_pressCount;
        g_pressCount = 0;
        for (int i = 0; i < n && playing(); ++i) {
            g_table.press(g_presses[i]);
            for (live::Game* g : kLive) g->press(g_presses[i]);
        }
        g_table.tick(dt);
        for (live::Game* g : kLive) g->tick(dt);
        if (!playing()) leaveTable();
        else if (!g_hideAll) {
            g_table.draw(g_padInUse);
            for (live::Game* g : kLive) g->draw(g_padInUse);
        }
        g_askPlay = false;
        return;
    }
    g_nearest = -1;
    float best = 1.5f;
    for (int i = 0; i < room::stationCount() && sameFloor; ++i) {
        const float off = std::hypot(x - g_playX[i], y - g_playY[i]);
        if (off < best) {
            best = off;
            g_nearest = i;
        }
    }
    if (g_nearest >= 0 && room::station(g_nearest).taken) g_nearest = -1;  // a guest sits there
    const bool play = g_askPlay && g_nearest >= 0 && health > 0 && !roomGone();
    g_askPlay = false;
    if (play) {
        if (!onFoot(me)) return;
        keepPlaying();
        g_playingAt = g_nearest;
        g_atTable = me;
        g_healthAtTable = health;
        g_pressCount = 0;
        g_deafUntil = nowMs() + 250;  // the press that opened it is not a bet
        g_table.limits(table::kSizes[g_least], table::kSizes[g_most]);
        for (live::Game* g : kLive) g->limits(table::kSizes[g_least], table::kSizes[g_most]);
        const room::Game game = room::station(g_playingAt).game;
        const room::Spot& spot = room::g_spots[g_playingAt];
        if (game == room::LIVE_BLACKJACK) g_live.start(me, spot, room::g_made, g_playingAt);
        else if (game == room::LIVE_SLOT) g_slots.start(me, spot, room::g_made, g_playingAt);
        else if (game == room::LIVE_ROULETTE) g_roulette.start(me, spot, room::g_made);
        else g_table.start(game);
        return;
    }
    if (g_nearest < 0 || g_doorText) return;  // one line at a time
    static constexpr const char* kNames[] = {"", "Play the slots", "Play blackjack on the screen", "Play roulette", "Play blackjack", "Play the slot machine", "Play roulette"};
    prompt(kNames[room::station(g_nearest).game]);
}

// ---------- Kerosene ----------
// These return at once and never WAIT.
static void KEROSENE_CALL onRoom(void*, int32_t on) {
    g_roomWanted = on != 0;
    g_failures = 0;
    g_nextTry = 0;
}
static void KEROSENE_CALL onGo(void*) { g_askGo = true; }
static void KEROSENE_CALL onBuild(void*) { g_askBuild = true; }
static void KEROSENE_CALL onPlayMoney(void*, int32_t on) { g_playMoney = on != 0; }
static void KEROSENE_CALL onLeast(void*, int32_t i) { g_least = i < 0 || i >= table::kSizeCount ? 0 : i; }
static void KEROSENE_CALL onMost(void*, int32_t i) { g_most = i < 0 || i >= table::kSizeCount ? 0 : i; }
static void KEROSENE_CALL onSeatHeight(void*, float v) { live::g_seatHeight = std::isfinite(v) ? v : 0; }
static void KEROSENE_CALL onSeatDistance(void*, float v) { live::g_seatDistance = std::isfinite(v) ? v : 0; }
static void KEROSENE_CALL onLight(void*, int32_t i) {
    g_light = i < 0 || i >= kLightCount ? 0 : i;
    g_lightDirty = true;
}
static float within(float v, float lo, float hi, float otherwise) { return std::isfinite(v) ? std::clamp(v, lo, hi) : otherwise; }
static void KEROSENE_CALL onBrightness(void*, float v) {
    g_brightness = within(v, -3, 3, 0);
    g_lightDirty = true;
}
static void KEROSENE_CALL onLampPower(void*, float v) {
    g_lampPower = within(v, 0.25f, 5, 1);
    g_lightDirty = true;
}
static void KEROSENE_CALL onWarmth(void*, float v) {
    g_warmth = within(v, 0, 1, 0.7f);
    g_lightDirty = true;
}
static void KEROSENE_CALL onGuests(void*, int32_t on) { room::g_guests = on != 0; }
static void KEROSENE_CALL onRefill(void*) {
    if (inRound()) return notice("Casino: finish this round first");
    if (g_chips < kPlayMoney) g_chips = kPlayMoney;
    save();
}
static void KEROSENE_CALL showStatus(void*, char* out, uint32_t cap) {
    snprintf(out, cap, "%s", g_building ? "Building" : g_built ? "Open" : g_roomWanted ? (room::g_casino ? "Open: go in through the doors" : "On, when you are near") : room::g_casino ? "Closed" : g_haveSpot ? "Off" : "Casino files not installed: test room only");
}
static void KEROSENE_CALL showChips(void*, char* out, uint32_t cap) { snprintf(out, cap, "%s", table::money(g_chips).c_str()); }
static void KEROSENE_CALL onPlayKey(void*, KeroHotkey, uint32_t event) {
    if (event == KEROSENE_HOTKEY_DOWN && g_playingAt < 0) g_askPlay = true;
}
static void KEROSENE_CALL onEffectsOff(void*, const KeroEventV1*) { roomOff(); }

static void KEROSENE_CALL onKeroseneTick(void*, double) {
    const KeroseneApiV1* k = g_kerosene;
    if (!k) return;
    void* c = k->context;
    const uint32_t state = k->get_state(c);
    g_menuOpen = (state & KEROSENE_STATE_MENU_OPEN) != 0;
    g_hideAll = (state & KEROSENE_STATE_CLEAN_MODE) != 0;
    if (g_syncRoomRow) {
        g_syncRoomRow = false;
        k->item_set_toggle(c, g_roomRow, g_roomWanted);
    }
    if (g_playingAt < 0) {
        KeroHotkeyInfoV1 info{};
        info.size = sizeof info;
        if ((g_nearest >= 0 || g_doorText) && g_playHotkey && k->hotkey_get_info(c, g_playHotkey, &info) == KEROSENE_OK)
            snprintf(g_playKeyName, sizeof g_playKeyName, "%s%s%s", info.key_text, info.key_text[0] && info.pad_text[0] ? "  or  " : "", info.pad_text);
        if (nowMs() >= g_holdInputUntil) return;
    }
    k->input_capture(c, KEROSENE_CAPTURE_KEYBOARD | KEROSENE_CAPTURE_PAD | KEROSENE_CAPTURE_MOUSE);
    KeroPadStateV1 pad{};
    pad.size = sizeof pad;
    const bool havePad = k->pad_state(c, &pad) == KEROSENE_OK;
    g_padInUse = havePad && pad.in_use;
    if (g_playingAt < 0 || g_menuOpen || nowMs() < g_deafUntil) return;
    for (const KeyPress& p : kKeys) {
        const uint32_t s = k->key_state(c, p.key);
        if ((s & KEROSENE_INPUT_PRESSED) || (p.repeats && (s & KEROSENE_INPUT_REPEATED))) push(p.press);
    }
    if (havePad)
        for (const PadPress& p : kPad)
            if (pad.pressed & p.kerosene) push(p.press);
}

KEROSENE_ADDON_MANIFEST(MOD_ID, MOD_NAME, MOD_VERSION, 3);

static const char* const kSizeNames[table::kSizeCount] = {"$10", "$20", "$50", "$100", "$200", "$500", "$1,000", "$2,000", "$5,000", "$10,000"};

extern "C" {
KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1* out) {
    out->abi_major = KEROSENE_ADDON_ABI_MAJOR;
    out->abi_minor = 3;
    snprintf(out->id, sizeof out->id, "%s", MOD_ID);
    snprintf(out->name, sizeof out->name, "%s", MOD_NAME);
    snprintf(out->version, sizeof out->version, "%s", MOD_VERSION);
    return KEROSENE_OK;
}

KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* api) {
    if (api->abi_major != KEROSENE_ADDON_ABI_MAJOR || !KEROSENE_API_HAS(api, input_capture)) return KEROSENE_UNSUPPORTED_ABI;
    void* c = api->context;
    char folder[512] = {};
    if (api->get_data_dir(c, folder, sizeof folder) == KEROSENE_OK) {
        wchar_t wide[512] = {};
        if (MultiByteToWideChar(CP_UTF8, 0, folder, -1, wide, 512)) {
            g_file = std::wstring(wide) + L"casino.txt";
            load();
        }
    }

    const KeroMenu page = api->menu_create(c, MOD_NAME);
    g_roomRow = api->add_toggle(c, page, "Casino open", "Opens the doors of the Vice City Casino, with everything in it. Off takes everything away again.", g_roomWanted, onRoom, nullptr);
    api->item_set_saved(c, g_roomRow, 1);
    api->add_action(c, page, "Go to the casino", "Takes you to the doors of the Vice City Casino, and opens it.", onGo, nullptr);
    api->add_action(c, page, "Build room here", "Only without the casino files: a test room in front of you. Needs 12 by 10 metres of flat ground.", onBuild, nullptr);
    api->add_info(c, page, "Status", "Whether the room is there.", showStatus, nullptr);
    api->add_header(c, page, "Money");
    api->add_toggle(c, page, "Play money", "On: you bet play money. Off: you bet your character's own cash. It is on again every time the game starts.", g_playMoney, onPlayMoney, nullptr);
    api->add_info(c, page, "Play money left", "Your play money is kept between sessions.", showChips, nullptr);
    api->add_action(c, page, "Refill play money", "Back to $10,000, if you have less. When you run out, this happens by itself.", onRefill, nullptr);
    const KeroItem least = api->add_list(c, page, "Smallest bet", "The lowest bet or chip at every table.", kSizeNames, table::kSizeCount, g_least, onLeast, nullptr);
    api->item_set_saved(c, least, 1);
    const KeroItem most = api->add_list(c, page, "Largest bet", "The highest bet. In roulette: the most on one spot. If it is below the smallest bet, the smallest bet counts.", kSizeNames, table::kSizeCount, g_most, onMost, nullptr);
    api->item_set_saved(c, most, 1);

    api->add_header(c, page, "The hall");
    static const char* kLightNames[kLightCount];
    for (int i = 0; i < kLightCount; ++i) kLightNames[i] = kLights[i].menu;
    const KeroItem light = api->add_list(c, page, "Lighting", "The game's own lighting for casino rooms, on top of the lamps. Changes at once while you are inside.", kLightNames, kLightCount, g_light, onLight, nullptr);
    api->item_set_saved(c, light, 1);
    const KeroItem bright = api->add_float(c, page, "Brightness", "Lighter (+) or darker (-). Changes while you look, in a second or two.", g_brightness, -3, 3, 0.25f, "%.2f", onBrightness, nullptr);
    api->item_set_saved(c, bright, 1);
    const KeroItem power = api->add_float(c, page, "Lamp strength", "How strongly the lamps themselves shine.", g_lampPower, 0.25f, 5, 0.25f, "%.2f x", onLampPower, nullptr);
    api->item_set_saved(c, power, 1);
    const KeroItem warm = api->add_float(c, page, "Colour", "0 and 1 are the two ends between cold and warm.", g_warmth, 0, 1, 0.05f, "%.2f", onWarmth, nullptr);
    api->item_set_saved(c, warm, 1);
    const KeroItem guests = api->add_toggle(c, page, "Guests", "Other people in the casino. Off gives a few more frames per second. Counts from the next time you go in.", room::g_guests, onGuests, nullptr);
    api->item_set_saved(c, guests, 1);
    api->add_header(c, page, "Chairs");
    const KeroItem high = api->add_float(c, page, "Seat height", "If you float above the chair or sink into it. Sit down again to see the change.", 0, -0.8f, 0.8f, 0.05f, "%.2f m", onSeatHeight, nullptr);
    api->item_set_saved(c, high, 1);
    const KeroItem back = api->add_float(c, page, "Seat distance", "Further from the table (+) or closer to it (-).", 0, -0.4f, 0.4f, 0.05f, "%.2f m", onSeatDistance, nullptr);
    api->item_set_saved(c, back, 1);

    KeroHotkeyDescV1 key{};
    key.size = sizeof key;
    key.id = "play";
    key.name = "Play, enter or leave";
    key.description = "Starts the game you stand at, and goes through the casino doors.";
    key.key = kPlayKey;
    key.pad = KEROSENE_PAD_RB | KEROSENE_PAD_A;
    key.flags = KEROSENE_HOTKEY_ON_FOOT;
    key.callback = onPlayKey;
    g_playHotkey = api->register_hotkey(c, &key);
    if (g_playHotkey) api->add_hotkey_row(c, page, g_playHotkey);

    api->register_tick(c, onKeroseneTick, nullptr);
    api->subscribe(c, KEROSENE_EVENT_EFFECTS_OFF, onEffectsOff, nullptr);
    g_kerosene = api;
    logLine("[Casino] page made in the Kerosene menu");
    return KEROSENE_OK;
}

// Turned off in Kerosene, or Kerosene is going: the loop takes the room away on its next turn.
KEROSENE_EXPORT void KEROSENE_CALL kerosene_addon_shutdown(void) {
    g_kerosene = nullptr;
    g_roomRow = 0;
    g_playHotkey = 0;
    g_menuOpen = g_hideAll = false;
    snprintf(g_playKeyName, sizeof g_playKeyName, "U");
    g_roomWanted = false;
}
}

// ---------- ViceHook: for when Kerosene isn't there, and for the simulator ----------
enum ViceRow { V_ROOM, V_GO, V_BUILD, V_PLAY_MONEY, V_REFILL };
static void onViceRow(int, int, int value, void* row) {
    switch (static_cast<ViceRow>(reinterpret_cast<intptr_t>(row))) {
        case V_ROOM: onRoom(nullptr, value); break;
        case V_GO: onGo(nullptr); break;
        case V_BUILD: onBuild(nullptr); break;
        case V_PLAY_MONEY: onPlayMoney(nullptr, value); break;
        case V_REFILL: onRefill(nullptr); break;
    }
}
static int addViceRow(const char* label, int kind, int value, ViceRow row) {
    VhMenuItem item{sizeof(VhMenuItem)};
    item.kind = kind;
    item.label = label;
    item.value = value;
    item.max = 1;
    item.callback = onViceRow;
    item.ctx = reinterpret_cast<void*>(static_cast<intptr_t>(row));
    return menuItemAdd(g_vicePage, &item);
}
// No natives here: it only notes what was pressed.
static void onKey(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL wasDown, BOOL isUp) {
    if (g_kerosene || isUp) return;  // with Kerosene, the keys come from Kerosene
    if (g_playingAt < 0) {
        if (key == kPlayKey && !wasDown) g_askPlay = true;
        return;
    }
    if (nowMs() < g_deafUntil) return;
    for (const KeyPress& p : kKeys)
        if (p.key == key && (!wasDown || p.repeats)) {
            g_padInUse = false;
            push(p.press);
        }
    for (const PadPress& p : kPad)
        if (p.vice == key && !wasDown) {
            g_padInUse = true;
            push(p.press);
        }
}

// Just before the plugin is unloaded: put the game back. No waiting here.
static void onUnload() {
    g_stop = true;
    g_table.drop();
    g_slots.drop();
    g_roulette.drop();
    g_live.leave(true);
    live::standUp(live::g_seated, true);
    g_playingAt = -1;
    if (g_frozen.valid() && ENTITY::DOES_ENTITY_EXIST(g_frozen)) put(g_frozen, g_cameFrom);  // halfway through a journey: back to its start
    letGo();
    markerOn(false);
    live::dropArms();
    lightOff();
    room::stopWork();
    room::clear(nowMs());
}

// Help with furnishing: they take pieces from the same list as the main loop.
static void helperMain() {
    for (;;) {
        WAIT(0);
        while (!g_stop && room::workOne()) {}
    }
}
static void scriptMain() {
    g_vicePage = menuPageAdd(g_module, MOD_NAME);
    g_viceRoomRow = addViceRow("Casino open", VH_ITEM_TOGGLE, 0, V_ROOM);
    addViceRow("Go to the casino", VH_ITEM_ACTION, 0, V_GO);
    addViceRow("Build room here", VH_ITEM_ACTION, 0, V_BUILD);
    addViceRow("Play money", VH_ITEM_TOGGLE, 1, V_PLAY_MONEY);
    addViceRow("Refill play money", VH_ITEM_ACTION, 0, V_REFILL);
    room::clearLeftovers(nowMs());
    logLine("[Casino] loaded");

    uint64_t last = nowMs(), nextMeasure = 0;
    for (;;) {
        WAIT(0);  // on every turn: gives the frame back to the game
        const uint64_t now = nowMs();
        const float dt = now - last > 100 ? 0.1f : static_cast<float>(now - last) / 1000;
        last = now;
        const Ped me = PLAYER::PLAYER_PED_ID();
        room::watchGoing(now);
        if (g_built) {
            room::watchDealers(now);
            room::watchCar(dt);
        }
        if (!me.valid()) {  // a loading screen
            g_loadedAt = 0;
            if (g_playingAt >= 0) leaveTable(false);
            markerOn(false);
            g_inside = false;
            lightOff();
            live::dropArms();  // after loading, the old handles may mean somebody else
            room::dropSitters();
            continue;
        }
        if (!g_loadedAt) g_loadedAt = now;
        if (!g_known) {  // natives only answer once a save is loaded
            g_known = true;
            room::g_casino = room::ownObjects();
            logLine(room::g_casino ? "[Casino] the casino files are installed" : "[Casino] the casino files are not installed: test room only");
        }
        if (now >= nextMeasure) {
            nextMeasure = now + 1000;
            ui::measureWindow();
        }
        if (g_askBuild) {
            g_askBuild = false;
            buildHere(me);
            continue;  // the frame has moved on: start again with a fresh position
        }
        if (g_askGo) {
            g_askGo = false;
            leaveTable();
            goToRoom(me);
            continue;
        }
        const Vector3 at = ENTITY::GET_ENTITY_COORDS(me, FALSE);
        if (watchDoors(me, at)) continue;
        if (keepLight()) continue;
        if (keepRoom(at)) continue;
        if (!playing()) live::standUp(me, g_built && !roomGone());
        watchTables(me, at, dt);
        room::watchSitters(now);
        live::moveArms(dt);
        if (!g_kerosene && (g_playingAt >= 0 || now < g_holdInputUntil)) blockGameInput(VH_BLOCK_KEYBOARD | VH_BLOCK_PAD_NAV | VH_BLOCK_MOUSE);
    }
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        scriptRegister(module, scriptMain);
        for (int i = 0; i < 3; ++i) scriptRegisterAdditionalThread(module, helperMain);
        keyboardHandlerRegister(onKey);
        unloadHandlerRegister(module, onUnload);
    } else if (reason == DLL_PROCESS_DETACH) {
        keyboardHandlerUnregister(onKey);
        scriptUnregister(module);
    }
    return TRUE;
}
