/* addr2sym.exe <exe> <rva hex>... : symbol + source line for RVAs, from the PDB. */
#include <windows.h>
#include <dbghelp.h>
#include <stdio.h>
#include <stdlib.h>
int main(int argc, char **argv)
{
    HANDLE p = GetCurrentProcess();
    DWORD64 base;
    int i;
    SymSetOptions(SYMOPT_UNDNAME | SYMOPT_LOAD_LINES);
    SymInitialize(p, NULL, FALSE);
    base = SymLoadModuleEx(p, NULL, argv[1], NULL, 0x10000000, 0, NULL, 0);
    if (!base) { printf("load failed %lu\n", GetLastError()); return 1; }
    for (i = 2; i < argc; i++) {
        char buf[sizeof(SYMBOL_INFO) + 256]; SYMBOL_INFO *si = (SYMBOL_INFO *)buf;
        DWORD64 a = base + strtoull(argv[i], NULL, 16), d = 0; DWORD ld = 0;
        IMAGEHLP_LINE64 ln; ln.SizeOfStruct = sizeof ln;
        si->SizeOfStruct = sizeof(SYMBOL_INFO); si->MaxNameLen = 200;
        if (SymFromAddr(p, a, &d, si)) printf("%s: %s+0x%llx", argv[i], si->Name, d);
        else printf("%s: ?", argv[i]);
        if (SymGetLineFromAddr64(p, a, &ld, &ln)) printf("  %s:%lu", ln.FileName, ln.LineNumber);
        printf("\n");
    }
    return 0;
}
