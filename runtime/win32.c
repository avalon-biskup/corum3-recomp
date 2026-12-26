/* Win32 imports: KERNEL32 subset needed by the C runtime and file access.
   Anything not listed stops the program with its name and arguments. */
#include "runtime.h"
#include <time.h>
#include <dirent.h>
#include <errno.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>
#ifdef _WIN32
#define mkdir(p, mode) mkdir(p)
#endif

static u32 g_err; int g_verbose;

/* ---- heap: power-of-two size classes, 16-byte header */
#define HEAP_LO 0x10000000u
#define HEAP_HI 0x50000000u
static u32 h_next = HEAP_LO, h_mapped = HEAP_LO, h_free[32];
u32 heap_alloc(u32 size, int zero) {
    if (size > 0x20000000u) return 0;
    u32 k = 5; while ((1u << k) < size + 16) k++;
    u32 p = h_free[k];
    if (p) h_free[k] = L32(g_mem, p + 8);
    else {
        if ((u64)h_next + (1u << k) > HEAP_HI) return 0;
        p = h_next; h_next += 1u << k;
        if (h_next > h_mapped) { u32 n = (h_next - h_mapped + 0xfffff) & ~0xfffffu; mem_map(h_mapped, n); h_mapped += n; }
    }
    W32(g_mem, p, size); W32(g_mem, p + 4, k);
    if (zero) memset(g_mem + p + 16, 0, size);
    return p + 16;
}
void heap_free(u32 p) {
    if (!p) return;
    u32 b = p - 16, k = L32(g_mem, b + 4);
    if (b < HEAP_LO || b >= h_next || k > 31 || k < 5) { fprintf(stderr, "bad free %x\n", p); return; }
    W32(g_mem, b + 8, h_free[k]); h_free[k] = b;
}
u32 heap_size(u32 p) { return L32(g_mem, p - 16); }
static u32 v_next = 0x50000000u;

/* ---- files: Windows paths, case-insensitive; game folder stays read-only, writes go to $CORUM_USER */
typedef struct { FILE *f; int op; } file;
static file files[256];
static char g_root[1024]; char g_user[1024];
static const char *rel_path(const char *w) {
    while (*w == '.' && (w[1] == '\\' || w[1] == '/')) w += 2;
    if (w[0] && w[1] == ':') w += 2;
    while (*w == '\\' || *w == '/') w++;
    if (!strncasecmp(w, "corum3\\", 7)) w += 7;
    return w;
}
static int find_path(const char *root, const char *w, char *out, int mk) {
    strcpy(out, root);
    while (*w) {
        char part[256]; int n = 0;
        while (*w && *w != '\\' && *w != '/') { if (n < 255) part[n++] = *w; w++; }
        part[n] = 0; while (*w == '\\' || *w == '/') w++;
        if (!n) continue;
        DIR *d = opendir(out); struct dirent *e; char hit[256] = "";
        if (!d) return 0;
        while ((e = readdir(d))) if (!strcasecmp(e->d_name, part)) { strcpy(hit, e->d_name); break; }
        closedir(d);
        if (!hit[0]) { if (!mk) return 0; strcpy(hit, part);
            if (*w) { char t[1200]; snprintf(t, sizeof t, "%s/%s", out, hit); mkdir(t, 0755); } }
        if (strlen(out) + strlen(hit) > 1000) return 0;
        strcat(out, "/"); strcat(out, hit);
    }
    return 1;
}
/* The load menu asks for the same eight saves every frame.  The game folder never changes, so what was found there
   (or not) is remembered; the user folder is always searched.  A folder that cannot be opened is not remembered. */
