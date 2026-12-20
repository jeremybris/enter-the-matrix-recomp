/**
 * Enter the Matrix - starting from a launcher (RecompLauncher and the like).
 *
 * Nothing here runs unless the program is given one of these, or the
 * RECOMPLAUNCHER_DATA environment variable is set:
 *
 *   --game <path>   the player's copy: the folder extracted from the disc
 *                   (it holds Default.xbe), or an Xbox disc image (.iso)
 *   --data <path>   one folder for everything the game writes: saves,
 *                   recomp.ini, logs and a disc image's unpacked files.
 *                   RECOMPLAUNCHER_DATA is the same thing.
 *   --prepare       no window: check the copy, unpack a disc image into
 *                   <data>\game, print "progress <0..1> <text>" lines, exit.
 *
 * Both options also take the form --game=<path>.
 *
 * The game reads loose files, so a disc image is unpacked once by --prepare
 * and played from <data>\game afterwards; a folder is played where it is.
 * <data>\prepared.txt records which, and is the last thing written.
 */

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <wchar.h>

#include "launcher_support.h"

/* The executables the generated code was made from. There are two USA
 * releases, and each has its own program: etm.exe is Rev 1 (XBE version
 * 0x6708), etm_rev0.exe the first release (0x6703). Either may carry the
 * "media patch" that extract-xiso applies when it builds an image, which
 * changes one byte. */
#define REL_REV1 1
#define REL_REV0 2
static const struct { unsigned size; uint32_t crc; int release; } s_xbes[] = {
    { 3477504u, 0x0BD9B5A5u, REL_REV1 },    /* as on the disc */
    { 3477504u, 0x26BE236Fu, REL_REV1 },    /* with the media patch */
    { 3502080u, 0x05C6E17Cu, REL_REV0 },    /* as on the disc */
    { 3502080u, 0x4CC47E1Eu, REL_REV0 },    /* with the media patch */
};
#ifdef ETM_REV0
#define REL_MINE  REL_REV0
#define OTHER_EXE L"etm.exe"
#else
#define REL_MINE  REL_REV1
#define OTHER_EXE L"etm_rev0.exe"
#endif

#define SECTOR 2048u

static WCHAR s_game[MAX_PATH], s_data[MAX_PATH];
static int s_prepare;

/* ── Small helpers ─────────────────────────────────────────── */

static int is_dir(const WCHAR *p)
{
    DWORD a = GetFileAttributesW(p);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

static int is_file(const WCHAR *p)
{
    DWORD a = GetFileAttributesW(p);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

static void join(WCHAR *out, const WCHAR *a, const WCHAR *b)
{
    _snwprintf_s(out, MAX_PATH, _TRUNCATE, L"%s\\%s", a, b);
}

static void utf8(const WCHAR *w, char *out, size_t cap)
{
    if (!WideCharToMultiByte(CP_UTF8, 0, w, -1, out, (int)cap, NULL, NULL))
        out[0] = 0;
}

static void say(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    fflush(stdout);
}

static uint32_t crc32_update(uint32_t crc, const uint8_t *p, size_t n)
{
    static uint32_t table[256];
    size_t i;
    if (!table[1]) {
        uint32_t c, k;
        for (i = 0; i < 256; i++) {
            for (c = (uint32_t)i, k = 0; k < 8; k++)
                c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1)));
            table[i] = c;
        }
    }
    crc = ~crc;
    for (i = 0; i < n; i++)
        crc = table[(crc ^ p[i]) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

/* Which release an executable is: REL_REV1, REL_REV0, 0 for anything else,
 * -1 if it cannot be read. */
static int xbe_release(const WCHAR *path)
{
    static uint8_t buf[1 << 16];
    FILE *f = _wfopen(path, L"rb");
    uint32_t crc = 0;
    unsigned long long total = 0;
    size_t n;

    if (!f)
        return -1;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) {
        crc = crc32_update(crc, buf, n);
        total += n;
    }
    fclose(f);
    for (n = 0; n < sizeof s_xbes / sizeof s_xbes[0]; n++)
        if (total == s_xbes[n].size && crc == s_xbes[n].crc)
            return s_xbes[n].release;
    return 0;
}

