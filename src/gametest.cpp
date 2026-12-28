// Plays the whole mod without the game: a stand-in world, ViceHook and Kerosene, all in one program with the mod's own
// code. It builds the room, plays at every table, takes the room away, and saves pictures of the screens. It shows what
// the mod asks for; how the real props look and behave only the game can tell.
#define VICEHOOK_BUILDING  // the ViceHook functions are the ones below
#define CASINO_TEST
#include "plugin.cpp"

#include <objidl.h>
#include <algorithm>
#include <map>
#include <set>
namespace Gdiplus { using std::max; using std::min; }
#include <gdiplus.h>

static int g_failed, g_run;
static void check(bool ok, const char* what) {
    ++g_run;
    if (!ok) ++g_failed;
    printf("%s %s\n", ok ? "pass" : "FAIL", what);
}

// ---------- The world ----------
struct Thing { uint64_t key; Vector3 pos; float heading = 0; bool frozen = false, person = false; std::string owner; bool tough = false, posed = false, hidden = false; Vector3 rot; bool car = false, sitting = false, locked = false; };
static std::map<uint64_t, Thing> g_world;
static uint64_t g_nextId = 100;
static Vector3 g_me;
static float g_myHeading;
static int g_myHealth = 100;
static bool g_iAmFrozen, g_inCar, g_meExists = true, g_noDimensions, g_sizesAfterSpawn, g_refuseSpawns, g_groundLoaded = true;
static float g_slope;
static int64_t g_cash = 5000;
static bool g_refuseMoney;
static uint64_t g_clock = 1000;
uint64_t testClock() { return g_clock; }
static std::vector<std::string> g_notices;
static bool g_blocked;
static bool g_slowDelete, g_deaf1, g_deaf2;  // props: gone a moment later; the first native does nothing; the second neither
static std::map<uint64_t, uint64_t> g_goneAt;
static int g_markers, g_markersMade;
static std::set<uint64_t> g_loadedModels;

struct Draw { int kind; float a, b, c, d, w; uint32_t colour; std::string text; int align; std::vector<float> xy; };
static std::vector<Draw> g_drawn, g_frame;

static bool g_installed, g_denMissing, g_degrees;
static float ground(float x, float) { return 12.0f + g_slope * x; }
// What is solid in the hall, straight from the program that makes its collision.
static constexpr float kSolid[][6] = {
#include "hall_solid.inc"
};
static bool denFloor(float wx, float wy) {
    float x, y;
    room::turn(-room::kInsideHeading, wx - room::kInsideX, wy - room::kInsideY, &x, &y);
    return std::fabs(x) < 15 && std::fabs(y) < 11;
}
static bool freeSpace(Vector3 w, float round) {  // room for somebody this wide, from the knees to the head
    float x, y;
    room::turn(-room::kInsideHeading, w.x - room::kInsideX, w.y - room::kInsideY, &x, &y);
    for (const auto& b : kSolid)
        if (x > b[0] - round && x < b[3] + round && y > b[1] - round && y < b[4] + round && b[2] < 1.7f && b[5] > 0.4f) return false;
    return denFloor(w.x, w.y);
}
static bool below(Vector3 v, float* z) {
    if (g_installed && v.x > -400 && v.x < 100 && v.y > 2900 && v.y < 3300) {  // around the Vice City Casino
        if (v.z > 400 && denFloor(v.x, v.y) && !g_denMissing) { *z = 400; return true; }
        *z = 1.94f;
        return true;
    }
    if (v.z <= ground(v.x, v.y)) return false;
    *z = ground(v.x, v.y);
    return true;
}
// Odd sizes and origins on purpose: a wall whose origin is at its end, a table turned the other way.
static bool dimensions(uint64_t key, float* lo, float* hi) {
    struct D { int model; float v[6]; };
    static const D all[] = {{room::WALL, {0, -0.1f, 0, 2.5f, 0.1f, 2.6f}}, {room::CARD_TABLE, {-0.5f, -0.9f, 0, 0.5f, 0.9f, 0.76f}},
                            {room::WHEEL_TABLE, {-1.2f, -0.55f, 0, 1.2f, 0.55f, 0.74f}}, {room::STOOL, {-0.2f, -0.2f, 0, 0.2f, 0.2f, 0.7f}},
                            {room::CARDS, {-0.05f, -0.03f, -0.01f, 0.05f, 0.03f, 0.01f}}, {room::CABINET, {-0.3f, -0.25f, 0, 0.3f, 0.25f, 0.6f}},
                            {room::SCREEN, {-0.4f, -0.1f, -0.3f, 0.4f, 0.1f, 0.3f}},
                            {room::CHAIR, {-0.25f, -0.28f, 0, 0.25f, 0.28f, 0.95f}}, {room::CARD, {-0.038f, -0.0635f, 0, 0.038f, 0.0635f, 0.001f}}, {room::CHIP, {-0.0215f, -0.0215f, 0, 0.0215f, 0.0215f, 0.004f}}};
    for (const D& d : all)
        if (room::kKeys[d.model] == key) {
            for (int i = 0; i < 3; ++i) lo[i] = d.v[i], hi[i] = d.v[i + 3];
            return true;
        }
    return false;
}

// ---------- ViceHook ----------
static void* g_mainFiber;
struct Script { void (*main)(); void* fiber; uint64_t wakeAt; };
static std::vector<Script> g_scripts;
static size_t g_running;
static KeyboardHandler g_keys;
static void (*g_unload)();
static std::vector<VhMenuItem> g_viceRows;

VH_API void scriptRegister(HMODULE, void (*main)()) { g_scripts.push_back({main, nullptr, 0}); }
VH_API void scriptRegisterAdditionalThread(HMODULE m, void (*main)()) { scriptRegister(m, main); }
VH_API void scriptUnregister(HMODULE) {}
VH_API void scriptWait(DWORD ms) { g_scripts[g_running].wakeAt = g_clock + ms; SwitchToFiber(g_mainFiber); }
static uint32_t g_cycle;
static std::map<uint32_t, float> g_vars;
VH_API BOOL timecycleVarSet(uint32_t v, float x) { g_vars[v] = x; return TRUE; }
VH_API void timecycleVarClear(uint32_t v) { g_vars.erase(v); }
static bool g_noCycle, g_noBones;
static int g_cyclesCleared;
VH_API BOOL timecycleSet(uint32_t m, float) { scriptWait(16); if (g_noCycle) return FALSE; g_cycle = m; return TRUE; }
VH_API void timecycleClear() { g_cycle = 0; ++g_cyclesCleared; }
// A person with a back, a shoulder and an elbow. What is set shows in the next frame, as in the game.
struct Bones { float set[4], now[4]; };
static std::map<uint64_t, Bones> g_bones;
VH_API BOOL pedBoneRotationSet(Ped p, int tag, float, float y, float z) {
    if (g_noBones) return FALSE;
    Bones& b = g_bones[p.a];
    if (tag == live::kBack) b.set[0] = z;
    else if (tag == live::kUpperArm) b.set[1] = y, b.set[2] = z;
    else if (tag == live::kForearm) b.set[3] = z;
    return TRUE;
}
VH_API void pedBoneRotationClear(Ped p, int tag) { if (g_bones.count(p.a)) { Bones& b = g_bones[p.a]; if (tag == live::kBack) b.set[0] = 0; else if (tag == live::kUpperArm) b.set[1] = b.set[2] = 0; else b.set[3] = 0; } }
static Vector3 handOf(uint64_t who, Vector3 pos, float heading) {
    const Bones b = g_bones.count(who) ? g_bones[who] : Bones{};
    const float r = room::kPi / 180;
    // the forearm, bent forward by 60 degrees; both parts hang from the shoulder; then the back bends
    const float bend = (60 - b.now[3]) * r;
    float x = 0, y = 0.27f * std::sin(bend), z = -0.29f - 0.27f * std::cos(bend);
    const float swing = b.now[2] * r, side = b.now[1] * r;
    float y2 = y * std::cos(swing) - z * std::sin(swing), z2 = y * std::sin(swing) + z * std::cos(swing);
    float x2 = x * std::cos(side) + z2 * std::sin(side);
    z2 = z2 * std::cos(side) - x * std::sin(side);
    x = x2 + 0.18f, y = y2, z = z2 + 0.45f;
    const float lean = -b.now[0] * r;
    y2 = y * std::cos(lean) - z * std::sin(lean);
    z = y * std::sin(lean) + z * std::cos(lean);
    float wx, wy;
    room::turn(heading, x, y2, &wx, &wy);
    return room::vec(pos.x + wx, pos.y + wy, pos.z + z);
}
VH_API void keyboardHandlerRegister(KeyboardHandler h) { g_keys = h; }
VH_API void keyboardHandlerUnregister(KeyboardHandler) { g_keys = nullptr; }
VH_API void unloadHandlerRegister(HMODULE, void (*h)()) { g_unload = h; }
VH_API void blockGameInput(uint32_t) { g_blocked = true; }
VH_API void showNotification(const char* s) { g_notices.push_back(s); }
VH_API void logLine(const char*) {}
VH_API int menuPageAdd(HMODULE, const char*) { return 1; }
VH_API int menuItemAdd(int, const VhMenuItem* i) { g_viceRows.push_back(*i); return static_cast<int>(g_viceRows.size()); }
VH_API BOOL menuItemSet(int, int, int) { return TRUE; }
VH_API int mapMarkerAdd(Vector3, uint32_t) { ++g_markersMade; return ++g_markers; }
VH_API BOOL mapMarkerRemove(int) { --g_markers; return TRUE; }
VH_API BOOL mapMarkerColour(int, uint32_t) { return TRUE; }
VH_API int64_t moneyGet(int) { return g_cash; }
VH_API BOOL moneyAdd(int, int64_t n) { if (g_refuseMoney || g_cash + n < 0 || n == 0) return FALSE; g_cash += n; return TRUE; }
VH_API BOOL entityOwnerSet(Entity e, const char* o) { g_world.at(e.a).owner = o; return TRUE; }
VH_API int entitiesOwnedBy(const char* o, Entity* out, int cap) {
    int n = 0;
    for (auto& t : g_world) if (t.second.owner == o) { if (n < cap) { out[n].a = t.first; out[n].b = 1; } ++n; }
    return n;
}
VH_API int entityOwnerGet(Entity e, char* out, int cap) {
    const auto it = g_world.find(e.a);
    snprintf(out, static_cast<size_t>(cap), "%s", it == g_world.end() ? "" : it->second.owner.c_str());
    return static_cast<int>(strlen(out));
}
static BOOL spawn(uint64_t key, Vector3 pos, float h, bool person, Entity* out) {
    scriptWait(30);
    if (g_refuseSpawns) return FALSE;
    g_loadedModels.insert(key);
    if (!person) pos.x += 0.4f, pos.z -= 0.7f;  // loose for a few frames, it has moved already
    g_world[++g_nextId] = Thing{key, pos, h, false, person, ""};
    out->a = g_nextId;
    out->b = 1;
    return TRUE;
}
VH_API BOOL spawnObject(uint64_t key, Vector3 pos, Object* out) { return spawn(key, pos, 0, false, out); }
VH_API BOOL spawnPed(uint64_t key, Vector3 pos, float h, Ped* out) { return spawn(key, pos, h, true, out); }
VH_API BOOL spawnVehicle(uint64_t key, Vector3 pos, float h, Vehicle* out) { if (!spawn(key, pos, h, true, out)) return FALSE; Thing& t = g_world.at(out->a); t.person = false; t.car = true; t.pos.z -= 0.4f; return TRUE; }
VH_API void drawRect(float x, float y, float w, float h, uint32_t c) { g_drawn.push_back({0, x, y, w, h, 0, c, "", 0, {}}); }
VH_API void drawText(const char* s, float x, float y, float size, uint32_t c, int al) { g_drawn.push_back({1, x, y, size, 0, 0, c, s, al, {}}); }
VH_API void drawLine(float a, float b, float c, float d, float w, uint32_t col) { g_drawn.push_back({2, a, b, c, d, w, col, "", 0, {}}); }
VH_API void drawPoly(const float* xy, int n, uint32_t c) { g_drawn.push_back({3, 0, 0, 0, 0, 0, c, "", 0, std::vector<float>(xy, xy + n * 2)}); }
VH_API float getTextWidth(const char* s, float size) { return static_cast<float>(strlen(s)) * size * 0.5f / ui::g_aspect; }