static int find_game_path(const char *w, char *out) {
    static struct { char *name, *path; } seen[1024]; static u32 count;
    u32 h = 5381; for (const char *q = w; *q; q++) h = h*33 + (u8)*q;
    u32 k = h & 1023; while (seen[k].name && strcmp(seen[k].name, w)) k = (k + 1) & 1023;
    if (seen[k].name) { if (!seen[k].path) return 0; strcpy(out, seen[k].path); return 1; }
    errno = 0; int ok = find_path(g_root, w, out, 0);
    if ((ok || !errno) && count < 768) { count++; seen[k].name = strdup(w); seen[k].path = ok ? strdup(out) : 0; }
    return ok;
}
static FILE *open_guest(const char *w, int write) {
    char p[1400]; const char *r = rel_path(w);
    struct stat st; if (!*r) return 0;
    if ((find_path(g_user, r, p, 0) && !stat(p, &st) && !S_ISDIR(st.st_mode)) ||
        (!write && find_game_path(r, p) && !stat(p, &st) && !S_ISDIR(st.st_mode))) return fopen(p, write ? "r+b" : "rb");
    return 0;
}
FILE *user_file(const char *w, const char *mode) {
    char p[1400]; return find_path(g_user, rel_path(w), p, mode[0] != 'r') ? fopen(p, mode) : 0;
}
/* INI files live in the user folder */
static u32 ini_get(const char *file, const char *sec, const char *key, char *out, u32 n) {
    FILE *f = user_file(file, "r"); char line[512], cur[128] = ""; u32 got = 0; if (!f) return 0;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0; char *q;
        if (line[0] == '[' && (q = strchr(line, ']'))) { *q = 0; snprintf(cur, sizeof cur, "%s", line + 1); }
        else if (!strcasecmp(cur, sec) && (q = strchr(line, '='))) { *q = 0;
            if (!strcasecmp(line, key)) { snprintf(out, n, "%s", q + 1); got = (u32)strlen(out); break; } }
    }
    fclose(f); return got;
}
u32 ini_value(const char *key, u32 dflt) { char t[64]; return ini_get("Corum3.ini", "SET FLAG", key, t, sizeof t) ? (u32)atoi(t) : dflt; }
API(GetPrivateProfileStringA) { U
    u32 r = ini_get(STR(a[5]), STR(a[0]), STR(a[1]), STR(a[3]), a[4]);
    if (!r) { snprintf(STR(a[3]), a[4], "%s", a[2] ? STR(a[2]) : ""); r = (u32)strlen(STR(a[3])); } return r; }
API(WritePrivateProfileStringA) { U
    static char buf[65536]; size_t n = 0; FILE *f = user_file(STR(a[3]), "r"); char line[512], cur[128] = ""; int done = 0, seen = 0;
    const char *sec = STR(a[0]), *key = STR(a[1]), *val = a[2] ? STR(a[2]) : "";
#define EMIT(...) n += (size_t)snprintf(buf + n, sizeof buf - n, __VA_ARGS__)
    if (f) { while (fgets(line, sizeof line, f) && n < 60000) { line[strcspn(line, "\r\n")] = 0; char t[512], *q; strcpy(t, line);
            if (t[0] == '[' && (q = strchr(t, ']'))) { if (seen && !done) { EMIT("%s=%s\n", key, val); done = 1; }
                *q = 0; snprintf(cur, sizeof cur, "%s", t + 1); seen = !strcasecmp(cur, sec); }
            else if (seen && (q = strchr(t, '='))) { *q = 0; if (!strcasecmp(t, key)) { if (!done) EMIT("%s=%s\n", key, val); done = 1; continue; } }
            EMIT("%s\n", line); } fclose(f); }
    if (!done) { if (!seen) EMIT("[%s]\n", sec); EMIT("%s=%s\n", key, val); }
    if (!(f = user_file(STR(a[3]), "w"))) return 0; fwrite(buf, 1, n, f); fclose(f); return 1; }
int host_path(const char *w, char *out) { return *rel_path(w) && find_game_path(rel_path(w), out); }
API(CreateFileA) { U
    const char *w = STR(a[0]); int write = (a[1] & 0x40000000u) != 0; char p[1400];
    FILE *f = 0;
    if (write && (a[4] == 1 || a[4] == 2 || a[4] == 4 || a[4] == 5)) {
        if (a[4] == 4) f = open_guest(w, 1);
        if (!f && find_path(g_user, rel_path(w), p, 1)) f = fopen(p, "w+b");
    } else f = open_guest(w, write);
    if (g_verbose) fprintf(stderr, "open %s -> %s\n", w, f ? "ok" : "not found");
    if (!f) { g_err = 2; return 0xffffffffu; }
    for (u32 k = 8; k < 256; k++) if (!files[k].f) { files[k].f = f; files[k].op = 0; g_err = 0; return k*4; }
    fclose(f); g_err = 4; return 0xffffffffu;
}
static FILE *fh(u32 h) { return h/4 < 256 && !(h & 3) ? files[h/4].f : 0; }
/* C files need a seek between reading and writing (strict on Windows) */
static FILE *fop(u32 h, int op) { FILE *f = fh(h); if (f && files[h/4].op != op) { if (files[h/4].op) fseek(f, 0, SEEK_CUR); files[h/4].op = op; } return f; }
API(ReadFile) { U FILE *f = fop(a[0], 1); if (!f) { g_err = 6; return 0; }
    u32 n = (u32)fread(m + a[1], 1, a[2], f); if (a[3]) W32(m, a[3], n); return 1; }