/* 1: an executable this port has a program for. 0: another one. -1: unreadable. */
static int xbe_matches(const WCHAR *path)
{
    int r = xbe_release(path);
    return r < 0 ? -1 : r > 0;
}

/* The program for the other release is beside this one. When the game at
 * `xbe` is that release, run it with this program's own command line and
 * wait: its exit code is returned. -1 when this program is the right one (or
 * the executable is neither release, which is left to fail as it always did). */
static int hand_over(const WCHAR *xbe)
{
    WCHAR exe[MAX_PATH], *slash;
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    DWORD code = 5, n;
    int r = xbe_release(xbe);

    if (r <= 0 || r == REL_MINE)
        return -1;
    n = GetModuleFileNameW(NULL, exe, MAX_PATH);
    if (!n || n >= MAX_PATH || !(slash = wcsrchr(exe, L'\\'))
        || (size_t)(slash + 1 - exe) + wcslen(OTHER_EXE) >= MAX_PATH)
        return 5;
    wcscpy(slash + 1, OTHER_EXE);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessW(exe, GetCommandLineW(), NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) {
        MessageBoxW(NULL, r == REL_REV0
                    ? L"This copy of the game is the first USA release. The program that plays it, "
                      L"etm_rev0.exe, should be in the same folder as etm.exe and is not there."
                    : L"This copy of the game is the USA Rev 1 release. The program that plays it, "
                      L"etm.exe, should be in the same folder as etm_rev0.exe and is not there.",
                    L"Enter the Matrix", MB_ICONERROR);
        return 5;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return (int)code;
}

int etm_release_handoff(const char *xbe_path)
{
    WCHAR w[MAX_PATH];
    if (!MultiByteToWideChar(CP_ACP, 0, xbe_path, -1, w, MAX_PATH))
        return -1;
    return hand_over(w);
}

static void remove_tree(const WCHAR *dir)
{
    WCHAR pat[MAX_PATH], child[MAX_PATH];
    WIN32_FIND_DATAW fd;
    HANDLE h;

    join(pat, dir, L"*");
    h = FindFirstFileW(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L".."))
                continue;
            join(child, dir, fd.cFileName);
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                && !(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
                remove_tree(child);
            else {
                SetFileAttributesW(child, FILE_ATTRIBUTE_NORMAL);
                DeleteFileW(child);
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryW(dir);
}

/* ── prepared.txt ──────────────────────────────────────────── */

typedef struct { int ok, iso; unsigned long long size; WCHAR path[MAX_PATH]; } Prepared;

static void prepared_path(WCHAR *out) { join(out, s_data, L"prepared.txt"); }

static Prepared prepared_read(void)
{
    Prepared p = { 0 };
    WCHAR path[MAX_PATH];
    char line[MAX_PATH * 4];
    FILE *f;

    prepared_path(path);
    f = _wfopen(path, L"rb");
    if (!f)
        return p;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!strcmp(line, "source iso"))
            p.iso = 1, p.ok = 1;
        else if (!strcmp(line, "source folder"))
            p.iso = 0, p.ok = 1;
        else if (!strncmp(line, "size ", 5))
            p.size = _strtoui64(line + 5, NULL, 10);
        else if (!strncmp(line, "path ", 5))
            MultiByteToWideChar(CP_UTF8, 0, line + 5, -1, p.path, MAX_PATH);
    }
    fclose(f);
    return p;
}

static int prepared_write(int iso, const WCHAR *src, unsigned long long size)
{
    WCHAR path[MAX_PATH];
    char u[MAX_PATH * 4];
    FILE *f;

    prepared_path(path);
    f = _wfopen(path, L"wb");
    if (!f)
        return 0;
    utf8(src, u, sizeof u);
    fprintf(f, "format 1\nsource %s\nsize %llu\npath %s\n", iso ? "iso" : "folder", size, u);
    return fclose(f) == 0;
}