constexpr uint64_t n_TASK_START_SCENARIO_AT_POSITION = 0xCB50C32EB2E09E03, n_TASK_START_SCENARIO_IN_PLACE_HASH = 0xEDD6EAB0ADB4ABC9, n_PED_HAS_USE_SCENARIO_TASK = 0x37863328D6A1C331, n_CREATE_CAMERA_WITH_PARAMS = 0xD81D29F467466460, n_SET_CAM_ACTIVE = 0x9EC7FF3778D6A435, n_RENDER_SCRIPT_CAMS = 0x1B6BD1B0CCD7EE98, n_DESTROY_CAM = 0x2802AEBAB1981F49, n_GET_PED_BONE_COORDS = 0xBF1794B1E83F8039, n_GET_SCREEN_COORD_FROM_WORLD_COORD = 0x3374F13934AF2850;
constexpr uint64_t n_IS_ENTITY_A_PED = 0xD225B15A307E896E, n_DELETE_PED = 0x066C9A3A33F10EBF;
constexpr uint64_t n_IS_ENTITY_A_VEHICLE = 0xA03313B33C26950B, n_IS_PED_IN_VEHICLE = 0xD86446245C11B5F8, n_DELETE_VEHICLE = 0x73B58F071DF56F62, n_SET_VEHICLE_DOORS_LOCKED = 0xF8A2AA2669087595;
constexpr uint64_t n_IS_MODEL_VALID = 0xF848F103C6D37271, n_GET_ENTITY_ROTATION = 0x3CD34B701F635079, n_SET_ENTITY_VISIBLE = 0x37B27ED0E86B4B03;

static bool g_noCamera, g_poseTurns, g_carFalls, g_inShowCar, g_badBones, g_seatStuck;
struct Cam { Vector3 pos, rot; float fov; bool active; };
static std::map<int, Cam> g_cams;
static int g_nextCam;
static bool g_ownCamera, g_sitting, g_chairBlocked, g_noScenario;
static Vector3 g_seat;
static uint64_t g_seatedAt;
static int g_dealersPosed;
constexpr uint64_t vhClearTasks = 0xE9500D321E10C3ED;
constexpr uint64_t vhPlayerPedId = 0x6471F11FF69D8A77, vhGetHealth = 0x158C3F087DC97878;
static uint64_t g_id, g_cells[32], g_answer[16];
static int g_cell;
static std::set<uint64_t> g_unknownNatives;
VH_API void nativeInit(uint64_t id) { g_id = id; g_cell = 0; memset(g_cells, 0, sizeof g_cells); }
VH_API void nativePush64(uint64_t v) { g_cells[g_cell++] = v; }
template <class T> static T arg(int i) { T t; memcpy(&t, &g_cells[i], sizeof t); return t; }
template <class T> static void give(T v) { memcpy(g_answer, &v, sizeof v); }
VH_API uint64_t* nativeCall() {
    memset(g_answer, 0, sizeof g_answer);
    const Entity e = arg<Entity>(0);
    const bool isMe = e.a == 7;
    const auto it = g_world.find(e.a);
    switch (g_id) {
        case 0x6C660BB25792A0F9: if (isMe) give(g_me); else if (it != g_world.end()) give(it->second.pos); break;
        case 0x91D0AAF83DCF226A: give(isMe || it == g_world.end() ? g_myHeading : it->second.heading); break;
        case 0xF9F5FD94F97BC258: if (isMe) g_me = arg<Vector3>(2); break;
        case 0xBA3B9AE430D463F9: if (isMe) g_myHeading = arg<float>(2); else if (it != g_world.end()) it->second.heading = arg<float>(2); break;
        case 0x294E68AB82610485: if (isMe) g_iAmFrozen = g_cells[2] != 0; else if (it != g_world.end()) it->second.frozen = g_cells[2] != 0; break;
        case 0xD1F0E9882BD42914: give<int>(isMe || it != g_world.end()); break;
        case 0x42E65B68B32C7387: { Entity* p = reinterpret_cast<Entity*>(g_cells[0]); if (reinterpret_cast<uintptr_t>(p) % 16) printf("unaligned\n"), ++g_failed; const auto t = g_world.find(p->a);
            if (t == g_world.end() || t->second.person || (!g_slowDelete && !g_deaf1)) g_world.erase(p->a);
            else if (!g_deaf1) g_goneAt[p->a] = g_clock + 100;
            *p = {}; break; }
        case 0x78DD3D9C6CE6EBD9: { Entity* p = reinterpret_cast<Entity*>(g_cells[0]); if (reinterpret_cast<uintptr_t>(p) % 16) printf("unaligned\n"), ++g_failed; if (!g_deaf2) g_world.erase(p->a); *p = {}; break; }
        case 0x3BD903475A3C78C9: if (it != g_world.end()) it->second.tough = g_cells[2] != 0; break;
        case 0xA95AB1D54ED7C88F: case 0x16F545DA2066C11A: break;
        case vhClearTasks: if (isMe) g_sitting = false; break;
        case n_TASK_START_SCENARIO_AT_POSITION: if (isMe && !g_noScenario) { g_sitting = true; g_seat = arg<Vector3>(3); const bool jump = g_cells[8] != 0; g_myHeading = arg<float>(5); if (jump) g_me = g_seat; g_seatedAt = jump ? g_clock : g_chairBlocked ? ~0ull : g_clock + 2000; } else if (it != g_world.end()) { it->second.posed = it->second.sitting = true; it->second.pos = arg<Vector3>(3); it->second.pos.z += 1; it->second.heading = arg<float>(5); } break;
        case n_TASK_START_SCENARIO_IN_PLACE_HASH: ++g_dealersPosed; if (it != g_world.end()) { it->second.posed = true; if (g_poseTurns) it->second.heading += 0.4f; } break;
        case n_IS_ENTITY_A_PED: give<int>(it != g_world.end() && it->second.person); break;
        case n_DELETE_PED: { Entity* p = reinterpret_cast<Entity*>(g_cells[0]); const auto t = g_world.find(p->a); if (t != g_world.end() && !t->second.person) printf("DELETE_PED on a prop\n"), ++g_failed; g_world.erase(p->a); *p = {}; break; }
        case n_PED_HAS_USE_SCENARIO_TASK: give<int>(isMe ? g_sitting : it != g_world.end() && it->second.posed); break;
        case n_CREATE_CAMERA_WITH_PARAMS: if (g_noCamera) break; g_cams[++g_nextCam] = Cam{arg<Vector3>(1), arg<Vector3>(3), arg<float>(5), false}; give<int>(g_nextCam); break;
        case n_SET_CAM_ACTIVE: g_cams.at(static_cast<int>(g_cells[0])).active = g_cells[1] != 0; break;
        case n_RENDER_SCRIPT_CAMS: g_ownCamera = g_cells[0] != 0; break;
        case n_DESTROY_CAM: g_cams.erase(static_cast<int>(g_cells[0])); break;
        case n_IS_PED_IN_VEHICLE: give<int>(isMe && g_inShowCar); break;
        case n_IS_ENTITY_A_VEHICLE: give<int>(it != g_world.end() && it->second.car); break;
        case n_SET_VEHICLE_DOORS_LOCKED: if (it != g_world.end()) it->second.locked = true; break;
        case n_DELETE_VEHICLE: { Entity* p = reinterpret_cast<Entity*>(g_cells[0]); const auto t = g_world.find(p->a); if (t != g_world.end() && !t->second.car) printf("DELETE_VEHICLE on something else\n"), ++g_failed; if (!g_deaf2) g_world.erase(p->a); *p = {}; break; }
        case n_GET_PED_BONE_COORDS: if (g_badBones) { give(room::vec(NAN, NAN, NAN)); break; } if (const int tag = static_cast<int>(g_cells[2]); tag == room::boneTag("SKEL_L_THIGH") || tag == room::boneTag("SKEL_R_THIGH")) {
                // Hips sit beside the place that was asked for, lower or higher, and look aside: as seen in the game
                const bool sits = isMe ? g_sitting : it != g_world.end() && it->second.sitting;
                const Vector3 base = isMe ? (sits ? g_seat : g_me) : it != g_world.end() ? it->second.pos : room::vec(0, 0, 0);
                const float asked = isMe ? g_myHeading : it != g_world.end() ? it->second.heading : 0, h = asked - 0.7f;
                float x, y, sx, sy;
                room::turn(asked, 0.08f, -0.12f, &x, &y);
                room::turn(h, tag == room::boneTag("SKEL_L_THIGH") ? -0.09f : 0.09f, 0, &sx, &sy);
                give(room::vec(base.x + x + sx, base.y + y + sy, (g_seatStuck ? 400.2f : isMe ? base.z : base.z - 1) + 0.03f));
                break;
            }
            give(isMe ? handOf(7, room::vec(g_me.x, g_me.y, g_me.z - (g_sitting ? 0.88f : 0)), g_myHeading) : it != g_world.end() ? handOf(e.a, it->second.pos, it->second.heading) : room::vec(0, 0, 0)); break;
        case n_GET_SCREEN_COORD_FROM_WORLD_COORD: {
            const Vector3 v = arg<Vector3>(0);
            if (g_cells[2] % 16 || g_cells[3] % 16) printf("unaligned\n"), ++g_failed;
            for (auto& c : g_cams)
                if (c.second.active) {
                    const Cam& k = c.second;
                    float x, y;
                    room::turn(-k.rot.z, v.x - k.pos.x, v.y - k.pos.y, &x, &y);
                    const float z = v.z - k.pos.z, cp = std::cos(k.rot.x), sp = std::sin(k.rot.x), ahead = y * cp + z * sp, up = z * cp - y * sp;
                    if (ahead < 0.05f) break;
                    const float f = 0.5f / std::tan(k.fov * room::kPi / 360);
                    *reinterpret_cast<float*>(g_cells[2]) = 0.5f + x / ahead * f / ui::g_aspect;
                    *reinterpret_cast<float*>(g_cells[3]) = 0.5f - up / ahead * f;
                    give<int>(1);
                    break;
                }
            break;
        }
        case 0xEC63BA54940423B9: give<int>(g_groundLoaded); break;
        case 0x9CE61954D5D63565: {
            const Vector3 v = arg<Vector3>(0);
            float* z = reinterpret_cast<float*>(g_cells[2]);
            if (g_cells[2] % 16 || g_cells[3] % 16) printf("unaligned\n"), ++g_failed;
            if (g_groundLoaded && below(v, z)) give<int>(1);
            break;
        }
        case 0x2FAB58182347222A: if (!g_noDimensions && (!g_sizesAfterSpawn || g_loadedModels.count(g_cells[0]))) dimensions(g_cells[0], reinterpret_cast<float*>(g_cells[1]), reinterpret_cast<float*>(g_cells[2])); break;
        case 0x53E25C7ADC65CCAE: if (it != g_world.end()) it->second.pos = arg<Vector3>(2); break;
        case 0x0121BBE16337CEB2: { const Vector3 v = arg<Vector3>(2); if (!g_installed && (v.x != 0 || v.y != 0 || v.z != 0)) printf("tilted\n"), ++g_failed; if (it != g_world.end()) { const float u = g_degrees ? room::kPi / 180 : 1; it->second.rot = room::vec(v.x * u, v.y * u, v.z * u); it->second.heading = v.z * u; } break; }
        case n_IS_MODEL_VALID: give<int>(g_installed); break;
        case n_SET_ENTITY_VISIBLE: if (it != g_world.end()) it->second.hidden = g_cells[2] == 0; break;
        case n_GET_ENTITY_ROTATION: { const float h = std::remainder(it == g_world.end() ? 0 : it->second.heading, 2 * room::kPi); give(room::vec(0, 0, g_degrees ? (h < 0 ? 360 + h * 180 / room::kPi : h * 180 / room::kPi) : h)); break; }
        case 0xE2DA35F466854298: give<int>(g_inCar); break;
        case 0x9268240B607556B2: case 0x9D5FCC36F5C8DF0E: break;
        default:
            if (g_id == vhPlayerPedId) { if (g_meExists) { Entity m; m.a = 7; m.b = 1; give(m); } }
            else if (g_id == vhGetHealth) give(g_myHealth);
            else g_unknownNatives.insert(g_id);
    }
    return g_answer;
}

