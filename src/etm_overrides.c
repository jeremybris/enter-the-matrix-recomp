/**
 * Enter the Matrix - hand-written replacements for recompiled functions.
 *
 * Every function defined here replaces the generated body of the same name.
 * regen.ps1 passes this file to the recompiler (--exclude-manual) so the
 * generated copy is skipped and this one links instead.
 *
 * Convention: a function is entered with its guest return address on top of
 * the guest stack. Pop it (esp += 4, plus any stdcall argument bytes) before
 * returning, exactly as the generated code does for `ret`.
 */

#define RECOMP_GENERATED_CODE
#include "recomp/gen/recomp_funcs.h"

#include <stdio.h>
#include <stdlib.h>

/* Win32 without <windows.h>: recomp_funcs.h and windows.h do not mix well.
 * On Linux the same calls come from the toolkit's platform layer
 * (platform/win32_compat.h), restated here for the same reason. */
#ifdef _WIN32
#define ETM_WINAPI(ret) __declspec(dllimport) ret __stdcall
#define ETM_STDCALL __stdcall
typedef unsigned long etm_dword;
#else
#define ETM_WINAPI(ret) ret
#define ETM_STDCALL
typedef uint32_t etm_dword;
#endif
ETM_WINAPI(void) Sleep(etm_dword ms);
ETM_WINAPI(unsigned long long) GetTickCount64(void);

void nv2a_pb_set_semaphore_target(uint32_t guest_va);   /* nv2a_backend.h */

/* ── Direct3D (XDK 5344, D3D8LTCG) ────────────────────────────────────── */

#define D3D_DEVICE_PTR   0x00315E78u   /* global: pointer to the D3D device */
#define DEV_FENCE_NEWEST 0x2Cu         /* newest fence D3D has issued */
#define DEV_SEMAPHORE    0x30u         /* pointer to the GPU's "done up to" word */

/* D3D's fence wait (BlockOnTime): stdcall (fence, flags), ret 8.
 *
 * The original compares the fence with the word the GPU writes through
 * BACK_END_WRITE_SEMAPHORE_RELEASE and spins until it catches up. The
 * pushbuffer executor is the GPU here, so tell it where that word lives and
 * wait on it, bounded so a lost release costs a hitch and not a hang.
 *
 * Like the original, kick off the pushbuffer first when the fence waited on is
 * the newest one: its release has not been submitted yet. */
void sub_002FDE30(void)
{
    static uint32_t s_sem_va;
    uint32_t fence = MEM32(esp + 4);
    uint32_t dev = MEM32(D3D_DEVICE_PTR);
    uint32_t sem_va = MEM32(dev + DEV_SEMAPHORE);
    uint32_t newest = MEM32(dev + DEV_FENCE_NEWEST);

    if (sem_va != s_sem_va) {
        s_sem_va = sem_va;
        nv2a_pb_set_semaphore_target(sem_va);
        fprintf(stderr, "[D3D] GPU semaphore at 0x%08X\n", sem_va);
    }

    if (newest - fence < newest - MEM32(sem_va)) {
        unsigned long long deadline;

        if (fence == newest) {
            uint32_t saved_esi = esi;
            esi = dev;
            PUSH32(esp, 0);
            PUSH32(esp, 0x002FDE64u);
            sub_002FDC00();             /* KickOff; stdcall, pops its argument */
            esi = saved_esi;
        }

        deadline = GetTickCount64() + 250;
        for (;;) {
            newest = MEM32(dev + DEV_FENCE_NEWEST);
            if (newest - fence >= newest - MEM32(sem_va))
                break;
            if (GetTickCount64() > deadline) {
                static int s_warned;
                if (s_warned < 20) {
                    s_warned++;
                    fprintf(stderr, "[D3D] fence wait timed out: fence=%08X "
                                    "newest=%08X gpu=%08X\n",
                            fence, newest, MEM32(sem_va));
                }
                break;
            }
            Sleep(0);
        }
    }

    esp += 12; /* return address + 2 arguments */
}

/* ── XAPI ──────────────────────────────────────────────────────────────── */

/* XAPI startup: verify the retail disc is in the DVD drive.
 *
 * Sends MODE SENSE page 0x3E and READ DVD STRUCTURE (0xAD) to \Device\CdRom0
 * and validates the security sector; on failure the caller reboots to the
 * dashboard through HalReturnToFirmware. There is no drive here -- the game
 * runs from files extracted from the user's own disc -- so report success.
 * cdecl, no arguments, returns NTSTATUS in eax. */
