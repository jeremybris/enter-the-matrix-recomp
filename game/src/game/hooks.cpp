// Hooks for default.xbe (Enter the Matrix). A strong definition replaces the recompiled function at that address.
#include "core/log.h"
#include "xdk/hle.h"

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>

#include "cpu/x86_ops.h"
#include "kernel/kernel.h"

X86_EXTERN_FUNC(__imp__sub_001FACB0);
X86_EXTERN_FUNC(__imp__sub_0010F9A0);
X86_EXTERN_FUNC(__imp__sub_00156740);
bool EtmFrameTick();  // LOCAL (ETM): recomp_extras.cpp

extern thread_local bool g_etm_no_vblank_wait;

namespace {
// set on the loading screen's thread while ETM_FIX_LOADSCREEN is on
thread_local bool t_load_screen = false;
}

// D3DDevice_IsBusy reads GPU registers that do not exist here. The loading screen thread (0x2105A0) asks before each
// frame and skips the frame when busy. It draws inside the critical section 0x3988B8, which the main thread needs for
// every resource it frees, so drawing at every vblank makes a level load take tens of seconds. LOCAL (ETM): report
// busy to that one caller except every ETM_LOADSCREEN_MS. Its other caller (0x2226C5) spins while busy: always 0.
HLE_STDCALL(D3DDevice_IsBusy, 0) {
    static const bool on = [] {
        const char* v = std::getenv("ETM_FIX_LOADSCREEN");
        return !v || std::strcmp(v, "0") != 0;
    }();
    static const int interval = [] {
        const char* v = std::getenv("ETM_LOADSCREEN_MS");
        return v && *v ? std::atoi(v) : 50;
    }();
    if (!on || kernel::R32(ctx.esp) != 0x2105E2) return 0;
    // LOCAL (ETM): item13: one line per loading screen thread; two close together = the screen ran twice
    if (!t_load_screen) LOGR("etm: loading screen thread started (item13)");
    t_load_screen = true;
    g_etm_no_vblank_wait = true;
    static std::chrono::steady_clock::time_point last;  // one screen thread at a time
    auto now = std::chrono::steady_clock::now();
    if (now - last >= std::chrono::milliseconds(interval)) {
        last = now;
        return 0;
    }
    // the section is not held here; without this the title's Sleep(0) loop spins a core
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
    return 1;
}

// The front end [0x37C820] is freed on the way into a level (0x156740), and only then forgotten, while the loading
// screen's thread still asks it things (0x111D94). Freed memory is really gone here, so that crashed now and then. From
// before the free, the answer is what the loading screen makes of no front end.
namespace {
std::mutex g_front_end_lock;
bool g_front_end_closing = false;
}

X86_FUNC(sub_00156740) {
    {
        std::lock_guard lock(g_front_end_lock);
        g_front_end_closing = true;
    }
    __imp__sub_00156740(ctx, base);
    std::lock_guard lock(g_front_end_lock);
    g_front_end_closing = false;
}

// thiscall (front end + 0xC94): [ecx + 0x5478]
X86_FUNC(sub_0010F9A0) {
    std::lock_guard lock(g_front_end_lock);
    if (!g_front_end_closing && kernel::R32(0x37C820) + 0xC94 == ctx.ecx) return __imp__sub_0010F9A0(ctx, base);
    ctx.eax = 1;
    ctx.esp += 4;
}

// Flip: waits [0x33D734] vertical blanks since the last one, then swaps. On the loading screen's thread that wait is
// inside the section, so mark it already served. BlockUntilVerticalBlank must also return at once (d3d8.cpp).
X86_FUNC(sub_001FACB0) {
    if (t_load_screen) kernel::W32(0x3874C0, kernel::R32(0x38730C) - kernel::R32(0x33D734));
    // LOCAL (ETM): gunshot rumble, the Recomp row, the game frame rate. With a rate chosen the wait is done there on the
    // host's clock, so the limiter's is served and this thread's other vertical blank waits return at once (d3d8.cpp).
    else g_etm_no_vblank_wait = EtmFrameTick();
    __imp__sub_001FACB0(ctx, base);
}

// D3DDevice_UpdateOverlay (0x2FD770; surface, src rect, dst rect, colour key on, key) writes the overlay registers through
// device + 0x51C, which has no GPU behind it. Keep its bookkeeping: GetOverlayUpdateStatus (0x2FD990) compares
// device + 0x1FE0 with the vertical blank count. Drawing the overlay itself is not done yet.
HLE_STDCALL(D3DDevice_UpdateOverlay, 5) {
    LOG_FIRST(4, "etm: UpdateOverlay surface %08X", a[0]);
    kernel::W32(0x313E00 + 0x1FE0, kernel::R32(0x313E00 + 0x19B8));
    kernel::W32(0x313E00 + 0x17F0, a[0]);
    return 0;
}
