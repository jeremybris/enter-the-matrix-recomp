// LOCAL (ETM): the cheats, each an on/off switch: Options > Recomp > Cheats, the pause menu's Recomp, and the CHEAT command
// of the hacking system, which opens the same page (recomp_menu.cpp). They replace the codes the game asks for there.
//
// The game keeps its cheats as bits of [[0x376EF0] + 0x1E4]; a code flips one (0x159B50). Here the switches are what counts:
// once a frame (EtmCheatsSync) the bits are made to match them. What the game does with each bit, in both USA releases:
//   0x0001 ammo             a shot takes no round (0x21FBF, 0x105F3E, 0x106623)
//   0x0002 all weapons      given when a level is set up (0xAC447)
//   0x0004 fast focus       nothing reads it: done here, on the focus update 0xE44E0
//   0x0008 invisible        enemies' sight 0x1B9C57, alarm 0x1807A8, and [level + 0x120] as the toggle sets it
//   0x0010 silent           nothing reads it: done here, on the enemies' senses 0x1B9B60
//   0x0020 infinite focus   0xE472A
//   0x0040 turbo            nothing reads it: done in recomp_extras.cpp, the world is stepped twice as far each frame
//   0x0280 multiplayer      0x117926 adds the fighting levels to a save, but only to one written from the hacking system.
//                           Here every save has them as it is opened (0x145260), so they are under Load at once.
//                           The game lists them (left of level 1) only with two controllers connected (0x150A40)
//   0x0400 low gravity      only the toggle: gravity [0x33BF10] 0.2 for 0.7
//   0x0800 infinite health  0x1C7705 on foot, 0x1F508E the car
//   0x1000 fast Logos       0x1EF783, but the game asks for it on Hard only: here on every difficulty
//   0x2000 bonus level      0x117990, as multiplayer
//   (none) taxi             its code (312MF451) is in the text but never loaded. The taxi is on the disc, a finished car:
//                           here the levels load it for "firebird", the player's (0x1A5C70), and the player gets it (0xE5F10)
//
// Infinite health / focus also put the player's floats back to their max each tick (clamp, not a damage block).
//   health [obj+0x354] / max [obj+0x358], focus [obj+0x364] / max [obj+0x368]
// Called from the HUD update hook (pad_feedback.cpp, EtmCheatsPlayer, before the original so the HUD never shows a dip)
// and from the 0xE9D70 hook (quicksave.cpp, EtmCheatsTick, before the original) with the player cached from the HUD call.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "app/launcher_api.h"
#include "core/log.h"
#include "cpu/x86_ops.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"

X86_EXTERN_FUNC(__imp__sub_000E44E0);
X86_EXTERN_FUNC(__imp__sub_0001BC20);
X86_EXTERN_FUNC(__imp__sub_00024110);
X86_EXTERN_FUNC(__imp__sub_000E5F10);
X86_EXTERN_FUNC(__imp__sub_001AF900);
X86_EXTERN_FUNC(__imp__sub_00145260);
X86_EXTERN_FUNC(__imp__sub_001A5C70);
X86_EXTERN_FUNC(__imp__sub_001B9B60);
X86_EXTERN_FUNC(__imp__sub_001EF760);

// settings.toml cheat_* (game_info.cpp)
bool etm_cheat_health = false, etm_cheat_focus = false, etm_cheat_ammo = false, etm_cheat_weapons = false,
     etm_cheat_fast_focus = false, etm_cheat_invisible = false, etm_cheat_silent = false, etm_cheat_turbo = false,
     etm_cheat_gravity = false, etm_cheat_logos = false, etm_cheat_taxi = false, etm_cheat_fighting = false,
     etm_cheat_bonus = false;