void sub_002837B4(void)
{
    eax = 0; /* STATUS_SUCCESS */
    esp += 4;
}

/* ?? Recomp settings (host menu, src/video/recomp_menu.h) ??????????????????? */

/* recomp_menu.h, restated: it cannot be included here either. */
typedef struct { int scale, widescreen, fullscreen, hdr, paper_nits, peak_nits, skip_intro, fps_cap, language, modern_controls; } RecompSettings;
const RecompSettings *recomp_settings(void);
void recomp_menu_open(void);
int  recomp_menu_active(void);
ETM_WINAPI(void *) CreateThread(void *, size_t, etm_dword (ETM_STDCALL *)(void *),
                                void *, etm_dword, etm_dword *);

#define FE_PTR          0x0037C820u    /* global: the front-end object */
#define FE_SCREEN       0x20u          /* which screen; Options is FE_SCREEN_OPTIONS */
#define FE_STATE        0x24u          /* 1: the Options list is live */
#ifdef ETM_REV0
#define FE_SCREEN_OPTIONS 7u           /* seen in the running game, as 8 was in Rev 1 */
#define FE_OPTIONS_PICK 0xC8Cu         /* row last accepted on Options */
#define FE_INTRO_STEP   0x6428u        /* which logo movie the first screen is on */
#else
#define FE_SCREEN_OPTIONS 8u
#define FE_OPTIONS_PICK 0xC90u         /* row last accepted on Options */
#define FE_INTRO_STEP   0x642Cu        /* which logo movie the first screen is on */
#endif
#define SET_WIDESCREEN  0x00376FDCu    /* settings: widescreen (HUD layout) */
#define OPTIONS_SELECT_RET 0x00157B9Fu /* Options builder, after its Select */

/* The Options screen has four rows (Controller, Audio, Video, Credits) and
 * accepts any row: one past the fourth does nothing but record itself in
 * FE_OPTIONS_PICK. A fifth row is added below, and this thread turns that
 * record into the host's menu. 5 instead of 4 marks it handled; the list
 * clamps it back to the fifth row, so the cursor stays there.
 *
 * It also keeps the game's own widescreen word on the host's setting: a
 * loaded save writes it back. */
static etm_dword ETM_STDCALL recomp_watch(void *unused)
{
    (void)unused;
    for (;;) {
        uint32_t fe = MEM32(FE_PTR);
        uint32_t wide = recomp_settings()->widescreen ? 1u : 0u;

        if (fe && MEM32(fe + FE_SCREEN) == FE_SCREEN_OPTIONS && MEM32(fe + FE_STATE) == 1
            && MEM32(fe + FE_OPTIONS_PICK) == 4) {
            MEM32(fe + FE_OPTIONS_PICK) = 5;
            recomp_menu_open();
        }
        if (MEM32(SET_WIDESCREEN) != wide)
            MEM32(SET_WIDESCREEN) = wide;
        Sleep(10);
    }
}

static void recomp_watch_start(void)
{
    static int started;
    if (!started) {
        started = 1;
        CreateThread(0, 0, recomp_watch, 0, 0, 0);
    }
}

/* -- Frame-rate cap (Recomp menu) ------------------------------------------ */

uint64_t xbox_HostNowNs(void);          /* platform/host_time.h */
void xbox_HostSleepNs(uint64_t ns);
const RecompSettings *recomp_settings(void);

#define FR_INTERVAL 0x0033D734u   /* vertical blanks the limiter waits per frame */
#define FR_NOMINAL  0x00376430u   /* float: the rate the game steps some clocks by */
#define FR_VBLANKS  0x0038730Cu   /* vertical blanks counted so far */
#define FR_LAST     0x003874C0u   /* that count at the last frame */

/* -- Quit from the pause menu ------------------------------------------------ */

void recomp_exit_hook_run(const char *reason);  /* recomp_exit_hook.h */
ETM_WINAPI(void) ExitProcess(unsigned int code);

#define GAME_MODE     0x00376550u   /* 2 in a level, 1 in the front end */
#define GAME_FLAGS    0x0037649Cu
#define GF_PAUSED     1u            /* the pause menu is up */
#define GF_LEAVE      2u            /* the level is being left */