API(WriteFile) { U u32 n;
    if (a[0] == 0x104 || a[0] == 0x108) n = (u32)fwrite(m + a[1], 1, a[2], stderr);
    else { FILE *f = fop(a[0], 2); if (!f) { g_err = 6; return 0; } n = (u32)fwrite(m + a[1], 1, a[2], f); }
    if (a[3]) W32(m, a[3], n); return 1; }
API(SetFilePointer) { U FILE *f = fh(a[0]); if (!f) { g_err = 6; return 0xffffffffu; }
    if (fseek(f, (s32)a[1], (int)a[3])) { g_err = 131; return 0xffffffffu; } g_err = 0; return (u32)ftell(f); }
API(FlushFileBuffers) { U FILE *f = fh(a[0]); if (f) fflush(f); return 1; }
API(CloseHandle) { U FILE *f = fh(a[0]); if (f) { fclose(f); files[a[0]/4].f = 0; } return 1; }
API(GetFileAttributesA) { U char p[1400]; struct stat s; const char *r = rel_path(STR(a[0]));
    if ((find_path(g_user, r, p, 0) || find_game_path(r, p)) && !stat(p, &s)) return S_ISDIR(s.st_mode) ? 0x10 : 0x20;
    g_err = 2; return 0xffffffffu; }
API(GetCurrentDirectoryA) { U strcpy(STR(a[1]), "C:\\CORUM3"); return 9; }
API(GetDriveTypeA) { U return 3; }
/* ---- process */
API(GetVersion) { U return 0xc0000a04u; }                     /* Windows 98 */
API(GetCommandLineA) { U static u32 p; if (!p) { p = heap_alloc(64, 1); strcpy(STR(p), "C:\\CORUM3\\Corum3.exe"); } return p; }
API(GetStartupInfoA) { U memset(m + a[0], 0, 68); W32(m, a[0], 68); return 0; }
API(GetModuleHandleA) { U return a[0] ? 0 : rc_image_base; }
API(GetModuleFileNameA) { U strcpy(STR(a[1]), "C:\\CORUM3\\Corum3.exe"); return 20; }
API(GetStdHandle) { U return a[0] == -10u ? 0x100 : a[0] == -11u ? 0x104 : 0x108; }
API(GetFileType) { U return (a[0] >> 4) == 0x10 ? 2 : 1; }
API(GetLastError) { U return g_err; }
API(ExitProcess) { U fprintf(stderr, "game exited with code %d\n", (s32)a[0]); exit(0); }   /* always 1, so the launcher would take it for a crash */
API(GetEnvironmentStrings) { U static u32 p; if (!p) p = heap_alloc(16, 1); return p; }
API(GetEnvironmentStringsW) { U return 0; }
u32 api_ok(CPU *c, u8 *m, const u32 *a) { U return 0; }
u32 api_one(CPU *c, u8 *m, const u32 *a) { U return 1; }
u32 api_qi(CPU *c, u8 *m, const u32 *a) { U W32(m, a[2], a[0]); return 0; }
API(err2) { U return 2; }
API(GetACP) { U return 1252; }
API(GetCPInfo) { U memset(m + a[1], 0, 20); W32(m, a[1], 1); m[a[1] + 4] = '?'; return 1; }
API(MultiByteToWideChar) { U u32 n = a[3] == 0xffffffffu ? (u32)strlen(STR(a[2])) + 1 : a[3];
    if (!a[5]) return n; if (n > a[5]) n = a[5]; for (u32 k = 0; k < n; k++) W16(m, a[4] + 2*k, m[a[2] + k]); return n; }
