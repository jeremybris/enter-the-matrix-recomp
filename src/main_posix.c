/**
 * Enter the Matrix - program entry on Linux.
 *
 * The same boot sequence as main.c (Windows), which explains each step:
 * load the XBE, map the Xbox memory layout, bring up the emulated APU and USB
 * controllers, the kernel and its bridge, then call the recompiled entry
 * point. What differs is the host side: a signal handler in place of the
 * vectored exception handler, and the toolkit's SDL2 window, which wants the
 * main thread and runs the game on a second one.
 *
 * The picture is drawn by the toolkit's software renderer here: the Direct3D
 * 11 renderer the Windows build uses has no Linux counterpart yet.
 */

#define _GNU_SOURCE
#include <execinfo.h>
#include <limits.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <ucontext.h>
#include <unistd.h>

#include <xbox/xboxrecomp.h>
#include "launcher_support.h"

extern RECOMP_TLS uint32_t g_eax, g_ecx, g_edx, g_esp;
extern RECOMP_TLS uint32_t g_ebx, g_esi, g_edi;
extern ptrdiff_t g_xbox_mem_offset;

#ifdef ETM_REV0
#define ETM_ENTRY_POINT 0x00288C7F     /* first USA release */
#else
#define ETM_ENTRY_POINT 0x0027FC57     /* USA Rev 1 */
#endif
#define ETM_GAME_DIR    "game"

extern void xbe_entry_point(void);

int xbox_PosixMmioFault(void *ucv, uintptr_t fault);    /* xbox_memory_layout.h */
int xbox_HostWindowMain(int (*guest_main)(void));       /* video/video_player.h */
void xbox_path_init(const char *game_dir, const char *save_dir);
void xbox_OhciInit(void);
int recomp_dispatch_init(void);                         /* recomp_types.h */

typedef struct MCPXAPUState MCPXAPUState;
extern MCPXAPUState *mcpx_apu_init_standalone(uint8_t *ram_ptr);
extern MCPXAPUState *g_apu_state;

/* recomp_menu.h, restated. */
typedef struct { int scale, widescreen, fullscreen, hdr, paper_nits, peak_nits, skip_intro, fps_cap; } RecompSettings;
const RecompSettings *recomp_settings(void);

static char s_game_dir[4096], s_save_dir[4096], s_xbe_path[4096 + 16];

/* ── Faults ────────────────────────────────────────────────── */

/* Trapped hardware registers (APU, AC'97, USB OHCI) fault here and are
 * serviced by their models. Anything else is a crash: say where, in the
 * guest's terms, then let the default action end the program. */
static void on_fault(int sig, siginfo_t *si, void *uc)
{
    uintptr_t fault = (uintptr_t)si->si_addr;
    void *frames[32];
    int n;

    if (xbox_PosixMmioFault(uc, fault))
        return;

    fprintf(stderr, "[CRASH] signal %d, fault addr=0x%llX\n", sig, (unsigned long long)fault);
    fprintf(stderr, "  Xbox regs: eax=0x%08X ecx=0x%08X edx=0x%08X esp=0x%08X\n",
            g_eax, g_ecx, g_edx, g_esp);
    fprintf(stderr, "  Xbox regs: ebx=0x%08X esi=0x%08X edi=0x%08X\n", g_ebx, g_esi, g_edi);
    fprintf(stderr, "  Xbox VA of fault: 0x%08X\n", (uint32_t)(fault - (uintptr_t)g_xbox_mem_offset));
    if (g_xbox_mem_offset && g_esp) {
        const uint32_t *sp = (const uint32_t *)((uintptr_t)g_xbox_mem_offset + g_esp);
        int shown = 0, i;
        fprintf(stderr, "  guest stack (return addresses, innermost first):\n");
        for (i = 0; i < 256 && shown < 24; i++) {
            uint32_t v = sp[i];
            if (v > g_xbox_code_lo && v < g_xbox_code_hi) {
                fprintf(stderr, "    [esp+%-4d] 0x%08X\n", i * 4, v);
                shown++;
            }
        }
    }
    /* The generated functions are real symbols (sub_XXXXXXXX), so the host
     * stack names the guest functions too. */
    n = backtrace(frames, 32);
    backtrace_symbols_fd(frames, n, fileno(stderr));
    fflush(stderr);

    signal(sig, SIG_DFL);
    raise(sig);
}

/* ── Boot ──────────────────────────────────────────────────── */

static int load_xbe(const char *path, void **out_data, size_t *out_size)
{
    FILE *f = fopen(path, "rb");
    long size;
    void *data;

    if (!f) {
        fprintf(stderr, "Cannot open XBE: %s\n", path);
        return 0;
    }
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);
    data = size > 0 ? malloc((size_t)size) : NULL;
    if (!data || fread(data, 1, (size_t)size, f) != (size_t)size) {
        free(data);
        fclose(f);
        return 0;
    }
    fclose(f);
    *out_data = data;
    *out_size = (size_t)size;
    return 1;
}