/* Pause > Quit > "Are you sure?" > Yes sets GF_LEAVE with the pause menu
 * still up, and the game then unloads the level and builds the front end.
 * On a console that is as far out as a game can go; here the player expects
 * the program to close, so it does, the way closing the window does. Leaving
 * a level any other way (finishing it, say) happens with the menu down.
 * Called once a frame, from the frame limiter's wait below. */
/* A kick in the controller when the player's gun fires.
 *
 * The game drives the rumble motors itself but not for a shot. A shot is seen
 * the way the player sees it: the number of rounds in the weapon, the first
 * number under the weapon's picture, going down. PLAYER_ACTOR points at the
 * player's character; the weapon in hand is at +0x3E8 of that and its rounds
 * at +0x60 of the weapon (sub_00105500, the firing code, counts them down
 * there). A count that drops by a few with the same weapon in the same hands
 * is a shot or a burst; anything else (a reload, a new weapon, a new level)
 * only resets what is remembered. Checked once a frame. */
#ifndef ETM_REV0
#define PLAYER_ACTOR   0x00386808u
#else
/* Nothing in the code names this one, so tools/revmap.py cannot place it. It
 * is 0x380 into an object the code does name, which is at 0x003A7A08 in the
 * first release; in the running game that word points at the player and the
 * rounds found from it are the ones on screen. */
#define PLAYER_ACTOR   0x003A7D88u
#endif
#define ACTOR_WEAPON   0x3E8u
#define WEAPON_ROUNDS  0x60u
void xbox_InputRumblePulse(unsigned left, unsigned right, unsigned ms);

static int guest_ptr_ok(uint32_t p)
{
    return p >= 0x00010000u && p < 0x03FFF000u && !(p & 3u);
}

static void shot_rumble(void)
{
    static uint32_t last_actor, last_weapon, last_rounds;
#ifdef PLAYER_ACTOR
    uint32_t actor = MEM32(PLAYER_ACTOR), weapon, rounds;

    if (!guest_ptr_ok(actor)) {
        last_weapon = 0;
        return;
    }
    weapon = MEM32(actor + ACTOR_WEAPON);
    if (!guest_ptr_ok(weapon)) {
        last_weapon = 0;
        return;
    }
    rounds = MEM32(weapon + WEAPON_ROUNDS);
    if (actor == last_actor && weapon == last_weapon
        && rounds < last_rounds && last_rounds - rounds <= 5u && last_rounds < 1000u) {
        if (getenv("RECOMP_SHOT_LOG"))
            fprintf(stderr, "[SHOT] rounds %u -> %u\n", last_rounds, rounds);
        xbox_InputRumblePulse(0xC000u, 0x6000u, 130u);
    }
    last_actor = actor; last_weapon = weapon; last_rounds = rounds;
#endif
}

static void quit_check(void)
{
    if (MEM32(GAME_MODE) == 2 && (MEM32(GAME_FLAGS) & (GF_PAUSED | GF_LEAVE)) == (GF_PAUSED | GF_LEAVE)) {
        fprintf(stderr, "[etm] Quit chosen in the pause menu: closing\n");
        fflush(stderr);
        recomp_exit_hook_run("quit");
        ExitProcess(0);
    }
}

/* RECOMP_SPEED_PROBE=1: once a second, how many frames were waited for and
 * how many steps the world took (its step count is at [0x3746E0] + 0x1658).
 * The steps should be 60 at any frame rate. speedtest.ps1 reads this. */
static void speed_probe(uint64_t now)
{
    static int on = -1, frames;
    static uint64_t t0;
    static uint32_t step0;

    if (on < 0) {
        const char *e = getenv("RECOMP_SPEED_PROBE");
        on = e && *e == '1';
    }
    if (!on)
        return;
    frames++;
    if (!t0)
        t0 = now;
    if (now - t0 >= 1000000000ull) {
        uint32_t g = MEM32(0x3746E0);   /* not a pointer until a level is up */
        uint32_t step = g >= 0x10000u && g < 0x03F00000u ? MEM32(g + 0x1658) : 0;
        fprintf(stderr, "[speed] frames %d steps %u interval %u rate %.1f\n",
                frames, step - step0, MEM32(FR_INTERVAL), MEMF(FR_NOMINAL));
        step0 = step;
        frames = 0;
        t0 = now;
    }
}

