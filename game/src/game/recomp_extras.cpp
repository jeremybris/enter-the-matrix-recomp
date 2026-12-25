// LOCAL (ETM): three things ported from jeremybris/enter-the-matrix-recomp's Recomp menu.
//
// 1. Gunshot rumble (setting shot_rumble). The player's actor is at [0x386808], its weapon at [actor + 0x3E8], the
//    rounds in the weapon at [weapon + 0x60] (the number the HUD shows top right). Once a frame: when the same weapon
//    of the same actor has 1 to 5 rounds fewer than the frame before, a short pulse on both motors. It reads the game
//    only, so it works the same in every control scheme, and with the keyboard when a pad is on.
//
// 2. Frame rate (setting fps_cap, one for the game and for what is shown). The game's limiter 0x1FACB0 waits [0x33D734] vertical blanks since the one
//    counted in [0x3874C0] and steps the world by the rate in [0x376430] (float). At 60 that limiter is left alone, it
//    is the console's own rate. At any other the wait is done
//    here on the host's clock instead, the limiter is told its wait is served, and the rate each frame really had is
//    written to [0x376430], so the world keeps its speed. The front end asks for two blanks a frame and is written for
//    that pace, so it keeps it. The same rate also limits the frames shown (EtmPace, d3d8.cpp).
//    Measured on a 144 Hz screen, both releases, changed while playing: 30, 60, 90 and 120 are held exactly, 240, the
//    screen's rate and no limit give 144 with VSync on, and the world makes 60 steps a second at every rate.
//
// 3. HDR highlights (settings hdr_highlights, hdr_paper_white, hdr_peak): read by the Vulkan renderer's HDR10 pass.
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <thread>

#include "app/app.h"
#include "app/launcher_api.h"
#include "core/input.h"
#include "core/log.h"
#include "cpu/x86_ops.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"

X86_EXTERN_FUNC(__imp__sub_0013F390);

void EtmRecompMenuTick();  // recomp_menu.cpp
void EtmCheatsSync();      // cheats.cpp
bool EtmPlaying();         // keyboard.cpp
extern bool etm_cheat_turbo;  // cheats.cpp

bool etm_shot_rumble = true;
bool etm_hdr_highlights = false;   // sdk/runtime/gpu/vulkan.cpp
uint32_t etm_hdr_paper_white = 0;  // nits, 0 = Windows' SDR brightness
uint32_t etm_hdr_peak = 1000;      // nits

