/* stacks.exe <pid> <tid> <seconds> [interval_ms] [depth]
 * Samples one thread's call stack and prints the most common stacks. */
#include <windows.h>
#include <dbghelp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { char s[900]; int n; } Ent;
static Ent *E; static int nE;
static int cmp(const void *a, const void *b) { return ((Ent *)b)->n - ((Ent *)a)->n; }

static void name_of(HANDLE proc, DWORD64 a, char *out)
{
    char buf[sizeof(SYMBOL_INFO) + 256]; SYMBOL_INFO *si = (SYMBOL_INFO *)buf; DWORD64 d = 0;
    si->SizeOfStruct = sizeof(SYMBOL_INFO); si->MaxNameLen = 100;
    if (SymFromAddr(proc, a, &d, si)) { strncpy(out, si->Name, 100); out[100] = 0; }
    else sprintf(out, "%llX", (unsigned long long)a);
}

int main(int argc, char **argv)
{
    DWORD pid = atoi(argv[1]), tid = atoi(argv[2]);
    int secs = atoi(argv[3]), iv = argc > 4 ? atoi(argv[4]) : 10, depth = argc > 5 ? atoi(argv[5]) : 7;
    HANDLE proc = OpenProcess(PROCESS_ALL_ACCESS, FALSE, pid);
    HANDLE th = OpenThread(THREAD_ALL_ACCESS, FALSE, tid);
    DWORD t_end; int tot = 0, i;
    if (!proc || !th) { printf("open failed\n"); return 1; }
    E = calloc(20000, sizeof(Ent));
    SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
    SymInitialize(proc, NULL, TRUE);
    t_end = GetTickCount() + secs * 1000;
    while (GetTickCount() < t_end && nE < 19999) {
        CONTEXT c; STACKFRAME64 f; char line[900] = ""; int k;
        DWORD64 pcs[32]; int np = 0;
        memset(&c, 0, sizeof c); c.ContextFlags = CONTEXT_FULL;
        if (SuspendThread(th) == (DWORD)-1) break;
        if (GetThreadContext(th, &c)) {
            memset(&f, 0, sizeof f);
            f.AddrPC.Offset = c.Rip; f.AddrPC.Mode = AddrModeFlat;
            f.AddrFrame.Offset = c.Rbp; f.AddrFrame.Mode = AddrModeFlat;
            f.AddrStack.Offset = c.Rsp; f.AddrStack.Mode = AddrModeFlat;
            while (np < depth && StackWalk64(IMAGE_FILE_MACHINE_AMD64, proc, th, &f, &c, NULL,
                                             SymFunctionTableAccess64, SymGetModuleBase64, NULL)
                   && f.AddrPC.Offset)
                pcs[np++] = f.AddrPC.Offset;
        }
        ResumeThread(th);
        for (k = 0; k < np; k++) {
            char nm[128]; name_of(proc, pcs[k], nm);
            if (strlen(line) + strlen(nm) + 5 < sizeof line) { if (k) strcat(line, " < "); strcat(line, nm); }
        }
        for (i = 0; i < nE; i++) if (!strcmp(E[i].s, line)) { E[i].n++; break; }
        if (i == nE) { strcpy(E[nE].s, line); E[nE].n = 1; nE++; }
        tot++;
        Sleep(iv);
    }
    qsort(E, nE, sizeof(Ent), cmp);
    printf("%d samples, %d distinct stacks\n", tot, nE);
    for (i = 0; i < nE && i < 40; i++) printf("%6.2f%%  %s\n", E[i].n * 100.0 / tot, E[i].s);
    return 0;
}