/* Direct3D's wait for a vertical blank. Its one caller is the game's frame
 * limiter (sub_001FACB0), which repeats it until FR_INTERVAL blanks have
 * passed since the last frame -- one in play, so 60 frames a second -- and
 * then takes the frame's rate as FR_NOMINAL when exactly that many passed,
 * half of it for twice as many, and from its own stopwatch for anything else.
 *
 * The game steps its world 60 times a second: each frame it runs
 * 60 / FR_NOMINAL steps (sub_0013F390, which carries the fraction over), and
 * one more whenever the rate it measured is below FR_NOMINAL.
 *
 * At the menu's Original this is the original. At a cap the frame is paced
 * on the host's clock instead. FR_NOMINAL is then this frame's own rate, so
 * the steps add up to real time at any frame rate, and the limiter is shown
 * exactly FR_INTERVAL blanks, so it takes the measured rate to be the same
 * and never adds the extra step. cdecl, no arguments. */
void sub_002F8D30(void)
{
    static uint64_t next_ns, prev_ns;
    static uint32_t wrote, saved;
    double rate = 0.0;
    int cap = recomp_settings()->fps_cap;
    uint64_t now;
    uint32_t interval;

    quit_check();
    shot_rumble();
    if (cap == 0) {
        uint32_t dev = MEM32(D3D_DEVICE_PTR);

        if (wrote) {                    /* coming back from another cap */
            if (MEM32(FR_NOMINAL) == wrote)
                MEM32(FR_NOMINAL) = saved;
            wrote = 0;
        }
        next_ns = prev_ns = 0;
        speed_probe(xbox_HostNowNs());
        /* KeWaitForSingleObject(&dev->vblank_event, 6, 1, FALSE, NULL), the
         * event's state cleared first. */
        { uint32_t _icall_esp = g_esp;
        PUSH32(esp, 0);
        PUSH32(esp, 0);
        PUSH32(esp, 1);
        MEM32(dev + 0x1990) = 0;
        PUSH32(esp, 6);
        PUSH32(esp, dev + 0x198C);
        { uint32_t _icall_target = MEM32(0x31F4EC); PUSH32(esp, 0x002F8D53u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x002F8D4Du); }
        }
        esp += 4;
        return;
    }

    /* The front end asks for two blanks a frame and is written for that
     * pace, so it keeps it: the cap is for play. */
    interval = MEM32(FR_INTERVAL);
    if (!interval)
        interval = 1;
    if (interval > 1 && (cap < 0 || cap > (int)(60 / interval)))
        cap = (int)(60 / interval);

    now = xbox_HostNowNs();
    if (cap > 0) {
        uint64_t period = 1000000000ull / (uint64_t)cap;

        if (!next_ns || now > next_ns + 4 * period)
            next_ns = now;              /* first frame, or too far behind to catch up */
        while (now < next_ns) {
            uint64_t left = next_ns - now;
            if (left > 2000000ull)
                xbox_HostSleepNs(left - 1500000ull);
            else
                Sleep(0);
            now = xbox_HostNowNs();
        }
        next_ns += period;
    }

    /* This frame's rate. A frame within a few percent of the cap counts as
     * the cap: frames are on the cap's grid, so the small errors cancel. */
    if (prev_ns && now > prev_ns) {
        rate = 1e9 / (double)(now - prev_ns);
        if (rate < 10.0) rate = 10.0;
        if (rate > 1000.0) rate = 1000.0;
        if (cap > 0 && rate > (double)cap * 0.9 && rate < (double)cap * 1.1)
            rate = (double)cap;
    }
    prev_ns = now;
    if (rate > 0.0) {
        if (!wrote || MEM32(FR_NOMINAL) != wrote)
            saved = MEM32(FR_NOMINAL);  /* the game's own, to put back */
        MEMF(FR_NOMINAL) = (float)rate;
        wrote = MEM32(FR_NOMINAL);
    }

    speed_probe(now);
    MEM32(FR_LAST) = MEM32(FR_VBLANKS) - interval;
    esp += 4;
}

/* List::Select(index): thiscall, ret 4. The generated body, with one thing
 * in front: when the caller is the Options builder, which has just added its
 * four rows, add "Recomp" (List::AddElement, sub_00148ED0: thiscall
 * (const {cfg, text} *init, int parent), ret 8; it copies the text). */