API(WideCharToMultiByte) { U u32 n = a[3]; if (n == 0xffffffffu) { n = 0; while (L16(m, a[2] + 2*n)) n++; n++; }
    if (!a[5]) return n; if (n > a[5]) n = a[5]; for (u32 k = 0; k < n; k++) m[a[4] + k] = (u8)L16(m, a[2] + 2*k); return n; }
static u16 ctype1(u32 ch) { u16 r = 0; if (ch > 127) return ch >= 0xc0 && ch < 256 ? (ch < 0xdf ? 0x101 : 0x102) : 0;
    if (ch >= 'A' && ch <= 'Z') r |= 0x101; if (ch >= 'a' && ch <= 'z') r |= 0x102; if (ch >= '0' && ch <= '9') r |= 4;
    if (ch == ' ' || (ch >= 9 && ch <= 13)) r |= 8; if (ch > 32 && ch < 127 && !r) r |= 0x10; if (ch < 32 || ch == 127) r |= 0x20;
    if (ch == ' ' || ch == 9) r |= 0x40; if ((ch >= '0' && ch <= '9') || ((ch|32) >= 'a' && (ch|32) <= 'f')) r |= 0x80; return r; }
API(GetStringTypeW) { U if (a[0] != 1) return 0; for (u32 k = 0; k < a[2]; k++) W16(m, a[3] + 2*k, ctype1(L16(m, a[1] + 2*k))); return 1; }
API(GetStringTypeA) { U if (a[1] != 1) return 0; for (u32 k = 0; k < a[3]; k++) W16(m, a[4] + 2*k, ctype1(m[a[2] + k])); return 1; }
static u32 remap(u32 ch, u32 fl) { if ((fl & 0x100) && ((ch >= 'A' && ch <= 'Z') || (ch >= 0xc0 && ch <= 0xde && ch != 0xd7))) return ch + 32;
    if ((fl & 0x200) && ((ch >= 'a' && ch <= 'z') || (ch >= 0xe0 && ch <= 0xfe && ch != 0xf7))) return ch - 32; return ch; }
API(LCMapStringW) { U if (!a[5]) return a[3]; for (u32 k = 0; k < a[3] && k < a[5]; k++) W16(m, a[4] + 2*k, (u16)remap(L16(m, a[2] + 2*k), a[1])); return a[3]; }
API(LCMapStringA) { U if (!a[5]) return a[3]; for (u32 k = 0; k < a[3] && k < a[5]; k++) m[a[4] + k] = (u8)remap(m[a[2] + k], a[1]); return a[3]; }
/* ---- memory */
API(HeapCreate) { U return 0x200; }
API(HeapAlloc) { U return heap_alloc(a[2], (a[1] & 8) != 0); }
API(HeapFree) { U heap_free(a[2]); return 1; }
API(HeapSize) { U return heap_size(a[2]); }
API(HeapReAlloc) { U u32 old = heap_size(a[2]), k = L32(m, a[2] - 12);
    if (a[3] + 16 <= (1u << k)) { W32(m, a[2] - 16, a[3]); if ((a[1] & 8) && a[3] > old) memset(m + a[2] + old, 0, a[3] - old); return a[2]; }
    if (a[1] & 0x10) return 0;
    u32 p = heap_alloc(a[3], (a[1] & 8) != 0); if (p) { memcpy(m + p, m + a[2], old < a[3] ? old : a[3]); heap_free(a[2]); } return p; }
API(VirtualAlloc) { U u32 p = a[0], n = (a[1] + 0xffff) & ~0xffffu; if (!p) { p = v_next; v_next += n; } mem_map(p, a[1]); return p; }
API(GlobalAlloc) { U return heap_alloc(a[1], (a[0] & 0x40) != 0); }
API(GlobalFree) { U heap_free(a[0]); return 0; }
API(same) { U return a[0]; }
/* ---- time and strings */
API(GetTickCount) { U video_flush(0); return (u32)now_ms(); }
static u32 put_time(u8 *m, u32 p, struct tm *t) {
    u16 v[8] = {(u16)(t->tm_year+1900),(u16)(t->tm_mon+1),(u16)t->tm_wday,(u16)t->tm_mday,(u16)t->tm_hour,(u16)t->tm_min,(u16)t->tm_sec,0};
    memcpy(m + p, v, 16); return 0; }