namespace {
constexpr uint32_t kPlayerActor = 0x386808, kActorWeapon = 0x3E8, kWeaponRounds = 0x60;
constexpr uint32_t kInterval = 0x33D734, kNominal = 0x376430, kBlanks = 0x38730C, kLast = 0x3874C0;
constexpr uint32_t kMeasured = 0x37643C;  // the rate the last frame had
constexpr uint32_t kNoLimit = 999;

bool Pointer(uint32_t p) { return p >= 0x10000 && p < 0x03FFF000 && !(p & 3); }
// A field of a game object, 0 when the object is gone. While a level loads, the game's pointers (the player's, for
// one) still name objects of the level before, whose memory it has given back: reading there is an access violation.
uint32_t Field(uint32_t object, uint32_t offset) {
    return Pointer(object) && mem::IsCommitted(object + offset) ? kernel::R32(object + offset) : 0;
}
bool Env(const char* name) {
    const char* v = std::getenv(name);
    return v && *v && std::strcmp(v, "0") != 0;
}

void ShotRumble() {
    static uint32_t last_actor = 0, last_weapon = 0, last_rounds = 0;
    const uint32_t actor = kernel::R32(kPlayerActor);
    const uint32_t weapon = Field(actor, kActorWeapon);
    if (!Pointer(weapon) || !mem::IsCommitted(weapon + kWeaponRounds)) {
        last_weapon = 0;
        return;
    }
    const uint32_t rounds = kernel::R32(weapon + kWeaponRounds);
    if (actor == last_actor && weapon == last_weapon && rounds < last_rounds && last_rounds - rounds <= 5 && last_rounds < 1000) {
        static const bool log = Env("ETM_SHOT_LOG") || Env("ETM_PAD_LOG");
        if (log) LOGR("etm: shot, rounds %u -> %u%s", last_rounds, rounds, etm_shot_rumble ? "" : " (shot rumble off)");
        if (etm_shot_rumble) input::Pulse(0, 0xC000, 0x6000, 130);
    }
    last_actor = actor;
    last_weapon = weapon;
    last_rounds = rounds;
}

// The rate to hold the game to: 0 the game's own limiter (60), kNoLimit none
uint32_t GameFps() {
    static const char* env = std::getenv("ETM_GAME_FPS");
    if (env && *env) return uint32_t(std::atoi(env));
    const uint32_t cap = app::FrameRateLimit();
    if (!cap) return app::Get().fps_cap ? 0 : kNoLimit;  // the screen's rate, not known: the game's own
    return cap >= 59 && cap <= 61 ? 0 : cap;
}

// ETM_SPEED_PROBE=1: once a second, the frames and the world's steps ([[0x3746E0] + 0x1658]); the steps should be 60
// at any frame rate
void SpeedProbe(std::chrono::steady_clock::time_point now) {
    static const bool on = Env("ETM_SPEED_PROBE");
    if (!on) return;
    static std::chrono::steady_clock::time_point since = now;
    static uint32_t frames = 0, steps_then = 0;
    frames++;
    if (now - since < std::chrono::seconds(1)) return;
    const uint32_t world = kernel::R32(0x3746E0);
    const uint32_t steps = Field(world, 0x1658);
    uint32_t bits = kernel::R32(kNominal);
    float nominal;
    std::memcpy(&nominal, &bits, 4);
    const double secs = std::chrono::duration<double>(now - since).count();
    LOGR("etm: speed probe: %u frames, %u steps, interval %u, rate %.1f, %.3f s, shown %.1f", frames, steps - steps_then,
         kernel::R32(kInterval), double(nominal), secs, app::ReadLiveStats().shown);
    since = now;
    frames = 0;
    steps_then = steps;
}

// ETM_FPS_SCRIPT="50:4:30v,60v,1v,0n": from 50 s on, a new fps_cap setting every 4 s, with VSync (v) or without (n)
void FpsScript(std::chrono::steady_clock::time_point now) {
    static const char* script = std::getenv("ETM_FPS_SCRIPT");
    if (!script || !*script) return;
    static const auto start = now;
    static double due = std::strtod(script, const_cast<char**>(&script)), every = std::strtod(script + 1, const_cast<char**>(&script));
    if (std::chrono::duration<double>(now - start).count() < due || (*script != ':' && *script != ',')) return;
    due += every;
    char* end;
    app::Get().fps_cap = uint32_t(std::strtoul(script + 1, &end, 10));
    app::Get().vsync = *end == 'v';
    script = *end ? end + 1 : end;
    LOGR("etm: fps script: fps_cap %u, vsync %d, limit %u", app::Get().fps_cap, int(app::Get().vsync), app::FrameRateLimit());
}

// true: the frame's wait was done here
bool GameFrameRate() {
    using Clock = std::chrono::steady_clock;
    static Clock::time_point next{}, prev{};
    static uint32_t wrote = 0, saved = 0;
    uint32_t cap = GameFps();
    if (!cap) {
        if (wrote) {  // coming back from another rate
            if (kernel::R32(kNominal) == wrote) kernel::W32(kNominal, saved);
            wrote = 0;
        }
        next = prev = {};
        SpeedProbe(Clock::now());
        return false;
    }
    uint32_t interval = kernel::R32(kInterval);
    if (!interval) interval = 1;
    if (interval > 1 && cap > 60 / interval) cap = 60 / interval;

    Clock::time_point now = Clock::now();
    if (cap < kNoLimit) {
        const auto period = std::chrono::nanoseconds(1000000000ll / cap);
        if (next == Clock::time_point{} || now > next + 4 * period) next = now;  // first frame, or too far behind
        while (now < next) {
            const auto left = next - now;
            if (left > std::chrono::milliseconds(2)) std::this_thread::sleep_for(left - std::chrono::microseconds(1500));
            else std::this_thread::yield();
            now = Clock::now();
        }
        next += period;
    }
    // This frame's rate. One within a few percent of the cap counts as the cap: frames are on the cap's grid, so the
    // small errors cancel.
    if (prev != Clock::time_point{} && now > prev) {
        double rate = 1e9 / double(std::chrono::duration_cast<std::chrono::nanoseconds>(now - prev).count());
        if (rate < 10.0) rate = 10.0;
        if (rate > 1000.0) rate = 1000.0;
        if (cap < kNoLimit && rate > cap * 0.9 && rate < cap * 1.1) rate = cap;
        if (!wrote || kernel::R32(kNominal) != wrote) saved = kernel::R32(kNominal);  // the game's own, to put back
        const float f = float(rate);
        std::memcpy(&wrote, &f, 4);
        kernel::W32(kNominal, wrote);
    }
    prev = now;
    SpeedProbe(now);
    kernel::W32(kLast, kernel::R32(kBlanks) - interval);
    return true;
}
}  // namespace