void sub_00148A00(void)
{
    int _flags = 0;
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs; (void)_flags;

#ifdef _WIN32   /* the Recomp menu is drawn by the Windows renderer only */
    if (MEM32(esp) == OPTIONS_SELECT_RET) {
        static const char label[] = "Recomp";
        uint32_t list = ecx, sp = esp, text, init, i;

        recomp_watch_start();
        esp -= 32;
        text = esp;
        for (i = 0; i < sizeof label; i++) {
            MEM8(text + i * 2) = (uint8_t)label[i];
            MEM8(text + i * 2 + 1) = 0;
        }
        esp -= 8;
        init = esp;
        MEM32(init) = 0;
        MEM32(init + 4) = text;
        PUSH32(esp, 0xFFFFFFFFu);
        PUSH32(esp, init);
        PUSH32(esp, OPTIONS_SELECT_RET);
        ecx = list;
        sub_00148ED0();
        esp = sp;
        ecx = list;
    }
#endif

    PUSH32(esp, esi);
    esi = MEM32(esp + 8);
    PUSH32(esp, edi);
    edi = MEM32(ecx + 0x88);
    if ((int32_t)esi < (int32_t)edi)
        MEM32(ecx + 4) = esi;
    else {
        eax = edi + -1;
        MEM32(ecx + 4) = eax;
    }
    if (!(MEM8(ecx + 0x78) & 1)) goto done;
    eax = MEM32(ecx + 0x70);
    if (eax != 0) goto done;
    eax = MEM32(ecx + 0x6C);
    if (eax == 0) goto done;
    edx = MEM32(ecx + 0x4C);
    PUSH32(esp, ebx);
    ebx = MEM32(ecx + 0x54);
    ebx = ebx + edx;
    edx = ((int32_t)eax < 0) ? 0xFFFFFFFF : 0;
    { int64_t _dividend = ((int64_t)(int32_t)edx << 32) | eax; int32_t _d = (int32_t)(ebx);
      if (_d == 0) _d = 1;
      eax = (uint32_t)((int32_t)(_dividend / _d));
      edx = (uint32_t)((int32_t)(_dividend % _d)); }
    POP32(esp, ebx);
    if ((int32_t)edi <= (int32_t)eax) goto done;
    edx = MEM32(ecx + 0xAC);
    if ((int32_t)esi < (int32_t)edx) goto store;
    edx = edx + eax;
    if ((int32_t)esi < (int32_t)edx) goto done;
    esi = esi - eax;
    esi++;
store:
    MEM32(ecx + 0xAC) = esi;
done:
    eax = MEM32(ecx + 4);
    POP32(esp, edi);
    POP32(esp, esi);
    esp += 8;
}

/* ── Controller requests ───────────────────────────────────────────────────── */

/* The controller library's wait for a control request it has just sent (the
 * capability and report requests XInputOpen makes): KeWaitForSingleObject on
 * the request's event with a 50 ms deadline, and on a timeout it cancels the
 * request (sub_0031AB52) and waits for the cancel instead.
 *
 * A console's pad answers in a few milliseconds, so there the deadline only
 * ever passes for a pad that has gone. Here the pad is a model serviced by a
 * host thread on a 20 ms tick, with the interrupt and its DPC delivered on
 * other threads after that; a busy computer stretches one request past 50 ms
 * now and then. The cancel then runs against a request that is completing at
 * the same moment, which the driver does not survive: it either leaves the
 * endpoint paused for good, with XInputOpen waiting on it (a black screen at
 * start-up, one start in five on a loaded machine), or walks freed transfer
 * descriptors and crashes.
 *
 * The pad model always answers, so the deadline is made one that host
 * scheduling cannot miss. This is the recompiled function with that one
 * constant changed. */
void sub_0031A1E5(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* prologue saves caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;

loc_0031A1E5: ;
    PUSH32(esp, ebp);
    ebp = esp;
    g_ebp = ebp; /* publish frame for frameless callees */
    g_seh_ebp = ebp;
    _fb = (uint32_t)(0xC) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    esp = esp - 0xC;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    MEM32(ebp + -8) = MEM32(ebp + -8) | 0xFFFFFFFFu;
    _fa = (uint32_t)(MEM32(ebp + -8)) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* or result */
    PUSH32(esp, ebx);
    PUSH32(esp, esi);
    esi = MEM32(0x31F4EC);
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, edi);
    eax = ebp + -12;
    PUSH32(esp, eax);
    edi = 0; /* xor self */
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    PUSH32(esp, edi);
    PUSH32(esp, edi);
    PUSH32(esp, edi);
    PUSH32(esp, MEM32(ebp + 8));
    ebx = edx;
    MEM32(ebp + -4) = ecx;
    MEM32(ebp + -12) = 0xEE1E5D00u;      /* -30 s; the original: 0xFFF85EE0, -50 ms */
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = esi; PUSH32(esp, 0x0031A212u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0031A210u); } /* indirect call */
    }