static int boot_and_run(void)
{
    void *xbe_data = NULL;
    size_t xbe_size = 0;

    printf("=== Enter the Matrix - Static Recompilation ===\n");
    printf("Loading XBE...\n");
    if (!load_xbe(s_xbe_path, &xbe_data, &xbe_size)) {
        fprintf(stderr, "Could not find Default.xbe.\n\n"
                "Start the game with --game <folder>, where the folder holds the files\n"
                "EXTRACTED from the disc image (Default.xbe, movies/, levels/, ...),\n"
                "or put those files in a folder named 'game' next to the program.\n");
        return 1;
    }
    printf("XBE loaded: %zu bytes\n", xbe_size);

    printf("Initializing Xbox memory layout...\n");
    if (!xbox_MemoryLayoutInit(xbe_data, xbe_size)) {
        fprintf(stderr, "Failed to initialize Xbox memory layout.\n"
                "The required virtual address range may be unavailable.\n");
        free(xbe_data);
        return 1;
    }
    g_xbox_mem_offset = xbox_GetMemoryOffset();
    printf("Xbox memory mapped. Offset: 0x%llX\n", (unsigned long long)g_xbox_mem_offset);

    if (getenv("RECOMP_AC97_READY")) {
        g_apu_state = mcpx_apu_init_standalone((uint8_t *)xbox_GetMemoryBase());
        fprintf(stderr, "[BOOT] emulated APU %s\n", g_apu_state ? "up" : "FAILED to initialise");
    }
    xbox_OhciInit();

    printf("Initializing Xbox kernel replacement...\n");
    xbox_kernel_init();
    xbox_path_init(s_game_dir[0] ? s_game_dir : ETM_GAME_DIR, s_save_dir[0] ? s_save_dir : NULL);
    printf("Initializing kernel bridge...\n");
    xbox_kernel_bridge_init();

    g_esp = XBOX_STACK_TOP;
    printf("\n=== Initialization complete ===\n");
    printf("Entry point: 0x%08X\n", ETM_ENTRY_POINT);

    if (!recomp_dispatch_init())
        fprintf(stderr, "[BOOT] flat dispatch unavailable; "
                        "indirect calls will use the binary search\n");
    xbox_WatchdogStart();

    printf("\nStarting game...\n");
    fflush(stdout);
    xbe_entry_point();

    printf("\nGame returned. Cleaning up...\n");
    xbox_kernel_shutdown();
    xbox_MemoryLayoutShutdown();
    free(xbe_data);
    return 0;
}

/* Default.xbe in a folder, whatever the case of its name. */
static int xbe_in(const char *dir, char *out, size_t cap)
{
    static const char *const names[] = { "Default.xbe", "default.xbe", "DEFAULT.XBE" };
    struct stat st;
    size_t i;

    for (i = 0; i < sizeof names / sizeof names[0]; i++) {
        snprintf(out, cap, "%s/%s", dir, names[i]);
        if (!stat(out, &st) && S_ISREG(st.st_mode))
            return 1;
    }
    snprintf(out, cap, "%s/Default.xbe", dir);
    return 0;
}

int main(int argc, char **argv)
{
    struct sigaction sa;
    int rc;

    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);

    rc = etm_launcher_setup_args(argc, argv, s_game_dir, sizeof s_game_dir,
                                 s_save_dir, sizeof s_save_dir);
    if (rc >= 0)
        return rc;                      /* --prepare ran, or there is no copy */

    /* Started without --game: look for game/ in the current folder, then
     * beside the program and in the folders above it. */
    if (!s_game_dir[0] && !xbe_in(ETM_GAME_DIR, s_xbe_path, sizeof s_xbe_path)) {
        char dir[PATH_MAX];
        ssize_t n = readlink("/proc/self/exe", dir, sizeof dir - 1);
        int up;

        dir[n > 0 ? n : 0] = 0;
        for (up = 0; up < 4; up++) {
            char probe[PATH_MAX + 16], xbe[PATH_MAX + 64];
            char *slash = strrchr(dir, '/');
            if (!slash || slash == dir)
                break;
            *slash = 0;
            snprintf(probe, sizeof probe, "%s/%s", dir, ETM_GAME_DIR);
            if (xbe_in(probe, xbe, sizeof xbe)) {
                if (chdir(dir))
                    break;
                break;
            }
        }
    }
    xbe_in(s_game_dir[0] ? s_game_dir : ETM_GAME_DIR, s_xbe_path, sizeof s_xbe_path);
    rc = etm_release_handoff_args(s_xbe_path, argv);    /* the other USA release */
    if (rc >= 0)
        return rc;

    /* The runtime switches this title needs, unless the environment already
     * says otherwise (main.c says what each is for). */
    {
        static const char *const defaults[][2] = {
            { "RECOMP_PB_EXEC", "1" },            { "RECOMP_VBLANK", "paced" },
            { "RECOMP_FB_WINDOW", "1" },          { "RECOMP_AC97_READY", "1" },
            { "RECOMP_USB", "1" },                { "RECOMP_CONTIG_AVOID_IMAGE", "1" },
            { "RECOMP_KERNEL_LOG_BUDGET", "40" }, { "RECOMP_AUDIO_BUF_SAMPLES", "1024" },
            { "RECOMP_AUDIO_BUF_COUNT", "8" },    { "RECOMP_DISPATCH_GATE", "1" },
            { "RECOMP_FRAMESKIP", "4" },          { "RECOMP_TITLE_KEVENTS", "1" },
            /* Linux only: hold the console's whole 4 GB address window
             * before mapping into it. Without it the hardware-register
             * ranges in its upper half land on memory the host already
             * uses, and the first register access crashes. */
            { "RECOMP_EXT_VMA", "1" },
            /* The keyboard plays as the controller on port one, on top of a
             * real pad if one is connected (the Windows build's keyboard and
             * mouse layer is Win32 only). 0 turns it off. */
            { "RECOMP_KEYBOARD", "1" },
        };
        size_t i;
        for (i = 0; i < sizeof defaults / sizeof defaults[0]; i++)
            setenv(defaults[i][0], defaults[i][1], 0);
        if (recomp_settings()->fullscreen)
            setenv("RECOMP_FULLSCREEN", "1", 0);
    }

    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = on_fault;
    sa.sa_flags = SA_SIGINFO | SA_NODEFER;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGSEGV, &sa, NULL);
    sigaction(SIGBUS, &sa, NULL);

    /* Opens the window on this thread and runs the game on a second one. */
    return xbox_HostWindowMain(boot_and_run);
}
