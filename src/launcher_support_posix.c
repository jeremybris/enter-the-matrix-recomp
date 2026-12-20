/**
 * Enter the Matrix - starting from a launcher, on Linux.
 *
 * The same contract as launcher_support.c (Windows), which documents it:
 *
 *   --game <path>   the folder extracted from the disc, or a disc image (.iso)
 *   --data <path>   one folder for everything the game writes
 *                   (RECOMPLAUNCHER_DATA is the same thing)
 *   --prepare       check the copy, unpack a disc image into <data>/game,
 *                   print "progress <0..1> <text>" lines, exit
 *
 * Paths are the host's own (UTF-8, '/'). Names inside the game's folder are
 * matched without regard to case by the runtime, as on the console.
 */

#define _FILE_OFFSET_BITS 64
#define _XOPEN_SOURCE 700
#define _DEFAULT_SOURCE

#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>

#include "launcher_support.h"

/* The executables the generated code was made from. There are two USA
 * releases, and each has its own program: etm is Rev 1 (XBE version 0x6708),
 * etm_rev0 the first release (0x6703). Either may carry the "media patch"
 * that extract-xiso applies when it builds an image, which changes one byte. */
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
#define OTHER_EXE "etm"
#else
#define REL_MINE  REL_REV1
#define OTHER_EXE "etm_rev0"
#endif

#define SECTOR 2048u
#define PATH_CAP 4096

static char s_game[PATH_CAP], s_data[PATH_CAP];
static int s_prepare;

/* ── Small helpers ─────────────────────────────────────────── */

static int is_dir(const char *p)
{
    struct stat st;
    return !stat(p, &st) && S_ISDIR(st.st_mode);
}

static int is_file(const char *p)
{
    struct stat st;
    return !stat(p, &st) && S_ISREG(st.st_mode);
}

static void join(char *out, const char *a, const char *b)
{
    snprintf(out, PATH_CAP, "%s/%s", a, b);
}

static void say(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    fflush(stdout);
}

/* Default.xbe in a folder, whatever the case of its name: a folder copied
 * from a disc can hold default.xbe. 1 and the path when found. */
static int find_xbe(const char *dir, char *out)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    int found = 0;

    join(out, dir, "Default.xbe");
    if (!d)
        return 0;
    while (!found && (e = readdir(d)) != NULL) {
        if (!strcasecmp(e->d_name, "default.xbe")) {
            join(out, dir, e->d_name);
            found = is_file(out);
        }
    }
    closedir(d);
    return found;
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
static int xbe_release(const char *path)
{
    static uint8_t buf[1 << 16];
    FILE *f = fopen(path, "rb");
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
static int xbe_matches(const char *path)
{
    int r = xbe_release(path);
    return r < 0 ? -1 : r > 0;
}

int etm_release_handoff_args(const char *xbe_path, char **argv)
{
    char exe[PATH_CAP];
    char *slash;
    ssize_t n;
    int r = xbe_release(xbe_path);

    if (r <= 0 || r == REL_MINE)
        return -1;
    n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (n > 0) {
        exe[n] = 0;
        slash = strrchr(exe, '/');
        if (slash && (size_t)(slash + 1 - exe) + sizeof OTHER_EXE <= sizeof exe) {
            strcpy(slash + 1, OTHER_EXE);
            fflush(NULL);
            execv(exe, argv);           /* returns only if it could not start */
        }
    }
    fprintf(stderr, r == REL_REV0
            ? "This copy of the game is the first USA release. The program that plays it,\n"
              "etm_rev0, should be in the same folder as etm and is not there.\n"
            : "This copy of the game is the USA Rev 1 release. The program that plays it,\n"
              "etm, should be in the same folder as etm_rev0 and is not there.\n");
    return 5;
}

static void remove_tree(const char *dir)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    char child[PATH_CAP];
    struct stat st;

    if (d) {
        while ((e = readdir(d)) != NULL) {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
                continue;
            join(child, dir, e->d_name);
            if (!lstat(child, &st) && S_ISDIR(st.st_mode))
                remove_tree(child);
            else
                unlink(child);
        }
        closedir(d);
    }
    rmdir(dir);
}