loc_0031A212: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0x102) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0x102 (32-bit) */
    if (CMP_NE(_fa, _fb)) goto loc_0031A22B; /* jne: not equal / not zero */

loc_0031A219: ;
    ecx = MEM32(ebp + -4);
    PUSH32(esp, ebx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0031A222u); RECOMP_ABI_CALL(0x0031AB52u, sub_0031AB52); /* call 0x0031AB52 */

loc_0031A222: ;
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, edi);
    PUSH32(esp, edi);
    PUSH32(esp, edi);
    PUSH32(esp, edi);
    PUSH32(esp, MEM32(ebp + 8));
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = esi; PUSH32(esp, 0x0031A22Bu); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0031A229u); } /* indirect call */
    }

loc_0031A22B: ;
    POP32(esp, edi);
    POP32(esp, esi);
    POP32(esp, ebx);
    esp = ebp;
    POP32(esp, ebp); /* leave */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/* The game's language, set once while it starts. cdecl, no arguments.
 *
 * The disc has text for ten languages (Text\TX<letter>*.bin, chosen by the
 * number at GAME_LANGUAGE), but this function in the USA build asks the
 * console for its language (XGetLanguage, sub_0027EB7C) and then stores
 * English whatever the answer. Here the answer is used: the console's
 * language is the Recomp menu's (recomp_xbox_language), as the dashboard's
 * was on the console. The same number goes into the block the Options
 * screen restores its defaults from, so that does not put English back.
 *
 * Voices and movies are English on this disc; the text, menus and subtitles
 * change. */
#define GAME_LANGUAGE         0x00376FD8u
#define GAME_LANGUAGE_DEFAULT 0x00339BE0u
int recomp_xbox_language(void);

void sub_0020D390(void)
{
    /* The game's numbers (the table at 0x00148384): 0 English, 1 French,
     * 2 Spanish, 3 German, 4 Italian, 5 Japanese, 6 Korean, 7 Chinese
     * (Traditional), 8 Chinese (Simplified), 9 Portuguese (Brazil). Indexed
     * by the console's: 1 English, 2 Japanese, 3 German, 4 French,
     * 5 Spanish, 6 Italian, 7 Korean, 8 Chinese, 9 Portuguese.
     *
     * Chinese is the Traditional set, as the console's own Chinese was: the
     * disc's Simplified text is there, but its menu font lacks many of the
     * characters and they draw as blanks. */
#ifdef ETM_REV0
    /* The first release has no Simplified Chinese set, so Portuguese is 8. */
    static const uint8_t game_of_xbox[10] = { 0, 0, 5, 3, 1, 2, 4, 6, 7, 8 };
#else
    static const uint8_t game_of_xbox[10] = { 0, 0, 5, 3, 1, 2, 4, 6, 7, 9 };
#endif
    int x = recomp_xbox_language();
    uint32_t lang = x >= 0 && x < 10 ? game_of_xbox[x] : 0;

    PUSH32(esp, 0x0020D395u);
    sub_0027EB7C();
    MEM32(GAME_LANGUAGE) = lang;
    MEM32(GAME_LANGUAGE_DEFAULT) = lang;
    esp += 4;
}

/* IsWidescreen: the dashboard's setting on the console, the Recomp menu's
 * here. cdecl, no arguments. */
void sub_00210C60(void)
{
    recomp_watch_start();
    eax = recomp_settings()->widescreen ? 1u : 0u;
    esp += 4;
}

/* ?? Intro videos ??????????????????????????????????????????????????????????? */

/* The front end's first screen: the publisher and developer logo movies
 * (Shiny, Atari, WB), one after another, then a fade to the title screen.
 * thiscall (ecx = front end), no arguments.
 *
 * The original advances -- closes the movie on screen and moves to the next
 * step, sub_00153380 -- when the movie ends or when the player presses a
 * button. With Skip Intro Videos on (Recomp menu, the default) this advances
 * on every call instead, so the whole screen is over in a handful of frames:
 * the movies are opened and closed, never shown. */