/* ── Xbox disc images (XDVDFS) ─────────────────────────────── */

typedef struct { WCHAR rel[200]; uint32_t sector, size; } IsoFile;

typedef struct {
    FILE *f;
    unsigned long long base;
    IsoFile *files;
    size_t count, cap;
    int bad;
} Iso;

/* One directory table: a binary tree of entries, each
 * { u16 left, u16 right (in 4-byte units), u32 sector, u32 size, u8 attributes,
 *   u8 name length, name }. */
static void iso_walk(Iso *iso, uint32_t sector, uint32_t size, const WCHAR *prefix, int depth)
{
    uint8_t *table;
    uint32_t stack[256], sp = 0, guard = 0;

    if (!size || size > (16u << 20) || depth > 16 || iso->bad)
        return;
    table = malloc(size);
    if (!table || _fseeki64(iso->f, (long long)(iso->base + (unsigned long long)sector * SECTOR), SEEK_SET)
        || fread(table, 1, size, iso->f) != size) {
        free(table);
        iso->bad = 1;
        return;
    }
    stack[sp++] = 0;
    while (sp && !iso->bad && guard++ < 100000) {
        uint32_t off = stack[--sp], left, right, start, fsize, nlen, i;
        WCHAR name[64], rel[200];

        if (off + 14 > size)
            continue;
        left = table[off] | table[off + 1] << 8;
        right = table[off + 2] | table[off + 3] << 8;
        if (left == 0xFFFF)
            continue;
        memcpy(&start, table + off + 4, 4);
        memcpy(&fsize, table + off + 8, 4);
        nlen = table[off + 13];
        if (off + 14 + nlen > size || nlen == 0 || nlen >= 64) {
            iso->bad = 1;
            break;
        }
        for (i = 0; i < nlen; i++) {
            uint8_t c = table[off + 14 + i];
            if (c < 0x20 || c == '\\' || c == '/' || c == ':' || c == '*' || c == '?'
                || c == '"' || c == '<' || c == '>' || c == '|')
                iso->bad = 1;
            name[i] = c;
        }
        name[nlen] = 0;
        if (!wcscmp(name, L".") || !wcscmp(name, L".."))
            iso->bad = 1;
        if (iso->bad)
            break;
        if (right && sp < 255) stack[sp++] = right * 4;
        if (left && sp < 255) stack[sp++] = left * 4;

        _snwprintf_s(rel, 200, _TRUNCATE, L"%s%s", prefix, name);
        if (table[off + 12] & 0x10) {
            WCHAR sub[200];
            _snwprintf_s(sub, 200, _TRUNCATE, L"%s\\", rel);
            iso_walk(iso, start, fsize, sub, depth + 1);
        } else {
            if (iso->count == iso->cap) {
                size_t ncap = iso->cap ? iso->cap * 2 : 256;
                IsoFile *nf = realloc(iso->files, ncap * sizeof *nf);
                if (!nf) { iso->bad = 1; break; }
                iso->files = nf;
                iso->cap = ncap;
            }
            wcscpy_s(iso->files[iso->count].rel, 200, rel);
            iso->files[iso->count].sector = start;
            iso->files[iso->count].size = fsize;
            iso->count++;
        }
    }
    free(table);
}

/* The game partition starts at 0 in a plain image, further in in a full
 * dump of the disc. */