static void make_dirs(const char *dir)
{
    char tmp[PATH_CAP];
    char *p;

    snprintf(tmp, sizeof tmp, "%s", dir);
    for (p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = 0;
            mkdir(tmp, 0755);
            *p = '/';
        }
    }
    mkdir(tmp, 0755);
}

/* A full path without a trailing separator; the path need not exist yet. */
static void full_path(char *path)
{
    char tmp[PATH_CAP];
    size_t n;

    if (!path[0])
        return;
    if (realpath(path, tmp))
        snprintf(path, PATH_CAP, "%s", tmp);
    else if (path[0] != '/' && getcwd(tmp, sizeof tmp)) {
        char rel[PATH_CAP];
        snprintf(rel, sizeof rel, "%s", path);
        snprintf(path, PATH_CAP, "%s/%s", tmp, rel);
    }
    n = strlen(path);
    while (n > 1 && path[n - 1] == '/')
        path[--n] = 0;
}

/* ── prepared.txt ──────────────────────────────────────────── */

typedef struct { int ok, iso; unsigned long long size; char path[PATH_CAP]; } Prepared;

static void prepared_path(char *out) { join(out, s_data, "prepared.txt"); }

static Prepared prepared_read(void)
{
    Prepared p;
    char path[PATH_CAP], line[PATH_CAP + 16];
    FILE *f;

    memset(&p, 0, sizeof p);
    prepared_path(path);
    f = fopen(path, "rb");
    if (!f)
        return p;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!strcmp(line, "source iso"))
            p.iso = 1, p.ok = 1;
        else if (!strcmp(line, "source folder"))
            p.iso = 0, p.ok = 1;
        else if (!strncmp(line, "size ", 5))
            p.size = strtoull(line + 5, NULL, 10);
        else if (!strncmp(line, "path ", 5))
            snprintf(p.path, sizeof p.path, "%s", line + 5);
    }
    fclose(f);
    return p;
}

static int prepared_write(int iso, const char *src, unsigned long long size)
{
    char path[PATH_CAP];
    FILE *f;

    prepared_path(path);
    f = fopen(path, "wb");
    if (!f)
        return 0;
    fprintf(f, "format 1\nsource %s\nsize %llu\npath %s\n", iso ? "iso" : "folder", size, src);
    return fclose(f) == 0;
}

/* ── Xbox disc images (XDVDFS) ─────────────────────────────── */

typedef struct { char rel[200]; uint32_t sector, size; } IsoFile;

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
static void iso_walk(Iso *iso, uint32_t sector, uint32_t size, const char *prefix, int depth)
{
    uint8_t *table;
    uint32_t stack[256], sp = 0, guard = 0;

    if (!size || size > (16u << 20) || depth > 16 || iso->bad)
        return;
    table = malloc(size);
    if (!table || fseeko(iso->f, (off_t)(iso->base + (unsigned long long)sector * SECTOR), SEEK_SET)
        || fread(table, 1, size, iso->f) != size) {
        free(table);
        iso->bad = 1;
        return;
    }
    stack[sp++] = 0;
    while (sp && !iso->bad && guard++ < 100000) {
        uint32_t off = stack[--sp], left, right, start, fsize, nlen, i;
        char name[64], rel[200];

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
            if (c < 0x20 || c >= 0x7F || c == '\\' || c == '/' || c == ':' || c == '*' || c == '?'
                || c == '"' || c == '<' || c == '>' || c == '|')
                iso->bad = 1;
            name[i] = (char)c;
        }
        name[nlen] = 0;
        if (!strcmp(name, ".") || !strcmp(name, ".."))
            iso->bad = 1;
        if (iso->bad)
            break;
        if (right && sp < 255) stack[sp++] = right * 4;
        if (left && sp < 255) stack[sp++] = left * 4;

        if ((size_t)snprintf(rel, sizeof rel, "%s%s", prefix, name) >= sizeof rel) {
            iso->bad = 1;
            break;
        }
        if (table[off + 12] & 0x10) {
            char sub[200];
            if ((size_t)snprintf(sub, sizeof sub, "%s/", rel) >= sizeof sub) {
                iso->bad = 1;
                break;
            }
            iso_walk(iso, start, fsize, sub, depth + 1);
        } else {
            if (iso->count == iso->cap) {
                size_t ncap = iso->cap ? iso->cap * 2 : 256;
                IsoFile *nf = realloc(iso->files, ncap * sizeof *nf);
                if (!nf) { iso->bad = 1; break; }
                iso->files = nf;
                iso->cap = ncap;
            }
            strcpy(iso->files[iso->count].rel, rel);
            iso->files[iso->count].sector = start;
            iso->files[iso->count].size = fsize;
            iso->count++;
        }
    }
    free(table);
}