namespace {
constexpr uint32_t kGame = 0x376EF0, kLevel = 0x376FD0, kGravity = 0x33BF10, kLogosSpeed = 0x35AD8C;
constexpr uint32_t kTaxi = 0x32E160;                        // "taxicab"
constexpr uint32_t kCars = 0x386158, kCarLoading = 0x386164;  // 1 while a car's file is being read
constexpr uint32_t kFirebirdType = 15, kTaxiType = 19;       // actor types
constexpr uint32_t kTaxiBit = 0x4000;                       // ours: the game has none, and is not given it

struct Cheat {
    const char* env;
    bool* on;
    uint32_t bits;
};
const Cheat kCheats[] = {
    {"ETM_CHEAT_AMMO", &etm_cheat_ammo, 0x0001},         {"ETM_CHEAT_WEAPONS", &etm_cheat_weapons, 0x0002},
    {"ETM_CHEAT_FAST_FOCUS", &etm_cheat_fast_focus, 0x0004}, {"ETM_CHEAT_INVISIBLE", &etm_cheat_invisible, 0x0008},
    {"ETM_CHEAT_SILENT", &etm_cheat_silent, 0x0010},     {"ETM_CHEAT_FOCUS", &etm_cheat_focus, 0x0020},
    {"ETM_CHEAT_TURBO", &etm_cheat_turbo, 0x0040},       {"ETM_CHEAT_FIGHTING", &etm_cheat_fighting, 0x0280},
    {"ETM_CHEAT_GRAVITY", &etm_cheat_gravity, 0x0400},   {"ETM_CHEAT_HEALTH", &etm_cheat_health, 0x0800},
    {"ETM_CHEAT_LOGOS", &etm_cheat_logos, 0x1000},       {"ETM_CHEAT_BONUS", &etm_cheat_bonus, 0x2000},
    {"ETM_CHEAT_TAXI", &etm_cheat_taxi, kTaxiBit}};

uint32_t g_player = 0;        // last player character seen by the HUD hook
uint32_t g_seen_tick = 0, g_tick = 0;
uint32_t g_seen_level = 0, g_seen_frames = 0;  // LOCAL (ETM) QA: level object + [game+4] checkpoint frame count at the HUD call
uint32_t g_fix_h = 0, g_fix_f = 0;

bool Ptr(uint32_t p) { return p >= 0x10000 && p < 0x08000000 && !(p & 3); }
float F(uint32_t va) {
    const uint32_t v = kernel::R32(va);
    float f;
    std::memcpy(&f, &v, 4);
    return f;
}
void SetF(uint32_t va, float f) {
    uint32_t v;
    std::memcpy(&v, &f, 4);
    kernel::W32(va, v);
}
// a field of an object of the game, 0 when the object is gone
uint32_t Field(uint32_t object, uint32_t offset) {
    return Ptr(object) && mem::IsCommitted(object + offset) ? kernel::R32(object + offset) : 0;
}
uint32_t PlayerActor() { return Field(kernel::R32(kGame), 0x3C); }

void ApplyEnvOnce() {
    static bool done = false;
    if (done) return;
    done = true;
    for (const Cheat& c : kCheats) {
        const char* e = std::getenv(c.env);
        if (e && *e && std::strcmp(e, "0")) *c.on = true;
    }
}

uint32_t Wanted() {
    uint32_t bits = 0;
    for (const Cheat& c : kCheats)
        if (*c.on) bits |= c.bits;
    return bits;
}

void Player(uint32_t obj) {
    if (!Ptr(obj)) return;
    if (etm_cheat_health) {
        const float hp = F(obj + 0x354), max = F(obj + 0x358);
        if (std::isfinite(max) && max > 0.0f && max < 1.0e6f && (!std::isfinite(hp) || hp < max)) {
            SetF(obj + 0x354, max);
            if (g_fix_h++ < 3 || g_fix_h % 600 == 0) LOGR("etm: cheat health restored %.1f -> %.1f (object %08X, %u times)", double(hp), double(max), obj, g_fix_h);
        }
    }
    if (etm_cheat_focus) {
        const float f = F(obj + 0x364), max = F(obj + 0x368);
        if (std::isfinite(max) && max > 0.0f && max < 1.0e6f && (!std::isfinite(f) || f < max)) {
            SetF(obj + 0x364, max);
            if (g_fix_f++ < 3 || g_fix_f % 600 == 0) LOGR("etm: cheat focus restored %.1f -> %.1f (object %08X, %u times)", double(f), double(max), obj, g_fix_f);
        }
    }
}
}  // namespace