static int iso_open(Iso *iso, const WCHAR *path)
{
    static const unsigned long long bases[] = { 0, 0x18300000ull, 0x0FD90000ull, 0x02080000ull };
    uint8_t head[28];
    uint32_t root_sector, root_size;
    size_t i;

    memset(iso, 0, sizeof *iso);
    iso->f = _wfopen(path, L"rb");
    if (!iso->f)
        return 0;
    for (i = 0; i < sizeof bases / sizeof bases[0]; i++) {
        if (!_fseeki64(iso->f, (long long)(bases[i] + 32ull * SECTOR), SEEK_SET)
            && fread(head, 1, sizeof head, iso->f) == sizeof head
            && !memcmp(head, "MICROSOFT*XBOX*MEDIA", 20)) {
            iso->base = bases[i];
            memcpy(&root_sector, head + 20, 4);
            memcpy(&root_size, head + 24, 4);
            iso_walk(iso, root_sector, root_size, L"", 0);
            return !iso->bad && iso->count > 0;
        }
    }
    return 0;
}

static void iso_close(Iso *iso)
{
    if (iso->f)
        fclose(iso->f);
    free(iso->files);
    memset(iso, 0, sizeof *iso);
}

static void make_parent_dirs(const WCHAR *file)
{
    WCHAR dir[MAX_PATH];
    WCHAR *p;

    wcscpy_s(dir, MAX_PATH, file);
    for (p = dir + 3; *p; p++) {
        if (*p == L'\\') {
            *p = 0;
            CreateDirectoryW(dir, NULL);
            *p = L'\\';
        }
    }
}

/* 0 on success; otherwise the exit code, with the reason already printed. */
static int iso_extract(const WCHAR *iso_path, const WCHAR *out_dir)
{
    static uint8_t buf[1 << 20];
    Iso iso;
    unsigned long long total = 0, done = 0;
    ULARGE_INTEGER free_bytes;
    DWORD last_tick = 0;
    size_t i;
    int have_xbe = 0;

    if (!iso_open(&iso, iso_path)) {
        iso_close(&iso);
        say("wrong-input game That file is not an Xbox disc image. Choose your Enter the Matrix "
            "disc image (.iso), or the folder extracted from it.\n");
        return 3;
    }
    for (i = 0; i < iso.count; i++) {
        total += iso.files[i].size;
        if (!_wcsicmp(iso.files[i].rel, L"default.xbe"))
            have_xbe = iso.files[i].size == s_xbes[0].size || iso.files[i].size == s_xbes[2].size;
    }
    if (!have_xbe) {
        iso_close(&iso);
        say("wrong-input game That disc image is not a USA release of Enter the Matrix (the first "
            "release or Rev 1), which are the ones this port was made from.\n");
        return 3;
    }
    if (GetDiskFreeSpaceExW(s_data, &free_bytes, NULL, NULL)
        && free_bytes.QuadPart < total + (64ull << 20)) {
        iso_close(&iso);
        say("Not enough free space: unpacking the disc image needs %.1f GB on this drive.\n",
            (double)total / (1024.0 * 1024.0 * 1024.0));
        return 4;
    }

    remove_tree(out_dir);               /* a run that was cut short */
    CreateDirectoryW(out_dir, NULL);
    for (i = 0; i < iso.count; i++) {
        WCHAR dest[MAX_PATH];
        char name[512];
        FILE *o;
        uint32_t left = iso.files[i].size;

        join(dest, out_dir, iso.files[i].rel);
        make_parent_dirs(dest);
        utf8(iso.files[i].rel, name, sizeof name);
        o = _wfopen(dest, L"wb");
        if (!o || _fseeki64(iso.f, (long long)(iso.base + (unsigned long long)iso.files[i].sector * SECTOR), SEEK_SET)) {
            if (o) fclose(o);
            iso_close(&iso);
            say("Could not write %s. Check that the drive is not full or read-only.\n", name);
            return 4;
        }
        while (left) {
            size_t want = left < sizeof buf ? left : sizeof buf;
            DWORD t;
            if (fread(buf, 1, want, iso.f) != want || fwrite(buf, 1, want, o) != want) {
                fclose(o);
                iso_close(&iso);
                say("Could not copy %s: the disc image may be cut short, or the drive is full.\n", name);
                return 4;
            }
            left -= (uint32_t)want;
            done += want;
            t = GetTickCount();
            if (t - last_tick >= 500) {
                last_tick = t;
                say("progress %.3f Unpacking %s\n", total ? 0.98 * (double)done / (double)total : 0.0, name);
            }
        }
        if (fclose(o)) {
            iso_close(&iso);
            say("Could not finish writing %s: the drive may be full.\n", name);
            return 4;
        }
    }
    iso_close(&iso);
    return 0;
}

