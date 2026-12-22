// LOCAL (ETM): three controller schemes, setting control_scheme, launcher Controls > "Control scheme".
//   0 Original   the console's controls: nothing here or in camera.cpp touches the pad
//   1 Modern 1   ported from jeremybris/enter-the-matrix-recomp ("Modern Controls"):
//                  right trigger fires, left bumper is what the right trigger was (hold to strafe and target),
//                  right bumper is the other bumper's button;
//                  left stick X sidesteps, right stick X turns, right stick pushed up or down looks around
//   2 Modern 2   this port's own free camera and camera-relative movement (camera.cpp), as before this setting existed
//
// Modern 1, the pad half (EtmSchemePad): the game's left stick X is given the pad's right stick X, so the right stick
// turns. The pad's own left stick X is kept back for the sidestep below. The right stick reaches the game only in a
// "look" state, which starts when it is pushed mostly up or down and lasts until it is let go.
//
// Modern 1, the sidestep half (EtmSchemeInput): 0x193190 turns the stick and the buttons into the conditions the
// animation scripts act on. In Controller Config C ([0x377008] == 2) two analogue actions, 0xE and 0xB, are a sidestep
// to the right and to the left that works along with the stick's own walking and turning. For the length of the one
// call the game is shown that config with the kept-back axis laid on those two actions; the player's own choice is put
// back. Where the game steers by the stick's direction instead of turning (argument 7 or 11 set, or level type 7), the
// axis is given back to it as the left stick's own (actions 0x11 and 0x13).
// Arguments on the guest stack: [esp+4] the controls object, [esp+0x1C] argument 7, [esp+0x20] and [esp+0x24] the two
// headings whose difference decides whether the game mirrors the stick, [esp+0x2C] argument 11.
#include "control_scheme.h"

#include <atomic>
#include <cstdlib>
#include <cstring>

#include "app/app.h"
#include "app/launcher_api.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"

X86_EXTERN_FUNC(__imp__sub_00193190);
extern bool etm_free_camera;  // camera.cpp
extern bool etm_game_loaded;  // keyboard.cpp

uint32_t etm_control_scheme = 1;

namespace {
constexpr uint32_t kScheme = 0x377008;     // the game's Controller Config (0 A, 1 B, 2 C)
constexpr uint32_t kOwnValues = 0x39805C;  // nonzero: the action values are in the controls object
constexpr uint32_t kPadValues = 0x373840;  // else: four pads, 0x2A0 apart
constexpr uint32_t kPadStride = 0x2A0;
constexpr uint32_t kThreshold = 0x373688;  // per action: where it starts to count
constexpr uint32_t kFull = 0x373758;       // per action: its full value
constexpr uint32_t kStrafeLeft = 0x0B, kStrafeRight = 0x0E, kStickRight = 0x11, kStickLeft = 0x13;
constexpr float kDeadZone = 0.24f;

std::atomic<int> g_strafe[4];

float ReadF(uint32_t va) {
    const uint32_t v = kernel::R32(va);
    float f;
    std::memcpy(&f, &v, 4);
    return f;
}

struct Laid {
    uint32_t addr[4] = {}, old[4] = {};
    int n = 0;
    // shows the game v (0..1) for an action, on every pad it would look at
    bool Put(uint32_t self, uint32_t action, float v) {
        const int32_t threshold = int32_t(kernel::R32(kThreshold + action * 4));
        const int32_t full = int32_t(kernel::R32(kFull + action * 4));
        if (full <= threshold || threshold < 0) return false;
        const uint32_t raw = v > 0.0f ? uint32_t(threshold + 1 + int32_t(v * float(full - threshold - 1))) : 0u;
        if (kernel::R32(kOwnValues) & 0xFF) {
            addr[0] = self + 0x18 + action * 4;
            n = 1;
        } else {
            for (int i = 0; i < 4; i++) addr[i] = kPadValues + uint32_t(i) * kPadStride + action * 4;
            n = 4;
        }
        for (int i = 0; i < n; i++) {
            old[i] = kernel::R32(addr[i]);
            kernel::W32(addr[i], i == 0 ? raw : 0u);
        }
        return true;
    }
    ~Laid() {
        for (int i = 0; i < n; i++) kernel::W32(addr[i], old[i]);
    }
};
}  // namespace

uint32_t EtmControlScheme() {
    static const char* env = std::getenv("ETM_CONTROL_SCHEME");
    if (env && *env >= '0' && *env <= '2') return uint32_t(*env - '0');
    return etm_control_scheme > 2 ? 2 : etm_control_scheme;
}

bool EtmFreeCameraOn() { return EtmControlScheme() == 2 && etm_free_camera; }