void sub_001550D0(void)
{
    uint32_t fe = ecx;

    if (!(MEM8(0x00384F44u) & 1)) {            /* the screen's timer, once */
        MEM32(0x00384F44u) |= 1;
        PUSH32(esp, 0x00155104u);
        sub_00221F80();
        MEM32(0x00384F34u) = eax;
        MEM32(0x00384F38u) = edx;
        MEM32(0x00384F3Cu) = 0;
        MEM32(0x00384F40u) = 0;
        MEM8(0x00384F30u) = 0;
    }
    if (MEM32(fe + 0x24) == 0) {               /* first call: start at step 1 */
        MEM32(fe + FE_INTRO_STEP) = 1;
        MEM32(fe + 0x24) = 1;
    } else if (recomp_settings()->skip_intro) {
        ecx = fe;
        PUSH32(esp, 0x00155155u);
        sub_00153380();
    } else {
        /* Skip Intro Videos off, the original: a button press advances; on
         * the last step the fade counter at +0x9A0 runs up to 100, then,
         * once the screen's timer passes its mark, down to -100, and then
         * advances by itself. */
        int step5 = MEM32(fe + 0x24) == 5;
        int32_t fade;

        ecx = MEM32(fe + 0x994);
        PUSH32(esp, 4);
        PUSH32(esp, 0x00155146u);
        sub_00112850();
        if (eax & 0xFF) {
            ecx = fe;
            PUSH32(esp, 0x00155155u);
            sub_00153380();
        }
        if (step5) {
            fade = (int32_t)MEM32(fe + 0x9A0);
            if (fade == 0) {
                MEM32(fe + 0x9A0) = 0xFFFFFFFFu;
            } else if (fade > 0) {
                fade += 2;
                MEM32(fe + 0x9A0) = (uint32_t)fade;
                if (fade >= 100) {
                    MEM32(fe + 0x9A0) = 0;
                    ecx = 0x00384F28u;
                    PUSH32(esp, 0x001551A4u);
                    sub_00112290();
                }
            } else {
                union { uint32_t u; float f; } mark;
                double t;

                mark.u = MEM32(0x00336B04u);
                ecx = 0x00384F28u;
                PUSH32(esp, 0x001551BFu);
                sub_0014A100();
                t = g_fp_stack[g_fp_top & 7];
                g_fp_top = (g_fp_top + 1) & 7;
                if (t > (double)mark.f) {
                    fade = (int32_t)MEM32(fe + 0x9A0) - 2;
                    MEM32(fe + 0x9A0) = (uint32_t)fade;
                    if (fade <= -100) {
                        ecx = fe;
                        PUSH32(esp, 0x001551E9u);
                        sub_00153380();
                    }
                }
            }
        }
    }
    esp += 4;
}

/* ── Sidestep on the left stick (Modern Controls) ─────────────────────────
 *
 * sub_00193190 is the game's reading of the controls for the character: it
 * turns the left stick and the buttons into the conditions (Forwards,
 * StrafeLeft, TurnRight, Running...) its animation scripts act on. The game
 * can sidestep, but on the stick only while the right trigger is held, and
 * then it cannot turn. It also has a second arrangement of the controls
 * (the setting at 0x377008 == 2) in which two analogue actions, 0xE and 0xB,
 * are a sidestep to the right and to the left that works along with the
 * stick's own walking and turning.
 *
 * With Modern Controls on, the input layer keeps the left stick's X axis
 * from the game and gives it here. For the length of the one call the game
 * is shown that second arrangement with the axis laid on those two actions,
 * so the left stick sidesteps while the right stick (the game's left-stick X
 * by then) turns. Where the game steers by the direction of the stick
 * instead of turning (its argument 7, or the state it checks for itself),
 * the axis is given back to it as the left stick's own.
 *
 * Arguments are on the guest stack: [esp+4] the controls object, [esp+0x1C]
 * argument 7, [esp+0x20] and [esp+0x24] the two headings whose difference
 * decides whether the game mirrors the stick, [esp+0x2C] argument 11. */
extern void sub_00193190_gen(void);
int xbox_InputModernStrafe(void);

#define CTL_SCHEME      0x00377008u   /* arrangement of the controls */
#define CTL_OWN_VALUES  0x0039805Cu   /* nonzero: values are in the object */
#define CTL_PAD_VALUES  0x00373840u   /* else: four pads, 0x2A0 apart */
#define CTL_PAD_STRIDE  0x2A0u
#define CTL_THRESHOLD   0x00373688u   /* per action: where it starts to count */
#define CTL_FULL        0x00373758u   /* per action: its full value */
#define ACT_STRAFE_L    0x0Bu
#define ACT_STRAFE_R    0x0Eu
#define ACT_STICK_R     0x11u
#define ACT_STICK_L     0x13u
#define STRAFE_DEADZONE 0.24f