/* ── --prepare ─────────────────────────────────────────────── */

static int prepare(void)
{
    WCHAR out[MAX_PATH], xbe[MAX_PATH], marker[MAX_PATH];
    Prepared was = prepared_read();
    WIN32_FILE_ATTRIBUTE_DATA fa;
    unsigned long long size = 0;
    int rc;

    if (!s_data[0]) {
        say("--prepare needs --data <folder> (or RECOMPLAUNCHER_DATA).\n");
        return 2;
    }
    join(out, s_data, L"game");
    join(xbe, out, L"Default.xbe");
    prepared_path(marker);

    if (!s_game[0]) {
        /* No copy given: fine when the last run left one to play from. */
        if (was.ok && was.iso && is_file(xbe)) {
            say("progress 1 Already built\n");
            return 0;
        }
        if (was.ok && !was.iso) {
            join(xbe, was.path, L"Default.xbe");
            if (is_file(xbe)) {
                say("progress 1 Already built\n");
                return 0;
            }
        }
        say("Your copy of the game is needed: the disc image (.iso), or the folder extracted from it.\n");
        return 2;
    }

    if (is_dir(s_game)) {
        join(xbe, s_game, L"Default.xbe");
        if (!is_file(xbe)) {
            say("wrong-input game There is no Default.xbe in that folder. Choose the folder "
                "extracted from your Enter the Matrix disc.\n");
            return 3;
        }
        if (was.ok && !was.iso && !_wcsicmp(was.path, s_game)) {
            say("progress 1 Already built\n");
            return 0;
        }
        say("progress 0.2 Checking your copy\n");
        if (xbe_matches(xbe) != 1) {
            say("wrong-input game That is not a USA release of Enter the Matrix (the first "
                "release or Rev 1), which are the ones this port was made from.\n");
            return 3;
        }
        DeleteFileW(marker);
        if (!prepared_write(0, s_game, 0)) {
            say("Could not write to the game's data folder.\n");
            return 4;
        }
        say("progress 1 Ready\n");
        return 0;
    }

    if (!GetFileAttributesExW(s_game, GetFileExInfoStandard, &fa)) {
        say("wrong-input game That file could not be opened. Choose your Enter the Matrix "
            "disc image (.iso), or the folder extracted from it.\n");
        return 3;
    }
    size = ((unsigned long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
    if (was.ok && was.iso && was.size == size && !_wcsicmp(was.path, s_game) && is_file(xbe)) {
        say("progress 1 Already built\n");
        return 0;
    }

    DeleteFileW(marker);                /* nothing counts as built until the end */
    say("progress 0 Reading the disc image\n");
    rc = iso_extract(s_game, out);
    if (rc)
        return rc;
    say("progress 0.99 Checking the unpacked game\n");
    if (xbe_matches(xbe) != 1) {
        remove_tree(out);
        say("wrong-input game That disc image is not a USA release of Enter the Matrix (the first "
            "release or Rev 1), which are the ones this port was made from.\n");
        return 3;
    }
    if (!prepared_write(1, s_game, size)) {
        say("Could not write to the game's data folder.\n");
        return 4;
    }
    say("progress 1 Ready\n");
    return 0;
}

/* ── Play ──────────────────────────────────────────────────── */

/* A log that goes with a crash report: <data>\logs\etm.log, the last three
 * runs kept. */
static void open_log(void)
{
    WCHAR dir[MAX_PATH], a[MAX_PATH], b[MAX_PATH];

    join(dir, s_data, L"logs");
    CreateDirectoryW(dir, NULL);
    join(a, dir, L"etm.2.log");
    DeleteFileW(a);
    join(b, dir, L"etm.1.log");
    MoveFileW(b, a);
    join(a, dir, L"etm.log");
    MoveFileW(a, b);
    _wfreopen(a, L"w", stderr);
    _wfreopen(a, L"a", stdout);
}

/* Started without --data: everything the game saves goes in a "saves" folder
 * beside the program, so a copy of the folder is a copy of the game with its
 * saves. It used to go to %LOCALAPPDATA%\xboxrecomp, shared with every other
 * xboxrecomp port; this game's saved games found there are copied over the
 * first time, and the originals are left where they were.
 *
 * If the program's folder cannot be written (Program Files), save_dir stays
 * empty and the runtime keeps its old place. */
#define ETM_TITLE_ID L"49470022"

static void copy_old_saves(const WCHAR *saves, const WCHAR *kind)
{
    WCHAR base[MAX_PATH], from[MAX_PATH + 2], to[MAX_PATH + 2], dir[MAX_PATH];
    SHFILEOPSTRUCTW op;

    if (FAILED(SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, base)))
        return;
    memset(from, 0, sizeof from);
    memset(to, 0, sizeof to);           /* both lists end with two NULs */
    if (swprintf_s(from, MAX_PATH, L"%s\\xboxrecomp\\%s\\" ETM_TITLE_ID, base, kind) < 0
        || swprintf_s(to, MAX_PATH, L"%s\\%s\\" ETM_TITLE_ID, saves, kind) < 0)
        return;
    if (GetFileAttributesW(from) == INVALID_FILE_ATTRIBUTES
        || GetFileAttributesW(to) != INVALID_FILE_ATTRIBUTES)
        return;                         /* nothing to bring, or already here */
    join(dir, saves, kind);
    CreateDirectoryW(dir, NULL);
    memset(&op, 0, sizeof op);
    op.wFunc = FO_COPY;
    op.pFrom = from;
    op.pTo = to;
    op.fFlags = FOF_NO_UI | FOF_NOCONFIRMMKDIR;
    SHFileOperationW(&op);
}

static void saves_beside_exe(char *save_dir, size_t save_cap)
{
    WCHAR exe[MAX_PATH], saves[MAX_PATH], probe[MAX_PATH], *slash;
    DWORD n = GetModuleFileNameW(NULL, exe, MAX_PATH);
    HANDLE h;

    if (!n || n >= MAX_PATH || !(slash = wcsrchr(exe, L'\\')))
        return;
    *slash = 0;
    if (wcslen(exe) + 40 >= MAX_PATH)
        return;
    join(saves, exe, L"saves");
    CreateDirectoryW(saves, NULL);
    join(probe, saves, L"write.tmp");
    h = CreateFileW(probe, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                    FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, NULL);
    if (h == INVALID_HANDLE_VALUE)
        return;
    CloseHandle(h);
    copy_old_saves(saves, L"UDATA");
    copy_old_saves(saves, L"TDATA");
    utf8(saves, save_dir, save_cap);
}

int etm_launcher_setup(char *game_dir, size_t game_cap, char *save_dir, size_t save_cap)
{
    int argc = 0, i;
    WCHAR **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    WCHAR env[MAX_PATH];

    game_dir[0] = save_dir[0] = 0;
    if (GetEnvironmentVariableW(L"RECOMPLAUNCHER_DATA", env, MAX_PATH) - 1 < MAX_PATH - 1)
        wcscpy_s(s_data, MAX_PATH, env);
    for (i = 1; argv && i < argc; i++) {
        const WCHAR *a = argv[i];
        if (!wcscmp(a, L"--prepare"))
            s_prepare = 1;
        else if (!wcsncmp(a, L"--game=", 7))
            wcsncpy_s(s_game, MAX_PATH, a + 7, _TRUNCATE);
        else if (!wcsncmp(a, L"--data=", 7))
            wcsncpy_s(s_data, MAX_PATH, a + 7, _TRUNCATE);
        else if (!wcscmp(a, L"--game") && i + 1 < argc)
            wcsncpy_s(s_game, MAX_PATH, argv[++i], _TRUNCATE);
        else if (!wcscmp(a, L"--data") && i + 1 < argc)
            wcsncpy_s(s_data, MAX_PATH, argv[++i], _TRUNCATE);
    }
    if (argv)
        LocalFree(argv);

    if (!s_prepare && !s_game[0] && !s_data[0]) {
        if (!getenv("RECOMP_SAVE_DIR"))
            saves_beside_exe(save_dir, save_cap);
        return -1;                      /* started the old way */
    }

    /* Full paths, without a trailing separator. */
    {
        WCHAR full[MAX_PATH];
        size_t n;
        if (s_game[0] && GetFullPathNameW(s_game, MAX_PATH, full, NULL))
            wcscpy_s(s_game, MAX_PATH, full);
        if (s_data[0] && GetFullPathNameW(s_data, MAX_PATH, full, NULL))
            wcscpy_s(s_data, MAX_PATH, full);
        n = wcslen(s_game);
        if (n > 3 && s_game[n - 1] == L'\\') s_game[n - 1] = 0;
        n = wcslen(s_data);
        if (n > 3 && s_data[n - 1] == L'\\') s_data[n - 1] = 0;
    }
    if (s_data[0])
        SHCreateDirectoryExW(NULL, s_data, NULL);

    if (s_prepare)
        return prepare();

    /* Where the game's files are. */
    {
        WCHAR dir[MAX_PATH] = L"", xbe[MAX_PATH];

        if (s_game[0] && is_dir(s_game))
            wcscpy_s(dir, MAX_PATH, s_game);
        else if (s_data[0]) {
            Prepared was = prepared_read();
            join(dir, s_data, L"game");             /* unpacked from a disc image */
            join(xbe, dir, L"Default.xbe");
            if (!is_file(xbe) && was.ok && !was.iso)
                wcscpy_s(dir, MAX_PATH, was.path);  /* the folder picked at setup */
        }
        join(xbe, dir, L"Default.xbe");
        if (!dir[0] || !is_file(xbe)) {
            if (s_game[0] && is_file(s_game))
                MessageBoxA(NULL, "A disc image has to be unpacked before it can be played.\n\n"
                            "Run:  etm.exe --prepare --game=<image.iso> --data=<folder>\n"
                            "then start the game with the same --data.",
                            "Enter the Matrix", MB_ICONERROR);
            else
                MessageBoxA(NULL, "Could not find your copy of the game.\n\n"
                            "Give --game the folder extracted from the disc (it holds Default.xbe).",
                            "Enter the Matrix", MB_ICONERROR);
            return 2;
        }
        {
            int rc = hand_over(xbe);    /* the other release has its own program */
            if (rc >= 0)
                return rc;
        }
        utf8(dir, game_dir, game_cap);
    }

    /* Everything the game writes, in the one data folder. */
    if (s_data[0]) {
        WCHAR dir[MAX_PATH];
        char saves[MAX_PATH * 3];

        /* The console's hard disk is a set of large sparse image files: they
         * go under cache, which a launcher leaves out of save backups. The
         * saved games themselves (UDATA, TDATA) go in <data>\saves, which
         * the runtime takes as UTF-8 from RECOMP_SAVE_DIR. */
        join(dir, s_data, L"cache");
        CreateDirectoryW(dir, NULL);
        join(dir, s_data, L"cache\\hdd");
        utf8(dir, save_dir, save_cap);
        join(dir, s_data, L"saves");
        utf8(dir, saves, sizeof saves);
        _putenv_s("RECOMP_SAVE_DIR", saves);
        SetEnvironmentVariableW(L"RECOMP_INI_DIR", s_data);
        SetCurrentDirectoryW(s_data);
        open_log();
    } else if (!getenv("RECOMP_SAVE_DIR")) {
        saves_beside_exe(save_dir, save_cap);
    }
    return -1;
}