// the cheats that are on (achievements.cpp: Root Access, and no ranked unlocks with one on)
uint32_t EtmCheatBits() { return Wanted(); }

// Once a frame on the game's thread (recomp_extras.cpp): the game's own switches follow ours.
namespace {
// ETM_CHEAT_PROBE=1: the player's place, speed, focus and Logos speed, ten times a second
void Probe() {
    static const bool on = std::getenv("ETM_CHEAT_PROBE") != nullptr;
    const uint32_t who = on ? PlayerActor() : 0;
    if (!Ptr(who) || !mem::IsCommitted(who + 0x368)) return;
    static auto last = std::chrono::steady_clock::now();
    static float x = 0, z = 0;
    const auto now = std::chrono::steady_clock::now();
    const float dt = std::chrono::duration<float>(now - last).count();
    if (dt < 0.1f) return;
    last = now;
    const float nx = F(who + 0xFC), ny = F(who + 0x100), nz = F(who + 0x104);
    LOGR("etm: probe at %.1f %.1f %.1f speed %.0f focus %.1f of %.1f Logos %.0f", double(nx), double(ny), double(nz),
         double(std::hypot(nx - x, nz - z) / dt), double(F(who + 0x364)), double(F(who + 0x368)), double(F(kLogosSpeed)));
    x = nx, z = nz;
}
}

void EtmCheatsSync() {
    Probe();
    ApplyEnvOnce();
    const uint32_t wanted = Wanted();
    static uint32_t logged = 0;
    if (wanted != logged) {
        LOGR("etm: cheats %X -> %X", logged, wanted);
        logged = wanted;
    }
    const uint32_t game = kernel::R32(kGame);
    if (!Ptr(game) || !mem::IsCommitted(game + 0x1E4)) return;
    uint32_t all = 0;
    for (const Cheat& c : kCheats) all |= c.bits;
    all &= ~kTaxiBit;
    const uint32_t bits = kernel::R32(game + 0x1E4), now = (bits & ~all) | (wanted & all);
    if (bits != now) kernel::W32(game + 0x1E4, now);

    // only these two values are the cheat's; the game never writes another
    if (etm_cheat_gravity && F(kGravity) == 0.7f) SetF(kGravity, 0.2f);
    else if (!etm_cheat_gravity && F(kGravity) == 0.2f) SetF(kGravity, 0.7f);

    static uint32_t hidden_level = 0;  // the level whose [+0x120] is ours
    const uint32_t level = kernel::R32(kLevel);
    if (!Ptr(level) || !mem::IsCommitted(level + 0x120)) {
        hidden_level = 0;
    } else if (etm_cheat_invisible) {
        if (!kernel::R32(level + 0x120)) {
            kernel::W32(level + 0x120, 8);
            hidden_level = level;
        }
    } else if (hidden_level) {
        if (hidden_level == level && kernel::R32(level + 0x120) == 8) kernel::W32(level + 0x120, 0);
        hidden_level = 0;
    }
}

// HUD update 0x12A1F0 (pad_feedback.cpp), before the original; obj = the player character
void EtmCheatsPlayer(uint32_t obj) {
    ApplyEnvOnce();
    const uint32_t level = Ptr(kernel::R32(kLevel)) ? kernel::R32(kLevel) : 0;
    const uint32_t type = level ? kernel::R32(level + 0xF8) : 0;
    if (type == 4 || type == 5) {  // driving / multiplayer: another object, never touched
        g_player = 0;
        return;
    }
    g_player = obj;
    g_seen_tick = g_tick;
    g_seen_level = level;
    { const uint32_t game = kernel::R32(kGame); g_seen_frames = Ptr(game) ? kernel::R32(game + 4) : 0; }
    Player(obj);
}