// ---------- Kerosene ----------
struct Row { std::string label; int value, saved; KeroToggleFn change; KeroActionFn act; KeroTextFn show; };
static std::vector<Row> g_rows{{}};
static KeroTickFn g_tick;
static KeroHotkeyFn g_hotkey;
static KeroEventFn g_off;
static std::string g_folder;
static uint32_t g_state, g_captured, g_padDown;
static std::set<uint32_t> g_keysDown;
static KeroItem addRow(const char* l, int v, KeroToggleFn c, KeroActionFn a, KeroTextFn s) { g_rows.push_back({l, v, 0, c, a, s}); return static_cast<KeroItem>(g_rows.size() - 1); }
static KeroseneApiV1 fakeKerosene() {
    KeroseneApiV1 k{};
    k.size = sizeof k; k.abi_major = 1; k.abi_minor = 3;
    k.menu_create = [](void*, const char*) -> KeroMenu { return 1; };
    k.add_toggle = [](void*, KeroMenu, const char* l, const char*, int32_t v, KeroToggleFn f, void*) { return addRow(l, v, f, nullptr, nullptr); };
    k.add_action = [](void*, KeroMenu, const char* l, const char*, KeroActionFn f, void*) { return addRow(l, 0, nullptr, f, nullptr); };
    k.add_info = [](void*, KeroMenu, const char* l, const char*, KeroTextFn f, void*) { return addRow(l, 0, nullptr, nullptr, f); };
    k.add_list = [](void*, KeroMenu, const char* l, const char*, const char* const*, uint32_t, int32_t v, KeroIntFn f, void*) { return addRow(l, v, f, nullptr, nullptr); };
    k.add_float = [](void*, KeroMenu, const char* l, const char*, float, float, float, float, const char*, KeroFloatFn, void*) { return addRow(l, 0, nullptr, nullptr, nullptr); };
    k.add_header = [](void*, KeroMenu, const char* l) { return addRow(l, 0, nullptr, nullptr, nullptr); };
    k.item_set_saved = [](void*, KeroItem i, int32_t s) -> int32_t { g_rows.at(i).saved = s; return 0; };
    k.item_set_toggle = [](void*, KeroItem i, int32_t v) -> int32_t { g_rows.at(i).value = v; return 0; };
    k.get_data_dir = [](void*, char* out, uint32_t n) -> int32_t { snprintf(out, n, "%s", g_folder.c_str()); return KEROSENE_OK; };
    k.register_tick = [](void*, KeroTickFn f, void*) -> int32_t { g_tick = f; return 0; };
    k.subscribe = [](void*, uint32_t, KeroEventFn f, void*) -> int32_t { g_off = f; return 1; };
    k.get_state = [](void*) { return g_state; };
    k.register_hotkey = [](void*, const KeroHotkeyDescV1* d) -> KeroHotkey { g_hotkey = d->callback; return 1; };
    k.add_hotkey_row = [](void*, KeroMenu, KeroHotkey) { return addRow("Play at a table", 0, nullptr, nullptr, nullptr); };
    k.hotkey_get_info = [](void*, KeroHotkey, KeroHotkeyInfoV1* i) -> int32_t { snprintf(i->key_text, 32, "U"); snprintf(i->pad_text, 48, "RB + A"); return KEROSENE_OK; };
    k.input_capture = [](void*, uint32_t w) { g_captured = w; return w; };
    k.key_state = [](void*, uint32_t vk) -> uint32_t { return g_keysDown.count(vk) ? KEROSENE_INPUT_DOWN | KEROSENE_INPUT_PRESSED : 0u; };
    k.pad_state = [](void*, KeroPadStateV1* p) -> int32_t { p->connected = 1; p->pressed = g_padDown; p->in_use = g_padDown != 0; return KEROSENE_OK; };
    return k;
}
static KeroseneApiV1 g_api;

static void frames(int n = 1) {
    for (int i = 0; i < n; ++i) {
        g_clock += 16;
        for (auto g = g_goneAt.begin(); g != g_goneAt.end();)
            if (g_clock >= g->second) { g_world.erase(g->first); g = g_goneAt.erase(g); } else ++g;
        g_captured = 0;
        if (g_sitting && g_clock >= g_seatedAt) g_me = room::vec(g_seat.x, g_seat.y, g_seat.z + 1);
        g_blocked = false;
        if (g_kerosene && g_tick) g_tick(nullptr, 0.016);
        g_drawn.clear();
        if (g_carFalls) for (auto& t : g_world) if (t.second.car && !t.second.frozen) t.second.pos.z -= 0.2f;
        for (auto& b : g_bones) std::copy(b.second.set, b.second.set + 4, b.second.now);
        for (g_running = 0; g_running < g_scripts.size(); ++g_running)
            if (g_clock >= g_scripts[g_running].wakeAt) SwitchToFiber(g_scripts[g_running].fiber);
        g_frame = g_drawn;
        g_keysDown.clear();
        g_padDown = 0;
    }
}
static void key(uint32_t vk) { g_keysDown.insert(vk); frames(2); }
static void pad(uint32_t b) { g_padDown = b; frames(2); }
static void use(const char* label, int v = 1) {
    for (Row& r : g_rows)
        if (r.label == label) {
            if (r.act) r.act(nullptr);
            else { r.value = v; r.change(nullptr, v); }
            return;
        }
    check(false, label);
}
static int rowValue(const char* label) { for (Row& r : g_rows) if (r.label == label) return r.value; return -1; }
static bool noticed(const char* part) {
    for (const std::string& n : g_notices) if (n.find(part) != std::string::npos) { g_notices.clear(); return true; }
    return false;
}
static bool shows(const char* part) { for (const Draw& d : g_frame) if (d.text.find(part) != std::string::npos) return true; return false; }
static void standAt(int station) {
    const Vector3 p = room::toWorld(g_spot, g_playX[station], g_playY[station]);
    g_me = room::vec(p.x, p.y, g_spot.z + 1);
    frames(2);
}
static void sit(int station) { standAt(station); g_hotkey(nullptr, 1, KEROSENE_HOTKEY_DOWN); frames(20); }

static void picture(const char* name) {
    using namespace Gdiplus;
    constexpr int W = 1280, H = 720;
    Bitmap bmp(W, H, PixelFormat32bppARGB);
    Graphics g(&bmp);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAlias);
    g.Clear(Color(255, 92, 120, 130));
    const auto colour = [](uint32_t c) { return Color(static_cast<BYTE>(c), static_cast<BYTE>(c >> 24), static_cast<BYTE>(c >> 16), static_cast<BYTE>(c >> 8)); };
    FontFamily family(L"Segoe UI Semibold");
    if (::g_live.open()) {
        const auto shape = [&](std::vector<Vector3> v, Color col) {
            std::vector<PointF> p;
            alignas(16) float x[4], y[4];
            for (const Vector3& q : v) if (GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD(q, reinterpret_cast<Any>(x), reinterpret_cast<Any>(y))) p.push_back(PointF(x[0] * W, y[0] * H));
            SolidBrush b(col);
            if (p.size() > 2) g.FillPolygon(&b, p.data(), static_cast<INT>(p.size()));
        };
        const live::Live& t = ::g_live;
        shape({t.at(-0.9f, 0.5f, 0), t.at(0.9f, 0.5f, 0), t.at(0.9f, -0.5f, 0), t.at(-0.9f, -0.5f, 0)}, Color(255, 30, 92, 66));
        for (const room::Made& m : room::g_made) {
            if (m.role != room::CHIP_PIECE && m.role != room::CARD_PIECE) continue;
            const Vector3 p = g_world.at(m.e.a).pos;
            const float w = m.role == room::CHIP_PIECE ? 0.0215f : 0.038f, l = m.role == room::CHIP_PIECE ? 0.0215f : 0.0635f;
            std::vector<Vector3> v;
            for (int i = 0; i < 12; ++i) {
                const float an = 6.2832f * static_cast<float>(i) / 12;
                float dx, dy;
                room::turn(room::g_spots[3].heading, w * std::cos(an), l * std::sin(an), &dx, &dy);
                v.push_back(room::vec(p.x + dx, p.y + dy, p.z));
            }
            shape(v, m.role == room::CHIP_PIECE ? Color(255, 225, 225, 230) : Color(255, 150, 60, 60));
        }
    }
    for (const Draw& d : g_frame) {
        SolidBrush brush(colour(d.colour));
        if (d.kind == 0) g.FillRectangle(&brush, d.a * W, d.b * H, d.c * W, d.d * H);
        else if (d.kind == 2) { Pen pen(colour(d.colour), std::max(1.0f, d.w * H)); g.DrawLine(&pen, d.a * W, d.b * H, d.c * W, d.d * H); }
        else if (d.kind == 3) {
            std::vector<PointF> p;
            for (size_t i = 0; i < d.xy.size(); i += 2) p.push_back(PointF(d.xy[i] * W, d.xy[i + 1] * H));
            g.FillPolygon(&brush, p.data(), static_cast<INT>(p.size()));
        } else {
            wchar_t w[256];
            MultiByteToWideChar(CP_UTF8, 0, d.text.c_str(), -1, w, 256);
            StringFormat f(StringFormat::GenericTypographic());
            f.SetAlignment(d.align == 1 ? StringAlignmentCenter : d.align == 2 ? StringAlignmentFar : StringAlignmentNear);
            f.SetFormatFlags(f.GetFormatFlags() | StringFormatFlagsNoWrap | StringFormatFlagsNoClip);
            Font font(&family, d.c * H * 0.75f, FontStyleRegular, UnitPixel);  // 0.75: the size counts the whole line
            g.DrawString(w, -1, &font, PointF(d.a * W, d.b * H), &f, &brush);
        }
    }
    CLSID png;
    CLSIDFromString(L"{557CF406-1A04-11D3-9A73-0000F81EF32E}", &png);
    wchar_t path[128];
    swprintf_s(path, L"build\\pictures\\%hs%hs.png", g_degrees ? "degrees-" : "", name);
    bmp.Save(path, &png, nullptr);
}