API(GetLocalTime) { U time_t t = time(0); return put_time(m, a[0], localtime(&t)); }
API(GetSystemTime) { U time_t t = time(0); return put_time(m, a[0], gmtime(&t)); }
API(GetSystemTimeAsFileTime) { U W64(m, a[0], ((u64)time(0) + 11644473600ull)*10000000ull); return 0; }
API(GetTimeZoneInformation) { U memset(m + a[0], 0, 172); return 0; }
API(lstrlenA) { U return a[0] ? (u32)strlen(STR(a[0])) : 0; }
API(lstrcpyA) { U strcpy(STR(a[0]), STR(a[1])); return a[0]; }
API(lstrcpynA) { U if (a[2]) { strncpy(STR(a[0]), STR(a[1]), a[2] - 1); m[a[0] + a[2] - 1] = 0; } return a[0]; }
API(lstrcmpiA) { U return (u32)strcasecmp(STR(a[0]), STR(a[1])); }
API(OutputDebugStringA) { U fprintf(stderr, "[game] %s\n", STR(a[0])); return 0; }
API(CharUpperBuffA) { U for (u32 k = 0; k < a[1]; k++) { u8 *q = m + a[0] + k; if (*q >= 'a' && *q <= 'z') *q -= 32; } return a[1]; }
API(SetEndOfFile) { U FILE *f = fh(a[0]); if (f) { fflush(f); ftruncate(fileno(f), ftell(f)); } return 1; }
API(wsprintfA) { U
    char *o = STR(a[0]); const char *f = STR(a[1]); u32 p = c->esp + 12;
    while (*f) {
        if (*f != '%') { *o++ = *f++; continue; }
        char spec[32]; int k = 0; spec[k++] = *f++;
        while (*f && strchr("-+ #0123456789.", *f) && k < 24) spec[k++] = *f++;
        while (*f == 'l' || *f == 'h') f++;
        char t = *f ? *f++ : 0; if (t == '%') { *o++ = '%'; continue; }
        if (!t) break;
        spec[k++] = t; spec[k] = 0; u32 v = L32(m, p); p += 4;
        o += t == 's' ? sprintf(o, spec, v ? STR(v) : "(null)") : sprintf(o, spec, v);
    }
    *o = 0; return (u32)(o - STR(a[0])); }
API(MessageBoxA) { U fprintf(stderr, "[message box] %s: %s\n", a[2] ? STR(a[2]) : "", a[1] ? STR(a[1]) : ""); return 1; }