// Once a frame on the game's thread, from the limiter's hook (hooks.cpp). True: the limiter's wait is already served.
bool EtmFrameTick() {
    ShotRumble();
    FpsScript(std::chrono::steady_clock::now());
    EtmRecompMenuTick();
    EtmCheatsSync();
    return GameFrameRate();
}

// How many steps the world takes this frame, cdecl (first frame, out: rounds): 60 / the rate. Turbo cheat: told of half the
// rate, here only, it answers what it does at half the frames, so the world goes twice as far. (The rate itself must stay:
// below 31 the main loop waits for a frame of 1/30 s, 0x14053F.)
X86_FUNC(sub_0013F390) {
    if (!etm_cheat_turbo || !EtmPlaying()) return __imp__sub_0013F390(ctx, base);
    const uint32_t at[2] = {kNominal, kMeasured};
    uint32_t own[2];
    for (int i = 0; i < 2; i++) {
        own[i] = kernel::R32(at[i]);
        float rate;
        std::memcpy(&rate, &own[i], 4);
        rate /= 2;
        uint32_t half;
        std::memcpy(&half, &rate, 4);
        kernel::W32(at[i], half);
    }
    __imp__sub_0013F390(ctx, base);
    for (int i = 0; i < 2; i++) kernel::W32(at[i], own[i]);
}

namespace {
using namespace app::launcher;
std::string Paper(uint32_t v) { return v ? std::to_string(v) + " nits" : "As Windows"; }
std::string Nits(uint32_t v) { return std::to_string(v) + " nits"; }

RegisterRow r_shot("Controls", Toggle("Gunshot rumble", &etm_shot_rumble,
                                      "A short pulse each time you fire, in every control scheme. Rumble strength applies."));
RegisterRow r_hdr("Display", Toggle("HDR highlights", &etm_hdr_highlights,
                                    "With Windows HDR on and the Vulkan renderer: the brightest parts of the picture are "
                                    "stretched up to the peak brightness. Off: shown as Windows shows SDR."));
RegisterRow r_paper("Display", Steps("HDR paper white", &etm_hdr_paper_white,
                                     {0, 80, 100, 120, 140, 160, 180, 200, 220, 240, 260, 280, 300, 350, 400, 450, 500}, Paper,
                                     "How bright the game's white is with HDR highlights on. As Windows: its SDR brightness."));
RegisterRow r_peak("Display", Steps("HDR peak brightness", &etm_hdr_peak, Range(400, 2000, 100), Nits,
                                    "How bright highlights get with HDR highlights on. Set it to your screen's peak."));
struct Defaults {
    Defaults() {
        AddResetter([] {
            etm_shot_rumble = true;
            etm_hdr_highlights = false;
            etm_hdr_paper_white = 0;
            etm_hdr_peak = 1000;
        });
    }
} g_defaults;
}  // namespace