typedef struct { uint32_t addr[4], old[4]; int n; } CtlSave;

/* Show the game `v` (0..1) for an action, on every pad it would look at. */
static int ctl_put(uint32_t self, uint32_t act, float v, CtlSave *sv)
{
    int32_t thr = (int32_t)MEM32(CTL_THRESHOLD + act * 4u);
    int32_t full = (int32_t)MEM32(CTL_FULL + act * 4u);
    uint32_t raw;
    int i;

    sv->n = 0;
    if (full <= thr || thr < 0)
        return 0;
    raw = v > 0.0f ? (uint32_t)(thr + 1 + (int32_t)(v * (float)(full - thr - 1))) : 0u;
    if (MEM8(CTL_OWN_VALUES)) {
        sv->addr[0] = self + 0x18u + act * 4u;
        sv->n = 1;
    } else {
        for (i = 0; i < 4; i++)
            sv->addr[i] = CTL_PAD_VALUES + (uint32_t)i * CTL_PAD_STRIDE + act * 4u;
        sv->n = 4;
    }
    for (i = 0; i < sv->n; i++) {
        sv->old[i] = MEM32(sv->addr[i]);
        MEM32(sv->addr[i]) = i == 0 ? raw : 0u;
    }
    return 1;
}

static void ctl_restore(const CtlSave *sv)
{
    int i;
    for (i = 0; i < sv->n; i++)
        MEM32(sv->addr[i]) = sv->old[i];
}

void sub_00193190(void)
{
    uint32_t self = MEM32(esp + 4u);
    uint32_t arg7 = MEM32(esp + 0x1Cu);
    uint32_t arg11 = MEM8(esp + 0x2Cu);
    float diff = MEMF(esp + 0x20u) - MEMF(esp + 0x24u);
    float s = (float)xbox_InputModernStrafe() / 32767.0f;
    uint32_t st = MEM32(0x00376FD0u);
    CtlSave a, b;
    int steer;

    if (s > -STRAFE_DEADZONE && s < STRAFE_DEADZONE) {
        sub_00193190_gen();
        return;
    }
    s = s > 0.0f ? (s - STRAFE_DEADZONE) / (1.0f - STRAFE_DEADZONE)
                 : (s + STRAFE_DEADZONE) / (1.0f - STRAFE_DEADZONE);
    if (s > 1.0f) s = 1.0f;
    if (s < -1.0f) s = -1.0f;

    steer = arg7 != 0u || arg11 != 0u || (guest_ptr_ok(st) && MEM32(st + 0xF8u) == 7u);
    if (steer) {
        if (ctl_put(self, ACT_STICK_R, s > 0.0f ? s : 0.0f, &a)) {
            if (ctl_put(self, ACT_STICK_L, s < 0.0f ? -s : 0.0f, &b)) {
                sub_00193190_gen();
                ctl_restore(&b);
            } else {
                sub_00193190_gen();
            }
            ctl_restore(&a);
            return;
        }
        sub_00193190_gen();
        return;
    }

    /* The game walks and turns the other way round when the character faces
     * the camera (it takes -1, 1 or -1 by the quarter the difference of the
     * headings falls in); the sidestep follows. */
    {
        float turn = MEMF(0x00326720u), c1 = MEMF(0x0032D244u), c2 = MEMF(0x0032DFC8u);
        if (turn > 1.0f && diff > -100000.0f && diff < 100000.0f) {
            int q;
            while (diff > turn) diff -= turn;
            while (diff < 0.0f) diff += turn;
            q = -(int)((diff + c1) * c2);
            if (q == 0 || q == 2)
                s = -s;
        }
    }

    if (ctl_put(self, ACT_STRAFE_R, s > 0.0f ? s : 0.0f, &a)) {
        if (ctl_put(self, ACT_STRAFE_L, s < 0.0f ? -s : 0.0f, &b)) {
            uint32_t scheme = MEM32(CTL_SCHEME);
            MEM32(CTL_SCHEME) = 2u;
            sub_00193190_gen();
            MEM32(CTL_SCHEME) = scheme;
            ctl_restore(&b);
        } else {
            sub_00193190_gen();
        }
        ctl_restore(&a);
        return;
    }
    sub_00193190_gen();
}