// ---------- The tests ----------
static void layout(const char* what) {
    // Is there a wall everywhere it should be, and none in the door? Seen from above, in the room's own metres.
    struct Shape { float x, y, h, lo[4], hi[4]; bool wall, person; };
    std::vector<Shape> all;
    bool frozen = true, onGround = true;
    for (auto& t : g_world) {
        Shape s{};
        room::turn(-g_spot.heading, t.second.pos.x - g_spot.x, t.second.pos.y - g_spot.y, &s.x, &s.y);
        s.h = t.second.heading - g_spot.heading;
        s.person = t.second.person;
        s.wall = t.second.key == room::kKeys[room::WALL];
        if (!dimensions(t.second.key, s.lo, s.hi)) for (int i = 0; i < 2; ++i) s.lo[i] = -0.25f, s.hi[i] = 0.25f;
        frozen = frozen && (t.second.person || t.second.frozen);
        if (s.wall) onGround = onGround && std::fabs(t.second.pos.z - ground(t.second.pos.x, 0)) < 0.1f;
        all.push_back(s);
    }
    const auto inside = [&](const Shape& s, float x, float y, float more) {
        float lx, ly;
        room::turn(-s.h, x - s.x, y - s.y, &lx, &ly);
        return lx > s.lo[0] - more && lx < s.hi[0] + more && ly > s.lo[1] - more && ly < s.hi[1] + more;
    };
    const auto wallAt = [&](float x, float y) { for (const Shape& s : all) if (s.wall && inside(s, x, y, 0.02f)) return true; return false; };
    bool closed = true, door = true, room4me = true, in = true;
    for (float x = -5.9f; x < 5.95f; x += 0.1f) {
        closed = closed && wallAt(x, 5);
        if (std::fabs(x) > 1.35f) closed = closed && wallAt(x, -5);
        else if (std::fabs(x) < 1.0f) door = door && !wallAt(x, -5);
    }
    for (float y = -4.9f; y < 4.95f; y += 0.1f) closed = closed && wallAt(-6, y) && wallAt(6, y);
    for (int i = 0; i < room::stationCount(); ++i)
        for (const Shape& s : all) room4me = room4me && !inside(s, g_playX[i], g_playY[i], 0.2f);
    for (const Shape& s : all) in = in && std::fabs(s.x) < 7.6f && std::fabs(s.y) < 6.6f;
    printf("     %s: %d things\n", what, static_cast<int>(all.size()));
    check(closed, "the walls close the room on every side");
    check(door, "the doorway is free");
    check(room4me, "there is room to stand at every table");
    check(in && frozen && onGround, "everything is in the room, on the ground and fixed in place");
}