/* The game partition starts at 0 in a plain image, further in in a full
 * dump of the disc. */
static int iso_open(Iso *iso, const char *path)
{
    static const unsigned long long bases[] = { 0, 0x18300000ull, 0x0FD90000ull, 0x02080000ull };
    uint8_t head[28];
    uint32_t root_sector, root_size;
    size_t i;

    memset(iso, 0, sizeof *iso);
    iso->f = fopen(path, "rb");
    if (!iso->f)
        return 0;
    for (i = 0; i < sizeof bases / sizeof bases[0]; i++) {
        if (!fseeko(iso->f, (off_t)(bases[i] + 32ull * SECTOR), SEEK_SET)
            && fread(head, 1, sizeof head, iso->f) == sizeof head
            && !memcmp(head, "MICROSOFT*XBOX*MEDIA", 20)) {
            iso->base = bases[i];
            memcpy(&root_sector, head + 20, 4);
            memcpy(&root_size, head + 24, 4);
            iso_walk(iso, root_sector, root_size, "", 0);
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

static void make_parent_dirs(const char *file)
{
    char dir[PATH_CAP];
    char *slash;

    snprintf(dir, sizeof dir, "%s", file);
    slash = strrchr(dir, '/');
    if (slash && slash != dir) {
        *slash = 0;
        make_dirs(dir);
    }
}

static unsigned long long now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (unsigned long long)ts.tv_sec * 1000ull + (unsigned long long)ts.tv_nsec / 1000000ull;
}

/* 0 on success; otherwise the exit code, with the reason already printed. */
static int iso_extract(const char *iso_path, const char *out_dir)
{
    static uint8_t buf[1 << 20];
    Iso iso;
    unsigned long long total = 0, done = 0, last_tick = 0;
    struct statvfs vfs;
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
        if (!strcasecmp(iso.files[i].rel, "default.xbe"))
            have_xbe = iso.files[i].size == s_xbes[0].size || iso.files[i].size == s_xbes[2].size;
    }
    if (!have_xbe) {
        iso_close(&iso);
        say("wrong-input game That disc image is not a USA release of Enter the Matrix (the first "
            "release or Rev 1), which are the ones this port was made from.\n");
        return 3;
    }
    if (!statvfs(s_data, &vfs)
        && (unsigned long long)vfs.f_bavail * vfs.f_frsize < total + (64ull << 20)) {
        iso_close(&iso);
        say("Not enough free space: unpacking the disc image needs %.1f GB on this drive.\n",
            (double)total / (1024.0 * 1024.0 * 1024.0));
        return 4;
    }

    remove_tree(out_dir);               /* a run that was cut short */
    make_dirs(out_dir);
    for (i = 0; i < iso.count; i++) {
        char dest[PATH_CAP];
        const char *name = iso.files[i].rel;
        FILE *o;
        uint32_t left = iso.files[i].size;

        join(dest, out_dir, name);
        make_parent_dirs(dest);
        o = fopen(dest, "wb");
        if (!o || fseeko(iso.f, (off_t)(iso.base + (unsigned long long)iso.files[i].sector * SECTOR), SEEK_SET)) {
            if (o) fclose(o);
            iso_close(&iso);
            say("Could not write %s. Check that the drive is not full or read-only.\n", name);
            return 4;
        }
        while (left) {
            size_t want = left < sizeof buf ? left : sizeof buf;
            unsigned long long t;
            if (fread(buf, 1, want, iso.f) != want || fwrite(buf, 1, want, o) != want) {
                fclose(o);
                iso_close(&iso);
                say("Could not copy %s: the disc image may be cut short, or the drive is full.\n", name);
                return 4;
            }
            left -= (uint32_t)want;
            done += want;
            t = now_ms();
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
    char out[PATH_CAP], xbe[PATH_CAP], marker[PATH_CAP];
    Prepared was = prepared_read();
    struct stat st;
    unsigned long long size = 0;
    int rc;

    if (!s_data[0]) {
        say("--prepare needs --data <folder> (or RECOMPLAUNCHER_DATA).\n");
        return 2;
    }
    join(out, s_data, "game");
    prepared_path(marker);

    if (!s_game[0]) {
        /* No copy given: fine when the last run left one to play from. */
        if (was.ok && was.iso && find_xbe(out, xbe)) {
            say("progress 1 Already built\n");
            return 0;
        }
        if (was.ok && !was.iso && find_xbe(was.path, xbe)) {
            say("progress 1 Already built\n");
            return 0;
        }
        say("Your copy of the game is needed: the disc image (.iso), or the folder extracted from it.\n");
        return 2;
    }

    if (is_dir(s_game)) {
        if (!find_xbe(s_game, xbe)) {
            say("wrong-input game There is no Default.xbe in that folder. Choose the folder "
                "extracted from your Enter the Matrix disc.\n");
            return 3;
        }
        if (was.ok && !was.iso && !strcmp(was.path, s_game)) {
            say("progress 1 Already built\n");
            return 0;
        }
        say("progress 0.2 Checking your copy\n");
        if (xbe_matches(xbe) != 1) {
            say("wrong-input game That is not a USA release of Enter the Matrix (the first "
                "release or Rev 1), which are the ones this port was made from.\n");
            return 3;
        }
        unlink(marker);
        if (!prepared_write(0, s_game, 0)) {
            say("Could not write to the game's data folder.\n");
            return 4;
        }
        say("progress 1 Ready\n");
        return 0;
    }

    if (stat(s_game, &st) || !S_ISREG(st.st_mode)) {
        say("wrong-input game That file could not be opened. Choose your Enter the Matrix "
            "disc image (.iso), or the folder extracted from it.\n");
        return 3;
    }
    size = (unsigned long long)st.st_size;
    if (was.ok && was.iso && was.size == size && !strcmp(was.path, s_game) && find_xbe(out, xbe)) {
        say("progress 1 Already built\n");
        return 0;
    }

    unlink(marker);                     /* nothing counts as built until the end */
    say("progress 0 Reading the disc image\n");
    rc = iso_extract(s_game, out);
    if (rc)
        return rc;
    say("progress 0.99 Checking the unpacked game\n");
    if (!find_xbe(out, xbe) || xbe_matches(xbe) != 1) {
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

/* A log that goes with a crash report: <data>/logs/etm.log, the last three
 * runs kept. */
static void open_log(void)
{
    char dir[PATH_CAP], a[PATH_CAP], b[PATH_CAP];

    join(dir, s_data, "logs");
    mkdir(dir, 0755);
    join(a, dir, "etm.2.log");
    join(b, dir, "etm.1.log");
    rename(b, a);
    join(a, dir, "etm.log");
    rename(a, b);
    if (!freopen(a, "w", stderr) || !freopen(a, "a", stdout))
        return;
}

/* Started without --data: everything the game saves goes in a "saves" folder
 * beside the program, when that folder can be written; otherwise the runtime
 * keeps its own place ($XDG_DATA_HOME/xboxrecomp). */
static void saves_beside_program(char *save_dir, size_t save_cap)
{
    char exe[PATH_CAP], dir[PATH_CAP], *slash;
    ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);

    if (n <= 0)
        return;
    exe[n] = 0;
    if ((slash = strrchr(exe, '/')) == NULL || slash == exe)
        return;
    *slash = 0;
    join(dir, exe, "saves");
    mkdir(dir, 0755);
    if (access(dir, W_OK | X_OK) == 0)
        snprintf(save_dir, save_cap, "%s", dir);
}

int etm_launcher_setup_args(int argc, char **argv, char *game_dir, size_t game_cap,
                            char *save_dir, size_t save_cap)
{
    const char *env = getenv("RECOMPLAUNCHER_DATA");
    int i;

    game_dir[0] = save_dir[0] = 0;
    if (env && *env)
        snprintf(s_data, sizeof s_data, "%s", env);
    for (i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "--prepare"))
            s_prepare = 1;
        else if (!strncmp(a, "--game=", 7))
            snprintf(s_game, sizeof s_game, "%s", a + 7);
        else if (!strncmp(a, "--data=", 7))
            snprintf(s_data, sizeof s_data, "%s", a + 7);
        else if (!strcmp(a, "--game") && i + 1 < argc)
            snprintf(s_game, sizeof s_game, "%s", argv[++i]);
        else if (!strcmp(a, "--data") && i + 1 < argc)
            snprintf(s_data, sizeof s_data, "%s", argv[++i]);
    }

    if (!s_prepare && !s_game[0] && !s_data[0]) {
        if (!getenv("RECOMP_SAVE_DIR"))
            saves_beside_program(save_dir, save_cap);
        return -1;                      /* started the old way */
    }

    if (s_data[0])
        make_dirs(s_data);
    full_path(s_game);
    full_path(s_data);

    if (s_prepare)
        return prepare();

    /* Where the game's files are. */
    {
        char dir[PATH_CAP] = "", xbe[PATH_CAP];
        int found = 0;

        if (s_game[0] && is_dir(s_game))
            snprintf(dir, sizeof dir, "%s", s_game);
        else if (s_data[0]) {
            Prepared was = prepared_read();
            join(dir, s_data, "game");              /* unpacked from a disc image */
            if (!find_xbe(dir, xbe) && was.ok && !was.iso)
                snprintf(dir, sizeof dir, "%s", was.path);  /* the folder picked at setup */
        }
        found = dir[0] && find_xbe(dir, xbe);
        if (!found) {
            if (s_game[0] && is_file(s_game))
                fprintf(stderr, "A disc image has to be unpacked before it can be played.\n\n"
                        "Run:  etm --prepare --game=<image.iso> --data=<folder>\n"
                        "then start the game with the same --data.\n");
            else
                fprintf(stderr, "Could not find your copy of the game.\n\n"
                        "Give --game the folder extracted from the disc (it holds Default.xbe).\n");
            return 2;
        }
        snprintf(game_dir, game_cap, "%s", dir);
    }

    /* Everything the game writes, in the one data folder. */
    if (s_data[0]) {
        char dir[PATH_CAP];

        /* The console's hard disk is a set of large sparse image files: they
         * go under cache, which a launcher leaves out of save backups. The
         * saved games themselves (UDATA, TDATA) go in <data>/saves. */
        join(dir, s_data, "cache");
        mkdir(dir, 0755);
        join(dir, s_data, "cache/hdd");
        snprintf(save_dir, save_cap, "%s", dir);
        join(dir, s_data, "saves");
        setenv("RECOMP_SAVE_DIR", dir, 1);
        setenv("RECOMP_INI_DIR", s_data, 1);
        if (chdir(s_data))
            fprintf(stderr, "Could not enter %s: %s\n", s_data, strerror(errno));
        open_log();
    } else if (!getenv("RECOMP_SAVE_DIR")) {
        saves_beside_program(save_dir, save_cap);
    }
    return -1;
}