void EtmSchemePad(int port, input::Pad& p) {
    if (port < 0 || port > 3) return;
    static bool look[4] = {};
    // the launcher reads pads before the game is in memory, and takes the pad while it is open over the game
    if (EtmControlScheme() != 1 || !etm_game_loaded || app::LauncherOverGame()) {
        g_strafe[port].store(0, std::memory_order_relaxed);
        look[port] = false;
        return;
    }
    // analog: 4 black (right bumper), 5 white (left bumper), 7 right trigger
    const uint8_t black = p.analog[4], white = p.analog[5], trigger = p.analog[7];
    p.analog[4] = trigger;
    p.analog[7] = white;
    p.analog[5] = black;

    g_strafe[port].store(p.lx, std::memory_order_relaxed);
    const int rx = std::abs(int(p.rx)), ry = std::abs(int(p.ry));
    look[port] = look[port] ? (rx > 8000 || ry > 8000) : (ry > 20000 && ry > rx);
    if (look[port]) {
        p.lx = 0;
    } else {
        p.lx = p.rx;
        p.rx = p.ry = 0;
    }
}

namespace {
void Input(X86Context& ctx, uint8_t* base, bool player_one) {
    float s = player_one && EtmControlScheme() == 1 ? float(g_strafe[0].load(std::memory_order_relaxed)) / 32767.0f : 0.0f;
    if (s > -kDeadZone && s < kDeadZone) {
        __imp__sub_00193190(ctx, base);
        return;
    }
    s = s > 0.0f ? (s - kDeadZone) / (1.0f - kDeadZone) : (s + kDeadZone) / (1.0f - kDeadZone);
    if (s > 1.0f) s = 1.0f;
    if (s < -1.0f) s = -1.0f;

    const uint32_t self = kernel::R32(ctx.esp + 4);
    const uint32_t arg7 = kernel::R32(ctx.esp + 0x1C), arg11 = kernel::R32(ctx.esp + 0x2C) & 0xFF;
    float diff = ReadF(ctx.esp + 0x20) - ReadF(ctx.esp + 0x24);
    const uint32_t level = kernel::R32(0x376FD0);
    const bool steer = arg7 || arg11 || (level >= 0x10000 && level < 0x03FFF000 && !(level & 3) && mem::IsCommitted(level + 0xF8) && kernel::R32(level + 0xF8) == 7);
    if (steer) {
        Laid right, left;
        if (right.Put(self, kStickRight, s > 0.0f ? s : 0.0f)) left.Put(self, kStickLeft, s < 0.0f ? -s : 0.0f);
        __imp__sub_00193190(ctx, base);
        return;
    }
    // The game walks and turns the other way round when the character faces the camera (it takes -1, 1 or -1 by the
    // quarter the difference of the headings falls in); the sidestep follows.
    const float turn = ReadF(0x326720), c1 = ReadF(0x32D244), c2 = ReadF(0x32DFC8);
    if (turn > 1.0f && diff > -100000.0f && diff < 100000.0f) {
        while (diff > turn) diff -= turn;
        while (diff < 0.0f) diff += turn;
        const int quarter = -int((diff + c1) * c2);
        if (quarter == 0 || quarter == 2) s = -s;
    }
    Laid right, left;
    if (right.Put(self, kStrafeRight, s > 0.0f ? s : 0.0f) && left.Put(self, kStrafeLeft, s < 0.0f ? -s : 0.0f)) {
        const uint32_t before = kernel::R32(kScheme);
        kernel::W32(kScheme, 2);
        __imp__sub_00193190(ctx, base);
        kernel::W32(kScheme, before);
        return;
    }
    __imp__sub_00193190(ctx, base);
}
}  // namespace

void EtmSchemeInput(X86Context& ctx, uint8_t* base, bool player_one) {
    const uint32_t bits_va = kernel::R32(ctx.esp + 8);
    Input(ctx, base, player_one);
    // ETM_PAD_LOG=1: each change of the game's sidestep conditions under Modern 1
    static const bool log = std::getenv("ETM_PAD_LOG") != nullptr;
    if (!log || !player_one || EtmControlScheme() != 1) return;
    static uint32_t last = 0;
    static int lines = 0;
    const uint32_t now = kernel::R32(bits_va) & (0x4 | 0x8);
    if (now == last || lines++ > 400) return;
    last = now;
    LOGR("etm: Modern 1:%s%s%s (left stick x %d)", now & 4 ? " strafe-left" : "", now & 8 ? " strafe-right" : "", now ? "" : " no sidestep",
         g_strafe[0].load(std::memory_order_relaxed));
}

namespace {
using namespace app::launcher;
RegisterRow r_scheme("Controls", Choice("Control scheme", &etm_control_scheme, {"Original", "Modern 1", "Modern 2"},
                                        "Original: the console's controls, untouched. Modern 1: right trigger fires, left "
                                        "stick sidesteps, right stick turns and looks. Modern 2: free camera on the right "
                                        "stick and camera-relative movement (the Free camera and Free movement settings)."));
struct Defaults {
    Defaults() {
        AddResetter([] { etm_control_scheme = 1; });
    }
} g_defaults;
}  // namespace
