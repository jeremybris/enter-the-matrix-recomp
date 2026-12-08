/* Poor man's sampling profiler: sampler.exe <pid> <seconds> [interval_ms]
 * Suspends each thread of the target briefly, reads RIP, resolves it with
 * dbghelp (needs the PDB beside the exe) and prints the hottest functions
 * per thread and overall. */
#include <windows.h>
#include <tlhelp32.h>
#include <dbghelp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAXT 128
#define MAXS 400000
typedef struct { DWORD tid; DWORD64 rip; } Sample;
static Sample *S; static int nS;

typedef struct { char name[200]; int n; } Ent;
static Ent *E; static int nE;

static void add(const char *name)
{
    int i;
    for (i = 0; i < nE; i++) if (!strcmp(E[i].name, name)) { E[i].n++; return; }
    strncpy(E[nE].name, name, 199); E[nE].n = 1; nE++;
}
static int cmp(const void *a, const void *b) { return ((Ent *)b)->n - ((Ent *)a)->n; }

int main(int argc, char **argv)
{
    DWORD pid = (DWORD)atoi(argv[1]);
    int secs = atoi(argv[2]), iv = argc > 3 ? atoi(argv[3]) : 5;
    HANDLE proc = OpenProcess(PROCESS_ALL_ACCESS, FALSE, pid);
    DWORD tids[MAXT]; HANDLE th[MAXT]; int nt = 0, i, t;
    HANDLE snap; THREADENTRY32 te; DWORD t_end;
    if (!proc) { printf("OpenProcess failed %lu\n", GetLastError()); return 1; }
    S = malloc(sizeof(Sample) * MAXS); E = calloc(20000, sizeof(Ent));
    snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    te.dwSize = sizeof te;
    if (Thread32First(snap, &te)) do {
        if (te.th32OwnerProcessID == pid && nt < MAXT) {
            th[nt] = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, te.th32ThreadID);
            if (th[nt]) tids[nt++] = te.th32ThreadID;
        }
    } while (Thread32Next(snap, &te));
    CloseHandle(snap);
    t_end = GetTickCount() + secs * 1000;
    while (GetTickCount() < t_end && nS < MAXS - MAXT) {
        for (i = 0; i < nt; i++) {
            CONTEXT c; c.ContextFlags = CONTEXT_CONTROL;
            if (SuspendThread(th[i]) == (DWORD)-1) continue;
            if (GetThreadContext(th[i], &c)) { S[nS].tid = tids[i]; S[nS].rip = c.Rip; nS++; }
            ResumeThread(th[i]);
        }
        Sleep(iv);
    }
    SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
    SymInitialize(proc, NULL, TRUE);
    printf("%d samples over %d threads\n", nS, nt);
    for (t = -1; t < nt; t++) {
        int tot = 0, busy = 0;
        nE = 0;
        for (i = 0; i < nS; i++) {
            char buf[sizeof(SYMBOL_INFO) + 256]; SYMBOL_INFO *si = (SYMBOL_INFO *)buf;
            char name[200]; DWORD64 disp = 0;
            if (t >= 0 && S[i].tid != tids[t]) continue;
            si->SizeOfStruct = sizeof(SYMBOL_INFO); si->MaxNameLen = 180;
            if (SymFromAddr(proc, S[i].rip, &disp, si)) strncpy(name, si->Name, 199);
            else {
                IMAGEHLP_MODULE64 m; m.SizeOfStruct = sizeof m;
                if (SymGetModuleInfo64(proc, S[i].rip, &m)) sprintf(name, "<%s>", m.ModuleName);
                else sprintf(name, "<unknown>");
            }
            name[199] = 0;
            add(name); tot++;
        }
        if (!tot) continue;
        qsort(E, nE, sizeof(Ent), cmp);
        /* idle = waiting in ntdll/win32u syscalls */
        for (i = 0; i < nE; i++)
            if (strncmp(E[i].name, "NtWait", 6) && strncmp(E[i].name, "ZwWait", 6) && strncmp(E[i].name, "NtDelay", 7)
                && strncmp(E[i].name, "ZwDelay", 7) && strncmp(E[i].name, "NtUserMsgWait", 13) && strncmp(E[i].name, "NtRemoveIo", 10)
                && strncmp(E[i].name, "ZwRemoveIo", 10) && strncmp(E[i].name, "NtUserGetMessage", 16) && strncmp(E[i].name, "ZwUserGetMessage", 16)
                && strncmp(E[i].name, "ZwUserMsgWait", 13) && strncmp(E[i].name, "NtSignalAndWait", 15) && strncmp(E[i].name, "ZwSignalAndWait", 15)
                && strncmp(E[i].name, "ZwAlpc", 6) && strncmp(E[i].name, "NtAlpc", 6))
                busy += E[i].n;
        if (t >= 0 && busy * 50 < tot) continue;      /* under 2% busy: skip */
        if (t < 0) printf("== all threads: %d samples, %d busy\n", tot, busy);
        else printf("== thread %lu: %d samples, %d%% busy\n", tids[t], tot, busy * 100 / tot);
        for (i = 0; i < nE && i < (t < 0 ? 30 : 12); i++)
            printf("  %6.2f%%  %s\n", E[i].n * 100.0 / tot, E[i].name);
    }
    return 0;
}