static void everything() {
    frames(5);
    g_me = room::vec(500, 700, ground(500, 0) + 1);
    g_myHeading = 0.7f;

    use("Casino open");
    frames(5);
    check(noticed("first pick a place") && g_world.empty() && rowValue("Casino open") == 0, "without a place, the room says so and the switch goes back");
    g_slope = 0.2f;
    g_me.z = ground(500, 0) + 1;
    use("Build room here");
    frames(5);
    check(noticed("flat") && g_world.empty(), "a slope is refused");
    g_slope = 0.02f;
    g_me.z = ground(500, 0) + 1;
    g_inCar = true;
    use("Build room here");
    frames(5);
    check(noticed("vehicle") && g_world.empty(), "not from a vehicle");
    g_inCar = false;
    use("Build room here");
    frames(500);
    check(noticed("ready") && g_built && rowValue("Casino open") == 1 && g_markers == 1, "Build room here builds it, with a marker on the map");
    layout("room");
    const size_t pieces = g_world.size();
    int people = 0;
    for (auto& t : g_world) people += t.second.person;
    check(people == 3, "a dealer at each card table and at the roulette");

    // Dealers: hit, pushed, turned
    frames(200);
    const auto dealer = [] { for (auto& t : g_world) if (t.second.person) return &t.second; return static_cast<Thing*>(nullptr); };
    const Vector3 post = dealer()->pos;
    check(dealer()->frozen && dealer()->tough, "dealers are held in place and can't be hurt");
    dealer()->pos.x += 1.5f;
    dealer()->heading += 2;
    dealer()->frozen = false;
    frames(60);
    check(std::fabs(dealer()->pos.x - post.x) < 0.01f && dealer()->frozen, "a dealer who is moved is put back");

    // Deleting, the ways the game may do it
    g_slowDelete = true;
    use("Casino open", 0);
    frames(3);
    check(!g_world.empty(), "(props that vanish a moment after deleting)");
    frames(200);
    check(g_world.empty() && room::g_going.empty(), "all gone, nothing left to do");
    g_slowDelete = false;
    g_deaf1 = true;
    use("Casino open");
    frames(500);
    use("Casino open", 0);
    frames(200);
    check(g_world.empty(), "if the first way of deleting does nothing, the second one is used");
    g_deaf2 = true;
    use("Casino open");
    frames(500);
    use("Casino open", 0);
    frames(200);
    bool deep = !g_world.empty();
    for (auto& t : g_world) deep = deep && t.second.pos.z < -100;
    check(deep && room::g_going.empty(), "if nothing works, the pieces go below the ground");
    g_deaf1 = g_deaf2 = false;
    g_world.clear();
    use("Casino open");
    frames(500);

    // Leaving and coming back, loading a save, switching it off.
    const Vector3 home = g_me;
    g_me = room::vec(2000, 700, 50);
    frames(5);
    check(g_world.empty() && rowValue("Casino open") == 1, "far away the room is gone");
    g_me = home;
    frames(500);
    check(g_world.size() == pieces, "and back when you return");
    g_world.clear();
    frames(500);
    check(g_world.size() == pieces, "after loading a save it is built again");
    use("Casino open", 0);
    frames(5);
    check(g_world.empty() && g_markers == 0, "off takes everything away, the marker too");
    use("Casino open");
    frames(20);
    use("Casino open", 0);
    frames(20);
    check(g_world.empty(), "off halfway through building leaves nothing");
    g_noDimensions = true;
    use("Casino open");
    frames(500);
    check(g_world.size() >= 30 && g_built, "without model sizes from the game it still builds");
    g_noDimensions = false;
    use("Casino open", 0);
    frames(5);
    g_sizesAfterSpawn = true;
    g_loadedModels.clear();
    use("Casino open");
    frames(600);
    check(g_world.size() == pieces, "sizes the game only knows after a first piece are still used, and that piece is gone");
    layout("sizes known late");
    g_sizesAfterSpawn = false;
    use("Casino open", 0);
    frames(5);
    g_refuseSpawns = true;
    g_notices.clear();
    use("Casino open");
    frames(2500);
    check(noticed("refuses") && rowValue("Casino open") == 0 && g_world.empty(), "if the game refuses everything, it stops after three tries");
    g_refuseSpawns = false;

    // Travelling
    g_me = room::vec(-3000, 100, 30);
    use("Go to the casino");
    frames(100);
    check(!g_iAmFrozen && distanceTo(g_me, g_spot.x, g_spot.y) < 8 && std::fabs(g_me.z - ground(g_me.x, 0) - 1) < 0.1f, "Go to room puts you at the door, on the ground, free to move");
    g_groundLoaded = false;
    g_me = room::vec(-3000, 100, 30);
    use("Go to the casino");
    frames(1200);
    check(!g_iAmFrozen && g_me.x == -3000, "if the ground never loads, you are back where you were");
    g_groundLoaded = true;
    g_me = home;
    use("Casino open");
    frames(500);

    // Slots, with play money
    g_notices.clear();
    standAt(1);
    check(shows("Play the slots") && shows("RB + A"), "at the slots the prompt shows, with key and pad");
    picture("prompt");
    const int64_t cash = g_cash;
    sit(1);
    check(g_table.open() && (g_captured & KEROSENE_CAPTURE_PAD), "the key opens the slots, and the game gets no input");
    picture("slots");
    const int64_t before = g_chips;
    key(VK_RETURN);
    check(g_table.busy() && g_chips == before, "Enter spins");
    key(VK_BACK);
    check(g_table.open(), "no leaving while it turns");
    frames(60);
    picture("slots-turning");
    frames(80);
    const int* r = g_table.reels();
    check(!g_table.busy() && g_chips == before + 100 * casino::slotsPay(r[0], r[1], r[2]) - 100, "play money changes by exactly what the reels say");
    bool exact = true;
    for (int i = 0; i < 60; ++i) {
        const int64_t had = g_chips;
        pad(KEROSENE_PAD_A);
        frames(130);
        exact = exact && g_chips == had + 100 * casino::slotsPay(r[0], r[1], r[2]) - 100;
        if (g_chips < 500) use("Refill play money");
    }
    picture("slots-pad");
    check(exact && g_cash == cash, "sixty more spins: always exact, and never your own cash");
    key(VK_BACK);
    check(!g_table.open() && (g_captured & KEROSENE_CAPTURE_KEYBOARD), "Backspace leaves, and the game doesn't get that press");
    frames(40);
    check(g_captured == 0, "then the game has its controls back");

    // Your own cash
    use("Play money", 0);
    sit(0);
    check(shows("YOUR CASH") && shows("$5,000"), "with play money off, the screen shows your cash");
    const int64_t chips = g_chips;
    key(VK_RETURN);
    frames(130);
    check(g_cash == cash + 100 * casino::slotsPay(r[0], r[1], r[2]) - 100 && g_chips == chips, "a spin is paid from and into your cash");
    g_cash = 50;
    key(VK_RETURN);
    check(!g_table.busy() && shows("Not enough money") && g_cash == 50, "no bet above what you have");
    g_cash = 5000;
    g_refuseMoney = true;
    for (int i = 0; i < 20; ++i) { key(VK_RETURN); frames(130); if (shows("refused")) break; }
    check(shows("refused") && g_cash == 5000, "if the game refuses the payment, the screen says so");
    g_refuseMoney = false;
    key(VK_RETURN);
    g_myHealth = 60;
    frames(2);
    check(!g_table.open(), "getting hurt closes the table at once");
    check(g_cash == 5000 + 100 * casino::slotsPay(r[0], r[1], r[2]) - 100, "and the spin that was running counts");
    use("Play money", 1);
    g_cash = 5000;

    // Another save is loaded in the middle of a spin: its cash is not ours to touch.
    g_playMoney = false;
    sit(0);
    key(VK_RETURN);
    check(g_table.busy(), "a spin with your own cash is running");
    g_meExists = false;
    g_cash = 777;
    frames(200);
    g_meExists = true;
    frames(5);
    check(g_cash == 777 && !g_table.open(), "loading a save during a spin leaves that save's cash alone");
    sit(0);
    key(VK_RETURN);
    g_world.clear();
    g_myHealth -= 5;  // the loaded save's health
    g_cash = 888;
    frames(200);
    check(g_cash == 888 && !g_table.open(), "also when only the room is gone and the health is another");
    frames(600);
    check(g_world.size() == pieces && g_markers == 1, "and the room and its marker come back");
    g_world.erase(room::g_made.front().e.a);
    sit(0);
    check(g_table.open(), "one deleted piece doesn't close the tables");
    key(VK_BACK);
    const int made = g_markersMade;
    g_me = room::vec(2000, 700, 50);
    frames(5);
    check(g_markersMade > made && g_markers == 1, "a save that starts far away gets its marker again");
    g_me = home;
    frames(500);
    use("Build room here");
    frames(3);
    use("Casino open", 0);
    frames(500);
    check(g_world.empty() && !g_roomWanted, "switched off right after Build room here, it stays off");
    use("Casino open");
    frames(500);
    g_playMoney = true;
    g_cash = 5000;
    // An old handle now belongs to something else
    const uint64_t taken = room::g_made.back().e.a;
    g_world.at(taken).owner = "someone.else";
    use("Casino open", 0);
    frames(5);
    check(g_world.size() == 1 && g_world.count(taken), "something that isn't ours is never deleted");
    g_world.clear();
    use("Casino open");
    frames(500);

    // Bet limits
    use("Smallest bet", 3);
    use("Largest bet", 4);
    sit(2);
    for (int i = 0; i < 5; ++i) key(VK_UP);
    const int64_t top = g_table.bet();
    for (int i = 0; i < 9; ++i) key(VK_DOWN);
    check(top == 200 && g_table.bet() == 100, "the bet stays between the limits");
    key(VK_BACK);
    use("Smallest bet", 5);
    use("Largest bet", 0);
    sit(2);
    key(VK_UP);
    check(g_table.bet() == 500, "limits the wrong way round: the smallest bet counts");
    key(VK_BACK);
    use("Smallest bet", 0);
    use("Largest bet", 6);

    // Blackjack on the screen
    const auto c = [](int rank, int suit) { return casino::Card{rank, suit}; };
    g_chips = 10000;
    sit(4);
    while (g_table.bet() < 100) key(VK_UP);
    while (g_table.bet() > 100) key(VK_DOWN);
    picture("blackjack");
    g_table.hand().stack({c(5, 1), c(10, 0), c(6, 2), c(6, 3), c(10, 1), c(10, 2)});
    key(VK_RETURN);
    check(shows("Double") && shows("DEALER") && !shows("DEALER  1"), "the dealer's second card stays hidden");
    picture("blackjack-playing");
    key(VK_RIGHT);
    key(VK_RIGHT);
    key(VK_RETURN);
    frames(200);
    picture("blackjack-won");
    check(g_chips == 10200 && shows("You win $200"), "a won double pays twice the bet");
    g_table.hand().stack({c(1, 1), c(9, 0), c(12, 2), c(9, 3)});
    key(VK_RETURN);
    check(g_chips == 10350, "a blackjack pays $150 on $100");
    g_table.hand().stack({c(10, 1), c(9, 0), c(6, 2), c(9, 3), c(10, 0)});
    key(VK_RETURN);
    key(VK_BACK);
    check(g_table.open() && shows("Finish this round"), "no leaving in the middle of a hand");
    key(VK_RETURN);
    check(g_chips == 10250 && shows("Bust"), "bust loses the bet");
    g_chips = 150;
    g_table.hand().stack({c(5, 1), c(10, 0), c(6, 2), c(6, 3), c(10, 1), c(10, 2)});
    key(VK_RETURN);
    key(VK_RIGHT);
    key(VK_RIGHT);
    key(VK_RETURN);
    check(shows("Not enough money to double") && g_table.busy(), "no double without the money for it");
    g_myHealth = 50;
    frames(2);
    check(!g_table.open() && g_chips == 150, "a hand that is cut off costs nothing");

    // Live blackjack: the player sits down, cards and chips are things on the table
    g_chips = 10000;
    g_cash = 5000;
    standAt(3);
    check(shows("Play blackjack") && !shows("screen"), "at the live table the prompt shows");
    sit(3);
    live::Live& table = ::g_live;
    check(table.open() && !g_table.open() && g_ownCamera && g_cams.size() == 2 && !shows("BLACKJACK"), "sitting down: an own camera, and no game panel");
    check(g_sitting && g_seat.z > room::g_spots[3].ground + 0.3f, "the player takes the chair with the game's own movement");
    check(g_dealersPosed >= 3, "the dealers stand like people behind a counter");
    frames(220);
    check(table.betting() && shows("Deal"), "seated, the bet can be placed");
    check(table.bet() == 500, "(the limits of an earlier test left the bet at $500)");
    while (table.bet() > 100) key(VK_DOWN);
    check(table.bet() == 100, "up and down change the bet");
    picture("live-bet");
    const auto objects = [](room::Role role) { std::vector<Vector3> v; for (const room::Made& m : room::g_made) if (m.role == role) v.push_back(g_world.at(m.e.a).pos); return v; };
    const std::vector<Vector3> deck = objects(room::CARD_PIECE), pile = objects(room::CHIP_PIECE);
    check(deck.size() == 14 && pile.size() == 12, "a deck of cards and a pile of chips lie ready");
    const auto movedBy = [](const std::vector<Vector3>& a, const std::vector<Vector3>& b) { int n = 0; for (size_t i = 0; i < a.size(); ++i) n += std::hypot(a[i].x - b[i].x, a[i].y - b[i].y) > 0.05f; return n; };
    const auto until = [&](auto done) { for (int i = 0; i < 1200 && !done(); ++i) frames(); return done(); };
    table.hand().stack({c(5, 1), c(10, 0), c(6, 2), c(6, 3), c(10, 1), c(10, 2)});
    key(VK_RETURN);
    check(g_chips == 10000 && shows("Play money $9,900"), "the bet is on the table, no money has moved yet");
    frames(50);
    picture("live-dealing");
    check(until([&] { return table.choosing(); }) && table.cardsDown() == 3 && shows("You 11") && shows("Dealer 10"), "four cards are dealt one by one, one of them face down");
    check(movedBy(deck, objects(room::CARD_PIECE)) == 4 && movedBy(pile, objects(room::CHIP_PIECE)) >= 1, "they are real things: four cards and the chips have moved");
    const auto armTurned = [](uint64_t who) { float most = 0; for (float v : g_bones[who].now) most = std::max(most, std::fabs(v)); return most; };
    const uint64_t liveDealer = [] { for (const room::Made& m : room::g_made) if (m.role == room::LIVE_DEALER) return m.e.a; return uint64_t{0}; }();
    check(armTurned(liveDealer) > 5, "the dealer's arm follows the cards");
    frames(200);
    check(armTurned(liveDealer) == 0, "and goes back to its own movement");
    picture("live-choice");
    bool onTable = true;
    for (const Vector3& p : objects(room::CARD_PIECE)) onTable = onTable && std::hypot(p.x - room::g_spots[3].x, p.y - room::g_spots[3].y) < 0.75f && std::fabs(p.z - room::g_spots[3].top) < 0.05f;
    check(onTable, "every card lies on the table");
    key(VK_BACK);
    check(table.open() && shows("Finish this hand"), "no standing up in the middle of a hand");
    key('C');
    check(until([&] { return shows("You win $200"); }) && g_chips == 10200, "a won double pays twice the bet");
    frames(40);
    picture("live-won");
    check(until([&] { return table.betting(); }) && movedBy(deck, objects(room::CARD_PIECE)) == 0, "the cards go back to the deck");
    table.hand().stack({c(1, 1), c(9, 0), c(12, 2), c(9, 3)});
    key(VK_RETURN);
    check(until([&] { return shows("Blackjack!"); }) && g_chips == 10350, "a blackjack pays $150 on $100");
    until([&] { return table.betting(); });
    table.hand().stack({c(10, 1), c(9, 0), c(6, 2), c(9, 3), c(10, 0)});
    key(VK_RETURN);
    until([&] { return table.choosing(); });
    key(VK_RETURN);
    check(until([&] { return shows("Bust"); }) && g_chips == 10250 && g_bones.count(7), "a tap asks for a card; bust loses the bet");
    until([&] { return table.betting(); });
    exact = true;
    for (int i = 0; i < 60; ++i) {
        const int64_t had = g_chips;
        key(VK_RETURN);
        while (until([&] { return table.choosing() || table.betting(); }) && table.choosing()) key(casino::valueOf(table.hand().player).total < 15 ? VK_RETURN : VK_SPACE);
        exact = exact && table.betting() && g_chips - had >= -100 && g_chips - had <= 150;
    }
    check(exact && g_cash == 5000, "sixty more hands end by themselves, and never touch your own cash");
    key('Q');
    frames(5);
    picture("live-wide");
    key(VK_RETURN);
    until([&] { return table.choosing(); });
    const int64_t kept = g_chips;
    g_myHealth -= 1;
    frames(3);
    check(!table.open() && g_chips == kept && !g_ownCamera && g_cams.empty() && !g_sitting, "getting hurt: up from the chair, the camera is back, the hand costs nothing");
    g_chairBlocked = true;
    sit(3);
    frames(700);
    check(table.betting() && g_sitting, "if the way to the chair is blocked, you are seated at once");
    key(VK_BACK);
    g_chairBlocked = false;
    g_noScenario = true;
    sit(3);
    frames(800);
    check(table.betting(), "without the sitting movement it can still be played");
    key(VK_BACK);
    g_noScenario = false;
    sit(3);
    frames(220);
    key(VK_RETURN);
    frames(30);
    g_meExists = false;
    frames(5);
    g_meExists = true;
    g_sitting = false;  // the loaded character stands somewhere
    check(!table.open() && !g_ownCamera && g_cams.empty() && g_chips == kept, "loading a save in the middle of a hand: closed, nothing paid");
    frames(20);

    // The room disappears, the player is moved far away, or is unknown for a moment: the same player always gets up
    sit(3);
    frames(220);
    g_world.clear();
    frames(5);
    check(!table.open() && !g_sitting && !g_ownCamera, "all props deleted by another mod: up from the chair");
    frames(700);
    sit(3);
    frames(220);
    g_sitting = false;
    g_me.x += 120;
    g_sitting = true;
    g_seatedAt = ~0ull;
    frames(5);
    check(!table.open() && !g_sitting, "moved 120 m away by another mod: no longer sitting");
    frames(700);
    sit(3);
    frames(220);
    g_meExists = false;
    frames(3);
    g_meExists = true;
    frames(3);
    check(!table.open() && !g_sitting, "the player unknown for a moment: up from the chair");
    g_noCamera = true;
    sit(3);
    frames(220);
    check(table.betting() && !g_ownCamera && g_cams.empty(), "without a camera from the game the normal view stays");
    key('Q');
    key(VK_BACK);
    g_noCamera = false;
    use("Casino open", 0);
    frames(200);
    g_poseTurns = true;
    use("Casino open");
    frames(600);
    const int posedAt = g_dealersPosed;
    frames(1500);
    check(g_dealersPosed - posedAt <= 3, "a pose that moves the dealer isn't started for ever");
    g_poseTurns = false;
    use("Casino open", 0);
    frames(200);
    g_world[++g_nextId] = Thing{room::kKeys[room::WALL], g_me, 0, true, false, room::kOwner};
    g_deaf1 = true;
    room::clearLeftovers(nowMs());
    frames(200);
    check(g_world.empty(), "what an earlier run left is deleted the other way too");
    g_deaf1 = false;
    use("Casino open");
    frames(600);

    // Roulette
    g_chips = 10000;
    sit(5);
    picture("roulette");
    key(VK_SPACE);
    check(!g_table.busy() && shows("Put a chip"), "no spin without a chip");
    key(VK_RETURN);
    key(VK_DOWN); key(VK_DOWN); key(VK_DOWN);
    key(VK_RETURN);
    key(VK_RETURN);
    const int64_t staked = g_table.spots().total();
    check(staked == 300, "chips add up on the table");
    key(VK_SPACE);
    frames(100);
    picture("roulette-turning");
    frames(200);
    picture("roulette-done");
    check(g_chips == 10000 + g_table.spots().net(g_table.number()), "the wheel pays exactly what the board says");
    exact = true;
    for (int i = 0; i < 40; ++i) {
        g_chips = 10000;
        key(VK_SPACE);
        frames(280);
        exact = exact && g_chips == 10000 + g_table.spots().net(g_table.number());
    }
    check(exact, "forty more turns: always exact");
    key('C');
    check(g_table.spots().total() == 0, "C clears the board");
    for (int i = 0; i < 15; ++i) key(VK_RETURN);
    check(g_table.spots().total() == 1000, "one spot takes no more than the largest bet");
    use("Play money", 0);
    frames(2);
    check(g_table.spots().total() == 0, "chips laid with play money are never spun with your cash");
    use("Play money", 1);
    frames(2);
    key(VK_RETURN);
    use("Largest bet", 0);
    frames(2);
    check(g_table.spots().total() == 0 && g_table.bet() == 10, "a lower limit clears the chips above it");
    use("Largest bet", 6);
    use("Play money", 0);
    g_cash = -1;
    frames(2);
    key(VK_RETURN);
    check(shows("doesn't say") && g_table.spots().total() == 0, "cash that can't be read is not called too little");
    g_cash = 5000;
    use("Play money", 1);
    frames(2);
    key(VK_RETURN);
    g_state = KEROSENE_STATE_MENU_OPEN;
    key(VK_SPACE);
    check(!g_table.busy(), "with the Kerosene menu open, its keys don't play");
    g_state = 0;
    g_me.x += 10;
    frames(3);
    check(!g_table.open(), "being moved away closes the table");

    // The file, turning everything off, unloading
    g_chips = 4321;
    save();
    const room::Place spot = g_spot;
    g_chips = 0;
    g_haveSpot = false;
    g_spot = {};
    load();
    check(g_chips == 4321 && g_haveSpot && std::fabs(g_spot.x - spot.x) < 0.01f && std::fabs(g_spot.heading - spot.heading) < 0.001f, "the place and the play money are remembered");
    g_me = home;
    frames(100);
    g_off(nullptr, nullptr);
    frames(5);
    check(g_world.empty() && rowValue("Casino open") == 0, "Turn Everything Off takes the room away");
    use("Casino open");
    frames(500);
    g_meExists = false;
    frames(50);
    g_meExists = true;
    frames(5);
    check(!g_world.empty(), "a loading screen does no harm");
    kerosene_addon_shutdown();
    frames(5);
    check(g_world.empty(), "switching the addon off in Kerosene takes the room away");

    // Without Kerosene: ViceHook's keys
    onRoom(nullptr, 1);
    frames(500);
    standAt(0);
    g_keys('U', 1, 0, FALSE, FALSE, FALSE, FALSE);
    frames(20);
    check(g_table.open() && g_blocked, "without Kerosene the U key works too");
    g_keys(VK_GAMEPAD_A, 1, 0, FALSE, FALSE, FALSE, FALSE);
    frames(2);
    check(g_table.busy(), "and the pad");
    const int64_t had = g_chips;
    g_unload();
    check(g_world.empty() && g_markers == 0 && g_chips == had, "reloading the mods in the middle of a spin leaves nothing behind");
    g_stop = false;
    g_haveSpot = false;
    g_roomWanted = false;
    g_me = room::vec(-3000, 100, 30);
    g_groundLoaded = false;
    onGo(nullptr);
    frames(50);
    check(g_iAmFrozen && g_me.z == 40, "halfway through a journey you hang high above the map");
    g_unload();
    check(!g_iAmFrozen && g_me.x == -3000 && g_me.z == 30, "reloading the mods then puts you back where you started");
    for (uint64_t id : g_unknownNatives) printf("     native 0x%016llX is not in the stand-in\n", static_cast<unsigned long long>(id));
    check(g_unknownNatives.empty(), "only the expected game functions are used");
}