// 0xE9D70 hook (quicksave.cpp), before the original: runs in the game's own tick, so damage taken since the HUD call is
// undone before the death check. Uses the cached player only while the HUD hook keeps confirming it.
void EtmCheatsTick() {
    ApplyEnvOnce();
    g_tick++;
    // LOCAL (ETM) QA 2026-12-17: the cached player is only used while the same level object is loaded and the checkpoint
    // frame count has not restarted. A checkpoint/level change frees the old player; writing its health then corrupted
    // the new level (crash C0000005 at the 7-3 load with ETM_CHEAT_HEALTH=1, runs\20261217_181752_crash73_cheat).
    const uint32_t game = kernel::R32(kGame);
    const uint32_t level = Ptr(kernel::R32(kLevel)) ? kernel::R32(kLevel) : 0;
    const uint32_t frames = Ptr(game) ? kernel::R32(game + 4) : 0;
    if (g_player && (level != g_seen_level || frames < g_seen_frames)) g_player = 0;
    if (g_player && g_tick - g_seen_tick < 120) Player(g_player);
    else g_player = 0;
}

// Focus update, thiscall (ecx = the character), no arguments. Focus comes back once [+0x36C], a count of ticks since it was
// last used, is past 5 seconds. Fast: no wait, and five times what the game gives back each tick.
X86_FUNC(sub_000E44E0) {
    const uint32_t who = ctx.ecx;
    if (!etm_cheat_fast_focus || !Ptr(who) || who != PlayerActor()) return __imp__sub_000E44E0(ctx, base);
    if (kernel::R32(who + 0x36C) < 300) kernel::W32(who + 0x36C, 300);
    const float before = F(who + 0x364);
    __imp__sub_000E44E0(ctx, base);
    const float after = F(who + 0x364), max = F(who + 0x368);
    if (after > before && after < max) SetF(who + 0x364, std::min(max, after + 4 * (after - before)));
}

// An enemy's senses, cdecl (list, enemy, ticks). Whom it does not see it hears when that one's noise, [[actor + 0x188] +
// 0x370] x 100, reaches as far as the distance. Silent: the player makes none while the enemy listens. Being touched or
// seen still tells.
X86_FUNC(sub_001B9B60) {
    const uint32_t body = etm_cheat_silent ? Field(PlayerActor(), 0x188) : 0;
    if (!Ptr(body) || !mem::IsCommitted(body + 0x370)) return __imp__sub_001B9B60(ctx, base);
    const uint32_t noise = kernel::R32(body + 0x370);
    static const bool log = std::getenv("ETM_SENSE_LOG") != nullptr;
    static int logged = 0;
    if (log && F(body + 0x370) > 0 && logged++ < 20) LOGR("etm: silent: noise %.2f kept from an enemy", double(F(body + 0x370)));
    kernel::W32(body + 0x370, 0);
    __imp__sub_001B9B60(ctx, base);
    kernel::W32(body + 0x370, noise);
}

// Sets the Logos' speeds for the difficulty; on Hard with the cheat its top speed is 60, for 40.
X86_FUNC(sub_001EF760) {
    __imp__sub_001EF760(ctx, base);
    if (etm_cheat_logos) SetF(kLogosSpeed, 60.0f);
}

// The loaded cars, a list: next [+4], actor type [+0x184]
uint32_t LoadedCar(uint32_t type) {
    int left = 64;
    for (uint32_t car = kernel::R32(kCars); Ptr(car) && mem::IsCommitted(car + 0x184) && left--; car = kernel::R32(car + 4))
        if (kernel::R32(car + 0x184) == type) return car;
    return 0;
}