static const api apis[] = {
#define E(n,k) {#n, k, api_##n},
    E(CreateFileA,7) E(ReadFile,5) E(WriteFile,5) E(SetFilePointer,4) E(FlushFileBuffers,1) E(CloseHandle,1) E(GetFileAttributesA,1)
    E(GetCurrentDirectoryA,2) E(GetDriveTypeA,1) E(GetVersion,0) E(GetCommandLineA,0) E(GetStartupInfoA,1) E(GetModuleHandleA,1)
    E(GetModuleFileNameA,3) E(GetStdHandle,1) E(GetFileType,1) E(GetLastError,0) E(ExitProcess,1) E(GetEnvironmentStrings,0)
    E(GetEnvironmentStringsW,0) E(GetACP,0) E(GetCPInfo,2) E(MultiByteToWideChar,6) E(WideCharToMultiByte,8) E(GetStringTypeW,4)
    E(GetStringTypeA,5) E(LCMapStringW,6) E(LCMapStringA,6) E(HeapCreate,3) E(HeapAlloc,3) E(HeapFree,3) E(HeapSize,3) E(HeapReAlloc,4)
    E(VirtualAlloc,4) E(GlobalAlloc,2) E(GlobalFree,1) E(GetTickCount,0) E(GetLocalTime,1) E(GetSystemTime,1) E(GetSystemTimeAsFileTime,1)
    E(GetTimeZoneInformation,1) E(lstrlenA,1) E(lstrcpyA,2) E(lstrcpynA,3) E(lstrcmpiA,2) E(OutputDebugStringA,1) E(MessageBoxA,4)
    {"VirtualFree",3,api_one},{"HeapDestroy",1,api_one},{"SetHandleCount",1,api_same},{"GetOEMCP",0,api_GetACP},
    {"FreeEnvironmentStringsA",1,api_one},{"FreeEnvironmentStringsW",1,api_one},{"GlobalLock",1,api_same},{"GlobalUnlock",1,api_one},
    {"GlobalHandle",1,api_same},{"SetUnhandledExceptionFilter",1,api_ok},{"IsBadReadPtr",2,api_ok},{"IsBadWritePtr",2,api_ok},
    {"IsBadCodePtr",1,api_ok},{"LockFile",5,api_one},{"UnlockFile",5,api_one},{"SetStdHandle",2,api_one},
    E(GetPrivateProfileStringA,6) E(WritePrivateProfileStringA,4) E(CharUpperBuffA,2) E(SetEndOfFile,1) E(wsprintfA,-1)
    {"LoadLibraryA",1,api_ok},{"GetProcAddress",2,api_ok},{"SetEnvironmentVariableA",2,api_one},{"FreeResource",1,api_ok},
    {"GetOpenFileNameA",1,api_ok},{"RegCreateKeyExA",9,api_err2},{"RegQueryValueExA",6,api_err2},{"RegSetValueExA",6,api_err2},
    {"CoInitialize",1,api_ok},{"CoUninitialize",0,api_ok},
    {0}
};
typedef struct { const char *dll, *name; const api *a; } thunk;
static thunk thunks[1024]; u32 thunk_count;
u32 com_new(const char *cls, const api *ms, int n, u32 data) {
    static struct { const api *ms; u32 vt; } seen[16]; int k = 0;
    while (seen[k].ms && seen[k].ms != ms) k++;
    if (!seen[k].ms) { seen[k].ms = ms; seen[k].vt = heap_alloc(4*(u32)n, 0);
        for (int j = 0; j < n; j++) { thunk *t = &thunks[thunk_count]; t->dll = cls; t->name = ms[j].name ? ms[j].name : "?"; t->a = ms[j].fn ? &ms[j] : 0;
            W32(g_mem, seen[k].vt + 4*(u32)j, THUNK_BASE + 16*thunk_count++); } }
    u32 o = heap_alloc(16, 1); W32(g_mem, o, seen[k].vt); W32(g_mem, o + 4, data); return o;
}

void thunk_run(CPU *c, u8 *m, u32 idx) {
    thunk *t = &thunks[idx]; const u32 sp = c->esp; u32 a[12];
    for (int k = 0; k < 12; k++) a[k] = L32(m, sp + 4 + 4*(u32)k);
    if (!t->a) {
        fprintf(stderr, "\nstopped: %s!%s is not implemented yet (called from %08x, args %x %x %x %x)\n",
                t->dll, t->name, L32(m, sp), a[0], a[1], a[2], a[3]);
        report(c); exit(5);
    }
    if (g_verbose > 1) fprintf(stderr, "%s(%x, %x, %x, %x)\n", t->name, a[0], a[1], a[2], a[3]);
    u32 r = t->a->fn(c, m, a);
    c->eax = r;
    c->esp = sp + 4 + (t->a->nargs > 0 ? 4*(u32)t->a->nargs : 0);
}
void win32_init(void) {
    const char *v = getenv("RC_VERBOSE"), *u = getenv("CORUM_USER"); g_verbose = v ? atoi(v) : 0;
    getcwd(g_root, sizeof g_root);
    if (u) snprintf(g_user, sizeof g_user, "%s", u);
    else snprintf(g_user, sizeof g_user, "%s%s/userdata", g_beside[0] ? g_beside : g_root, g_beside[0] ? "" : "/..");
    mkdir(g_user, 0755);
    for (u32 k = 0; k < rc_import_count; k++) {
        const rc_import *i = &rc_imports[k]; thunk *t = &thunks[k]; t->dll = i->dll; t->name = i->name;
        for (u32 j = 0; j < sizeof apis/sizeof *apis; j++) if (apis[j].name && !strcmp(apis[j].name, i->name)) t->a = &apis[j];
        const api *const more[] = {user_apis, ddraw_apis, misc_apis, movie_apis, sound_apis};
        for (int q = 0; q < 5; q++) for (const api *j = more[q]; j->name; j++) if (!strcmp(j->name, i->name) && (j->name[0] != '#' || !strcasecmp(i->dll, "dsound.dll"))) t->a = j;
        W32(g_mem, i->iat, THUNK_BASE + 16*k);
    }
    thunk_count = rc_import_count;
}