// The casino itself, with its files installed.
static void casinoTest() {
    const float feet = 1;
    const auto near2 = [](Vector3 a, Vector3 b, float d) { return std::hypot(a.x - b.x, a.y - b.y) < d; };
    const auto until = [&](auto done) { for (int i = 0; i < 2500 && !done(); ++i) frames(); return done(); };
    const auto hotkey = [] { g_hotkey(nullptr, 1, KEROSENE_HOTKEY_DOWN); };
    const auto piece = [](room::Role role, int station, int index) -> Thing* { for (const room::Made& m : room::g_made) if (m.role == role && (station < 0 || m.station == station) && m.index == index) return &g_world.at(m.e.a); return nullptr; };
    g_me = room::vec(500, 700, ground(500, 0) + feet);
    frames(5);
    check(room::g_casino, "the casino files are found");
    use("Build room here");
    frames(5);
    check(noticed("isn't needed") && g_world.empty(), "no test room when the casino is there");
    const room::Door d = room::kDoors[0];
    g_me = room::vec(d.x, d.y, d.z + feet);
    frames(5);
    check(!shows("Enter"), "closed: no way in");
    g_me = room::vec(500, 700, ground(500, 0) + feet);
    use("Go to the casino");
    frames(200);
    check(near2(g_me, room::vec(d.x, d.y, 0), 4) && std::fabs(g_me.z - d.z - feet) < 0.1f && !g_iAmFrozen && rowValue("Casino open") == 1 && g_markers == 1, "Go to the casino: at the doors, and it is open, with a marker");
    check(g_world.empty(), "nothing is built while you are outside");
    g_me = room::vec(room::kDoors[1].x, room::kDoors[1].y, d.z + feet);
    frames(3);
    check(shows("Enter the casino"), "the other doors work too");
    g_denMissing = true;
    hotkey();
    frames(1500);
    check(noticed("didn't load") && std::fabs(g_me.z - d.z - feet) < 0.2f && near2(g_me, room::vec(room::kDoors[1].x, room::kDoors[1].y, 0), 1) && !g_iAmFrozen, "if the inside isn't installed you stay outside");
    g_denMissing = false;
    g_me = room::vec(d.x, d.y, d.z + feet);
    frames(3);
    hotkey();
    frames(100);
    check(std::fabs(g_me.z - 401) < 0.1f && denFloor(g_me.x, g_me.y) && !g_iAmFrozen, "through the doors: inside, on the floor");
    check(!g_built, "(still being furnished)");
    hotkey();
    check(until([] { return g_built; }) && noticed("ready to play"), "everything is put in place");
    frames(5);
    check(g_me.z > 390, "a press during the furnishing doesn't throw you out");
    check(shows("Leave the casino") && !shows("Play"), "one line at a time at the way out");
    std::map<int, int> count;
    int hidden = 0, people = 0;
    bool frozen = true, onFloor = true, low = true;
    for (const room::Made& m : room::g_made) {
        const Thing& t = g_world.at(m.e.a);
        ++count[m.role];
        hidden += t.hidden;
        people += t.person;
        frozen = frozen && (t.person || t.frozen || t.car);
        onFloor = onFloor && denFloor(t.pos.x, t.pos.y);
        low = low && t.pos.z >= 399 && t.pos.z < 402.5f;
    }
    printf("     casino: %d things, %d of them unseen\n", static_cast<int>(room::g_made.size()), hidden);
    check(count[room::CARD_PIECE] == 52 && count[room::REEL_PIECE] == 30 && count[room::LEVER_PIECE] == 10 && count[room::WHEEL_PIECE] == 2 && count[room::BALL_PIECE] == 1 && people == 12 && hidden == 0, "cards, reels, levers, wheel, ball, three dealers, a bartender and eight guests");
    // The mod's places against the hall's own collision: a solid table or machine where the mod thinks it is, turned the same way
    bool same = true;
    for (int i = 0; i < room::stationCount(); ++i) {
        const room::Station& s = room::station(i);
        const float half = s.game == room::LIVE_BLACKJACK ? 1.15f : s.game == room::LIVE_ROULETTE ? 1.42f : 0.35f, front = s.game == room::LIVE_BLACKJACK ? -0.55f : s.game == room::LIVE_ROULETTE ? -0.62f : -0.34f;
        float ax, ay, bx, by;
        room::turn(s.facing, -half, front, &ax, &ay);
        room::turn(s.facing, half, 0, &bx, &by);
        bool found = false;
        for (const auto& b : kSolid) found = found || (std::fabs(b[0] - (s.x + std::min(ax, bx))) < 0.03f || std::fabs(b[3] - (s.x + std::max(ax, bx))) < 0.03f) && b[0] - 0.05f < s.x && b[3] + 0.05f > s.x && b[1] - 0.05f < s.y && b[4] + 0.05f > s.y && b[5] > 0.8f && b[2] == 0;
        if (!found) printf("     station %d isn't where the hall has it\n", i);
        same = same && found;
    }
    check(same, "every table and machine is where the hall has it");
    check(g_cycle == joaat("id12_cas1_entrance") && std::fabs(g_vars[joaat("postfx_exposure")] - 2.0f) < 0.01f, "the lighting is that of the casino's bright entrance");
    bool still = true;
    for (const char* n : kStill) still = still && g_vars.count(joaat(n)) && g_vars[joaat(n)] == 0;
    check(still, "and there is no wind");
    onBrightness(nullptr, 1.5f);
    frames(3);
    check(std::fabs(g_vars[joaat("postfx_exposure")] - 3.5f) < 0.01f, "the brightness can be changed while you look");
    onBrightness(nullptr, 0);
    frames(600);
    const auto hipsRight = [](Ped who, Vector3 seat, float heading) { Vector3 at; float looks; return room::hipsOf(who, &at, &looks) && std::hypot(at.x - seat.x, at.y - seat.y) < 0.05f && std::fabs(at.z - seat.z - 0.1f) < 0.05f && std::fabs(std::remainder(looks - heading, 2 * room::kPi)) < 0.13f; };
    int well = 0;
    for (const room::Dealer& w : room::g_dealers) well += w.seated && hipsRight(w.made.e, w.home, w.heading);
    check(well == 6, "all six seated guests end up on their cushion, looking the right way");
    const auto car = [] { for (auto& t : g_world) if (t.second.car) return &t.second; return static_cast<Thing*>(nullptr); };
    const float was = car() ? car()->heading : 0;
    frames(60);
    check(car() && car()->frozen && car()->locked && std::fabs(car()->heading - was) > 0.05f && std::hypot(car()->pos.x - room::kInsideX, car()->pos.y - room::kInsideY) < 0.1f, "the car stands on the podium, locked, and turns");
    int seated = 0;
    bool stands = true;
    for (const room::Dealer& w : room::g_dealers) {
        const Thing& t = g_world.at(w.made.e.a);
        seated += t.sitting;
        if (!t.sitting) stands = stands && freeSpace(t.pos, 0.28f);
    }
    check(seated == 6 && stands, "six guests sit, everybody else has room to stand");
    check(frozen && onFloor && low, "all of it stands on the floor of the interior");
    bool reachable = true;
    for (int i = 0; i < room::stationCount(); ++i) {
        const Vector3 at = room::toWorld(place(), g_playX[i], g_playY[i]);
        if (room::station(i).taken) continue;
        reachable = reachable && freeSpace(at, 0.28f);
        for (int k = 0; k < i; ++k) reachable = reachable && std::hypot(g_playX[i] - g_playX[k], g_playY[i] - g_playY[k]) > 0.8f;
    }
    check(reachable, "there is floor to stand on at every game");
    const auto go = [&](int station) { const Vector3 at = room::toWorld(place(), g_playX[station], g_playY[station]); g_me = room::vec(at.x, at.y, 401); frames(3); };
    if (FILE* f = nullptr; fopen_s(&f, g_degrees ? "build\\pictures\\scene-degrees.txt" : "build\\pictures\\scene.txt", "w") == 0 && f) {
        for (auto& t : g_world) fprintf(f, "%016llX %.4f %.4f %.4f %.5f %.5f %.5f %d %d\n", static_cast<unsigned long long>(t.second.key), t.second.pos.x, t.second.pos.y, t.second.pos.z, t.second.rot.x, t.second.rot.y, t.second.heading, t.second.hidden, t.second.person);
        fclose(f);
    }

    // Somebody else's machine
    go(7);
    check(!shows("Play the slot machine"), "a machine where a guest plays is taken");

    // Slot machine 5
    go(4);
    check(shows("Play the slot machine"), "the prompt at a slot machine");
    hotkey();
    frames(20);
    frames(400);
    { Ped me; me.a = 7; me.b = 1; const room::Spot& s4 = room::g_spots[4]; check(hipsRight(me, room::placeAt(s4, 0, -0.98f, 0.635f), s4.heading), "the player sits on the stool, facing the machine"); }
    check(g_slots.open() && g_ownCamera && !shows("SLOTS") && g_sitting, "sitting at the machine: own camera, no game panel");
    bool exact = true, shown = true, others = true;
    const float other = piece(room::REEL_PIECE, 3, 0)->rot.x;
    for (int i = 0; i < 40; ++i) {
        if (g_chips < 1000) g_chips = 10000;
        const int64_t had = g_chips;
        key(VK_RETURN);
        if (i == 0) { frames(15); check(g_slots.busy() && piece(room::LEVER_PIECE, 4, 0)->rot.x > 0.5f && g_chips == had, "the lever goes down, no money has moved yet"); picture("casino-slot"); }
        until([] { return !g_slots.busy(); });
        const int* s = g_slots.symbols();
        exact = exact && g_chips == had + 100 * casino::slotsPay(s[0], s[1], s[2]) - 100;
        for (int k = 0; k < 3; ++k) {  // which stop of the strip is in front?
            const float turned = -piece(room::REEL_PIECE, 4, k)->rot.x / (2 * room::kPi) * 10;
            const int stop = ((static_cast<int>(std::lround(turned)) % 10) + 10) % 10;
            shown = shown && std::fabs(turned - std::round(turned)) < 0.02f && live::kStrip[stop] == s[k];
        }
        others = others && piece(room::REEL_PIECE, 3, 0)->rot.x == other;
    }
    check(exact, "forty spins: paid exactly what the reels say");
    g_chips = 5;
    frames(3);
    check(g_chips == 10000 && noticed("out of play money"), "without play money the house gives new");
    check(shown, "the symbols that stand in front are the ones that count");
    check(others, "only the reels of this machine turn");
    key(VK_RETURN);
    key(VK_BACK);
    check(g_slots.open(), "no leaving while the reels turn");
    until([] { return !g_slots.busy(); });
    key(VK_BACK);
    check(!playing() && !g_ownCamera && g_cams.empty() && !g_sitting, "Backspace leaves the machine and the stool");

    // Roulette
    go(2);
    check(shows("Play roulette"), "the prompt at the roulette");
    hotkey();
    frames(20);
    check(g_roulette.open(), "at the roulette table");
    g_chips = 10000;
    frames(40);
    key(VK_SPACE);
    check(!g_roulette.busy() && shows("Put a chip"), "no spin without a chip");
    key(VK_RETURN);
    key(VK_DOWN); key(VK_DOWN); key(VK_DOWN);
    key(VK_RETURN); key(VK_RETURN);
    float ax, ah;
    live::LiveRoulette::onFelt(17, &ax, &ah);
    const Vector3 on17 = room::placeAt(room::g_spots[2], ax, ah, 0.828f);
    check(near2(piece(room::BET_PIECE, 2, 1)->pos, on17, 0.01f) && g_roulette.board().total() == 300, "chips are laid on the spots");
    frames(30);
    picture("casino-roulette");
    exact = true;
    bool pocket = true;
    for (int i = 0; i < 30; ++i) {
        const int64_t had = g_chips = 10000;
        key(VK_SPACE);
        if (!g_roulette.busy()) key(VK_SPACE);  // the first press lays the same chips again
        const int64_t net = [&] { const casino::Roulette b = g_roulette.board(); until([] { return !g_roulette.busy(); }); return b.net(g_roulette.number()); }();
        exact = exact && net != 0 && g_chips == had + net;
        frames(20);
        // The ball lies in the pocket of the number: its angle seen from the wheel
        const Thing *ball = piece(room::BALL_PIECE, 2, 0), *wheel = piece(room::WHEEL_PIECE, 2, 0);
        float bx, by;
        room::turn(-wheel->heading, ball->pos.x - wheel->pos.x, ball->pos.y - wheel->pos.y, &bx, &by);
        float turn = std::atan2(bx, by) / (2 * room::kPi) * 37;  // clockwise from the zero
        if (turn < -0.5f) turn += 37;
        pocket = pocket && casino::kWheel[static_cast<int>(std::lround(turn)) % 37] == g_roulette.number() && std::hypot(bx, by) < 0.3f;
        if (i == 0) picture("casino-wheel");
        until([] { return g_roulette.betting(); });
    }
    check(exact, "thirty turns: paid exactly what the board says, and an empty board repeats the last bets");
    check(pocket, "the ball lies in the pocket of the number that counts");
    check(near2(piece(room::BET_PIECE, 2, 1)->pos, piece(room::BET_PIECE, 2, 2)->pos, 0.01f), "the chips go back to the pile");
    key(VK_BACK);
    check(!playing(), "Backspace leaves the table");

    // Blackjack with the real cards, at both tables
    for (int table = 0; table < 2; ++table) {
        go(table);
        hotkey();
        frames(320);
        check(::g_live.betting(), table ? "the second blackjack table" : "the first blackjack table");
        g_chips = 10000;
        frames(40);
        bool rightCards = true, twice = false, good = true;
        for (int i = 0; i < 30; ++i) {
            const int64_t had = g_chips;
            key(VK_RETURN);
            until([] { return ::g_live.choosing() || ::g_live.betting(); });
            while (::g_live.choosing()) {
                std::set<int> seen;
                const auto lies = [&](const std::vector<casino::Card>& hand, size_t down) {
                    for (size_t k = 0; k < hand.size(); ++k) {
                        const int id = hand[k].suit * 13 + hand[k].rank - 1;
                        twice = twice || !seen.insert(id).second;
                        const Thing* t = piece(room::CARD_PIECE, -1, id);
                        const float roll = std::fabs(t->rot.y);
                        rightCards = rightCards && near2(t->pos, room::vec(room::g_spots[table].x, room::g_spots[table].y, 0), 0.8f) && (k == down ? std::fabs(roll - room::kPi) < 0.01f : roll < 0.01f);
                    }
                };
                lies(::g_live.hand().player, 99);
                lies(::g_live.hand().dealer, 1);
                if (i == 0) picture(table ? "casino-cards-b" : "casino-cards-a");
                key(casino::valueOf(::g_live.hand().player).total < 15 ? VK_RETURN : VK_SPACE);
                if (!until([] { return ::g_live.choosing() || ::g_live.betting(); })) break;
            }
            good = good && g_chips - had >= -100 && g_chips - had <= 150;
        }
        check(rightCards && !twice, "the cards on the table are the cards of the hand, face up, the dealer's second one face down");
        check(good, "thirty hands, all paid right");
        // How near do the hands come to what they move?
        float dealerNear = 9, meNear = 9;
        g_chips = 10000;
        ::g_live.hand().stack({casino::Card{2, 1}, casino::Card{10, 0}, casino::Card{3, 2}, casino::Card{7, 3}, casino::Card{4, 1}, casino::Card{10, 2}});
        key(VK_RETURN);
        const uint64_t who = [&] { for (const room::Made& m : room::g_made) if (m.role == room::LIVE_DEALER && m.station == table) return m.e.a; return uint64_t{0}; }();
        const auto gap = [](Vector3 a, Vector3 b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); };
        float idle = 9;
        for (int i = 0; i < 400 && !::g_live.choosing(); ++i) {
            frames();
            for (int k = 0; k < 52; ++k) {
                const Vector3 cardAt = piece(room::CARD_PIECE, -1, k)->pos;
                const Thing& t = g_world.at(who);
                dealerNear = std::min(dealerNear, gap(handOf(who, t.pos, t.heading), cardAt));
                Bones none{};
                std::swap(none, g_bones[who]);
                idle = std::min(idle, gap(handOf(who, t.pos, t.heading), cardAt));
                std::swap(none, g_bones[who]);
            }
        }
        key(VK_RETURN);
        for (int i = 0; i < 40; ++i) frames(), meNear = std::min(meNear, gap(handOf(7, room::vec(g_me.x, g_me.y, g_me.z - (g_sitting ? 0.88f : 0)), g_myHeading), ::g_live.at(0.14f, -0.34f, 0.05f)));
        printf("     nearest: dealer %.2f m (hanging still: %.2f), player %.2f m\n", dealerNear, idle, meNear);
        check(dealerNear < 0.15f && meNear < 0.25f, "the hands really go to the cards");
        until([] { return ::g_live.choosing() || ::g_live.betting(); });
        while (::g_live.choosing()) { key(VK_SPACE); until([] { return ::g_live.choosing() || ::g_live.betting(); }); }
        key(VK_BACK);
        frames(5);
        check(!playing() && !g_sitting, "up from the chair");
    }

    // Limits changed with chips on the board
    go(2);
    hotkey();
    frames(20);
    key(VK_RETURN);
    check(g_roulette.board().total() > 10, "(a chip lies on the board)");
    use("Largest bet", 0);
    frames(3);
    check(g_roulette.board().total() == 0 && g_roulette.bet() == 10, "a lower limit clears the board");
    use("Largest bet", 6);
    frames(3);
    key(VK_BACK);

    // Your own cash, and another save
    g_playMoney = false;
    g_cash = 5000;
    go(3);
    hotkey();
    frames(20);
    key(VK_RETURN);
    check(g_slots.busy() && g_cash == 5000, "a spin with your own cash");
    g_meExists = false;
    g_cash = 777;
    frames(300);
    g_meExists = true;
    frames(5);
    check(!playing() && g_cash == 777 && !g_ownCamera, "loading a save leaves that save's cash alone");
    g_playMoney = true;

    // A save is loaded just after sitting down: that save's player stays where they are
    bool stays = true;
    for (int wait : {5, 20, 40, 60}) {
        const Vector3 inside = room::toWorld(place(), room::kArriveX, room::kArriveY);
        g_me = room::vec(inside.x, inside.y, 401);
        until([] { return g_built; });
        go(3);
        hotkey();
        frames(wait);
        g_meExists = false;
        frames(5);
        g_sitting = false;
        g_me = room::vec(500, 700, ground(500, 0) + feet);
        g_meExists = true;
        frames(700);
        stays = stays && g_me.x == 500 && g_me.y == 700 && !g_iAmFrozen;
        // the same without a moment in which the player is unknown: moved by a mission or another mod
        g_me = room::vec(inside.x, inside.y, 401);
        until([] { return g_built; });
        go(3);
        hotkey();
        frames(wait);
        g_sitting = false;
        g_me = room::vec(500, 700, ground(500, 0) + feet);
        frames(700);
        stays = stays && g_me.x == 500 && g_me.y == 700 && !g_iAmFrozen && !playing();
    }
    check(stays, "a save loaded, or a mission that moves you, just after sitting down: you are not pulled back");
    {
        const Vector3 inside = room::toWorld(place(), room::kArriveX, room::kArriveY);
        g_me = room::vec(inside.x, inside.y, 401);
        until([] { return g_built; });
        frames(600);
        Thing* guest = nullptr;
        for (const room::Dealer& w : room::g_dealers) if (w.seated) guest = &g_world.at(w.made.e.a);
        guest->posed = guest->sitting = false;
        frames(200);
        check(guest->sitting, "a guest who lost the pose sits down again");
    }

    // Leaving, falling, switching off
    const Vector3 exit = room::toWorld(place(), room::kArriveX, room::kArriveY);
    g_me = room::vec(exit.x, exit.y, 401);
    frames(3);
    check(shows("Leave the casino"), "the way out");
    use("Lighting", 0);
    frames(3);
    check(g_cycle == 0 && g_vars.count(joaat("wind_speed_mult")), "the lighting can be switched off, the wind stays out");
    use("Lighting", 2);
    frames(5);
    check(g_cycle == joaat("sb01_hot_1_bespoke_lobby"), "or changed");
    hotkey();
    frames(100);
    check(g_me.z < 10 && near2(g_me, room::vec(d.x, d.y, 0), 4), "outside again, at the doors");
    frames(200);
    check(g_world.empty() && g_cycle == 0 && g_vars.empty(), "outside, everything inside is taken away, the lighting too");
    use("Guests", 0);
    g_me = room::vec(d.x, d.y, d.z + feet);
    frames(3);
    hotkey();
    until([] { return g_built; });
    int crowd = 0;
    for (auto& t : g_world) crowd += t.second.person;
    check(crowd == 4, "without guests only the staff is there");
    use("Guests", 1);
    use("Casino open", 0);
    frames(300);
    use("Casino open");
    g_me = room::vec(d.x, d.y, d.z + feet);
    frames(3);
    hotkey();
    frames(105);
    use("Casino open", 0);
    frames(300);
    check(g_world.empty() && !room::g_work, "closed while several things are being made: nothing stays behind");
    use("Casino open");
    g_me = room::vec(d.x, d.y, d.z + feet);
    frames(3);
    hotkey();
    frames(100);
    g_me.z = 350;
    g_me.x += 8;
    frames(100);
    check(g_me.z < 10 && !g_iAmFrozen, "falling out of the interior ends at the doors, not on the ground 400 m below");
    g_me = room::vec(d.x, d.y, d.z + feet);
    frames(3);
    hotkey();
    frames(700);
    use("Casino open", 0);
    frames(300);
    check(g_world.empty() && g_markers == 0 && g_me.z < 10, "closed with you in it: you are taken to the doors, then everything goes");
    use("Casino open");
    frames(5);
    g_me = room::vec(exit.x, exit.y, 401);
    frames(700);
    go(3);
    hotkey();
    frames(20);
    use("Casino open", 0);
    frames(300);
    check(!playing() && g_me.z < 10 && !g_ownCamera && g_world.empty(), "closed while you play: up, out, and gone");
    use("Casino open");
    frames(5);
    g_me = room::vec(exit.x, exit.y, 401);
    frames(700);
    check(g_built, "(open again)");
    g_deaf1 = g_deaf2 = true;
    g_me = room::vec(d.x, d.y, d.z + feet);
    frames(400);
    bool deep = !g_world.empty();
    for (auto& t : g_world) if (!t.second.person) deep = deep && t.second.pos.z < -100;
    check(deep, "what the game won't delete goes below the map, not into the sky over the city");
    g_deaf1 = g_deaf2 = false;
    g_world.clear();
    frames(300);
    // The car falls through, the lighting isn't known, bones give nonsense, the player sits in the car
    g_carFalls = g_noCycle = g_badBones = true;
    const int cleared = g_cyclesCleared;
    g_me = room::vec(exit.x, exit.y, 401);
    frames(5);
    until([] { return g_built; });
    frames(700);
    const auto showCar = [] { for (auto& t : g_world) if (t.second.car) return &t.second; return static_cast<Thing*>(nullptr); };
    check(showCar() && showCar()->frozen && std::fabs(showCar()->pos.z - 401) < 0.3f, "a car that keeps falling is held on the podium");
    go(0);
    hotkey();
    frames(120);
    g_chips = 10000;
    key(VK_RETURN);
    frames(300);
    bool finite = true;
    for (auto& b : g_bones) for (float v : b.second.set) finite = finite && std::isfinite(v);
    check(playing() && finite, "a hand the game gives no place for: the game goes on and no arm is twisted");
    g_badBones = g_carFalls = false;
    key(VK_BACK);
    leaveTable();
    frames(5);
    g_seatStuck = true;
    go(4);
    hotkey();
    frames(700);
    check(g_slots.open() && g_iAmFrozen, "if asking never gets them on the seat, they are lifted and held");
    key(VK_BACK);
    frames(5);
    check(!playing() && !g_iAmFrozen, "and free again when they get up");
    g_seatStuck = false;
    use("Casino open", 0);
    g_inShowCar = true;
    frames(300);
    check(g_world.size() == 1 && showCar() && !showCar()->frozen, "the car isn't deleted with the player in it");
    check(g_cyclesCleared == cleared, "lighting the game refused is not cleared: it may be another mod's");
    g_inShowCar = g_noCycle = false;
    g_world.clear();
    use("Casino open");
    frames(5);
    const Vector3 above = room::vec(room::kInsideX, room::kInsideY, 398);
    g_me = above;
    g_inCar = true;
    frames(5);
    g_me.z = 370;
    frames(60);
    check(g_me.z == 370 && !g_iAmFrozen, "flying past in an aircraft: left alone");
    g_inCar = false;
    g_me = room::vec(500, 700, ground(500, 0) + feet);
    frames(5);
    g_meExists = false;
    frames(5);
    g_me = room::vec(above.x, above.y, 380);
    g_meExists = true;
    frames(100);
    check(g_me.z < 10 && !g_iAmFrozen, "a save made inside, loaded before the interior is there: caught in the fall");
    use("Casino open", 0);
    frames(5);
    g_me = room::vec(exit.x, exit.y, 401);
    frames(3);
    check(shows("Leave the casino"), "and you can still get out");
    use("Casino open");
    frames(700);
    go(2);
    hotkey();
    frames(20);
    key(VK_RETURN);
    key(VK_SPACE);
    const int64_t had = g_chips;
    g_unload();
    check(g_world.empty() && g_markers == 0 && g_chips == had && !g_ownCamera && g_cams.empty() && g_cycle == 0 && g_vars.empty(), "reloading the mods while the wheel turns leaves nothing behind");
    for (uint64_t id : g_unknownNatives) printf("     native 0x%016llX is not in the stand-in\n", static_cast<unsigned long long>(id));
    check(g_unknownNatives.empty(), "only the expected game functions are used");
}