// Loads a car's file, cdecl (name), and answers with the car. Called again until it has it. The taxi is loaded once: a
// second one, as in the city whose traffic has it too, is not drawn.
X86_FUNC(sub_001A5C70) {
    const uint32_t name = ctx.esp + 4;
    static bool taxi = false;
    static const bool log = std::getenv("ETM_CAR_LOG") != nullptr;
    const bool start = !kernel::R32(kCarLoading);
    if (log && start) LOGR("etm: load car %s", kernel::ReadCString(kernel::R32(name), 32).c_str());
    if (start && mem::IsCommitted(kernel::R32(name))) {
        const std::string asked = kernel::ReadCString(kernel::R32(name), 16);
        taxi = etm_cheat_taxi && asked == "firebird";
        if (taxi || (etm_cheat_taxi && asked == "taxicab"))
            if (const uint32_t car = LoadedCar(kTaxiType)) {
                ctx.eax = car;
                ctx.esp += 4;
                return;
            }
    }
    if (taxi) kernel::W32(name, kTaxi);
    __imp__sub_001A5C70(ctx, base);
}

// Makes the player for the level just loaded, cdecl (game); in a car, one of the actor type [game + 0x198], always the
// Firebird's. When the taxi was loaded for it: the taxi's.
X86_FUNC(sub_000E5F10) {
    const uint32_t game = kernel::R32(ctx.esp + 4);
    if (Ptr(game) && kernel::R32(game + 0x198) == kFirebirdType && !LoadedCar(kFirebirdType) && LoadedCar(kTaxiType)) {
        LOGR("etm: the player drives the taxi");
        kernel::W32(game + 0x198, kTaxiType);
    }
    __imp__sub_000E5F10(ctx, base);
}

namespace {
// Seats people by the type of the car they are in ([its definition + 0x20]). The taxi was never the player's, so it has no
// seat: they would sit on its roof. The Firebird's fits. (Both functions: cdecl (game, character, ...).)
void InTaxiSeats(X86Context& ctx, uint8_t* base, void (*seat)(X86Context& __restrict, uint8_t*)) {
    const uint32_t game = kernel::R32(ctx.esp + 4), who = kernel::R32(ctx.esp + 8);
    const uint32_t car = Ptr(who) && Ptr(game) && kernel::R32(game + 0x198) == kTaxiType ? kernel::R32(who + 0x3C4) : 0;
    const uint32_t kind = Ptr(car) ? kernel::R32(car + 0x154) : 0;
    const bool taxi = Ptr(kind) && kernel::R32(kind + 0x20) == kTaxiType;
    if (taxi) kernel::W32(kind + 0x20, kFirebirdType);
    seat(ctx, base);
    if (taxi) kernel::W32(kind + 0x20, kTaxiType);
}
}

// The camera of a car, cdecl (camera, ...): its actor [+0x164], the actor's car [+0x1A0]; [car + 0xDE9] is the driver's
// view, the game's choice until the car moves off. The taxi has no inside: no point to look from and black windows.
X86_FUNC(sub_001AF900) {
    const uint32_t camera = kernel::R32(ctx.esp + 4), actor = Ptr(camera) ? kernel::R32(camera + 0x164) : 0;
    const uint32_t kind = Ptr(actor) ? kernel::R32(actor + 0x154) : 0, car = Ptr(actor) ? kernel::R32(actor + 0x1A0) : 0;
    if (Ptr(kind) && Ptr(car) && kernel::R32(kind + 0x20) == kTaxiType) kernel::W32(car + 0xDE8, kernel::R32(car + 0xDE8) & ~0xFF00u);
    __imp__sub_001AF900(ctx, base);
}