static void __stdcall scriptFiber(void* main) { reinterpret_cast<void (*)()>(main)(); }

int main(int argc, char** argv) {
    g_installed = argc > 1;
    g_degrees = argc > 2;
    ULONG_PTR token;
    Gdiplus::GdiplusStartupInput start;
    Gdiplus::GdiplusStartup(&token, &start, nullptr);
    CreateDirectoryA("build\\pictures", nullptr);
    // a folder of its own: the three runs go side by side
    const std::string data = std::string("build\\testdata") + (g_degrees ? "-degrees" : g_installed ? "-casino" : "");
    CreateDirectoryA(data.c_str(), nullptr);
    DeleteFileA((data + "\\casino.txt").c_str());
    g_folder = data + "\\";
    DllMain(nullptr, DLL_PROCESS_ATTACH, nullptr);
    g_api = fakeKerosene();
    KeroseneAddonInfoV1 info{};
    check(kerosene_addon_info(&info) == KEROSENE_OK && kerosene_addon_init(&g_api) == KEROSENE_OK, "Kerosene takes the addon");
    g_mainFiber = ConvertThreadToFiber(nullptr);
    for (Script& s : g_scripts) s.fiber = CreateFiber(0, scriptFiber, reinterpret_cast<void*>(s.main));
    if (g_installed) casinoTest();
    else everything();
    printf("%s: %d of %d\n", g_failed ? "FAILED" : "PASS", g_run - g_failed, g_run);
    fflush(stdout);
    ExitProcess(g_failed ? 1 : 0);
}