// A save, opened: cdecl (raw save), eax = the profile or 0. Its character's slot is [+0x4C] + 0x214 * byte [+5] ([+4] of
// them); a slot's reached checkpoints are records with a level << 10 | checkpoint << 4 at [+8]. A missing one is made
// as the codes' own function does it (0x145060), less the part that copies the player's state.
X86_FUNC(sub_00145260) {
    __imp__sub_00145260(ctx, base);
    const uint32_t profile = ctx.eax, game = kernel::R32(kGame);
    if (!(etm_cheat_fighting || etm_cheat_bonus) || !Ptr(profile) || !Ptr(game)) return;
    const uint32_t counts = kernel::R32(profile + 4), who = counts >> 8 & 0xFF, slots = kernel::R32(profile + 0x4C);
    if (who >= (counts & 0xFF) || !Ptr(slots)) return;
    const X86Context saved = ctx;
    const uint32_t slot = slots + who * 0x214, def = kernel::CallGuest(ctx, 0x1D6CC0, {game, 0u, 0u, 0u});
    const auto add = [&](uint32_t level, uint32_t checkpoint) {
        const uint32_t id = level << 10 | checkpoint << 4;
        if (!def || kernel::CallGuest(ctx, 0x142210, {slot, 0u, id})) return;
        kernel::CallGuest(ctx, 0x142250, {slot, def, 0u, id});
        LOGR("etm: cheat: level %u checkpoint %u added to the opened save", level, checkpoint);
    };
    if (etm_cheat_fighting)
        for (uint32_t c : {11u, 12u, 19u, 20u, 21u, 22u, 23u}) add(0, c);
    if (etm_cheat_bonus) add(16, kernel::R16(slot + 0xA) & 3 ? 31 : 30);
    ctx = saved;
}

X86_FUNC(sub_0001BC20) { InTaxiSeats(ctx, base, __imp__sub_0001BC20); }
X86_FUNC(sub_00024110) { InTaxiSeats(ctx, base, __imp__sub_00024110); }

namespace {
using namespace app::launcher;
RegisterRow r_weapons("Cheats", Toggle("All weapons", &etm_cheat_weapons, "You carry every weapon. From the next level or checkpoint that loads."));
RegisterRow r_a("Cheats", Toggle("Infinite ammo", &etm_cheat_ammo, "Shots use no rounds. Shortcut Ctrl+F6."));
RegisterRow r_h("Cheats", Toggle("Infinite health", &etm_cheat_health, "Your health stays full. Shortcut Ctrl+F2."));
RegisterRow r_f("Cheats", Toggle("Infinite focus", &etm_cheat_focus, "Focus (bullet time) never runs out. Shortcut Ctrl+F4."));
RegisterRow r_ff("Cheats", Toggle("Recover focus fast", &etm_cheat_fast_focus, "Focus comes back at once when you stop using it, and much faster."));
RegisterRow r_i("Cheats", Toggle("Invisibility", &etm_cheat_invisible, "Enemies can't see you."));
RegisterRow r_s("Cheats", Toggle("Enemies can't hear", &etm_cheat_silent, "You make no noise. Enemies still notice you when they see or touch you."));
RegisterRow r_t("Cheats", Toggle("Turbo mode", &etm_cheat_turbo, "Everything moves at double speed while you play."));
RegisterRow r_g("Cheats", Toggle("Low gravity", &etm_cheat_gravity, "Jumps go higher and falls are slower."));
RegisterRow r_l("Cheats", Toggle("Faster Logos", &etm_cheat_logos, "The Logos, your ship in the last levels, flies faster. From the next level that loads."));
RegisterRow r_x("Cheats", Toggle("Taxi driving", &etm_cheat_taxi, "You drive a taxi in the driving levels. From the next level that loads."));
RegisterRow r_m("Cheats", Toggle("Multiplayer fighting", &etm_cheat_fighting,
                                 "With two controllers connected: load a saved game, then Multiplayer, left of the first level. "
                                 "A game saved while this is on keeps it."));
RegisterRow r_b("Cheats", Toggle("Bonus level", &etm_cheat_bonus,
                                 "Adds the bonus test level to your saved games: pick one under Load. "
                                 "A game saved while this is on keeps it."));
struct Defaults {
    Defaults() {
        AddResetter([] {
            for (const Cheat& c : kCheats) *c.on = false;
        });
    }
} g_defaults;
}  // namespace
