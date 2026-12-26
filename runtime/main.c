/* Guest memory, dispatch, crash reports and entry point. */
#include "runtime.h"
#include <unistd.h>
#ifdef _WIN32
#include <windows.h>
#define STACKTRACE()
#else
#include <sys/mman.h>
#include <signal.h>
#include <execinfo.h>
#define STACKTRACE() do { void *bt[40]; backtrace_symbols_fd(bt, backtrace(bt, 40), 2); } while (0)
#endif

static rc_fn *g_dispatch;                       /* indexed by addr - image base */
CPU g_cpu; u8 *g_mem;

u32 mem_map(u32 addr, u32 size) {
    u32 a = addr & ~0x3fffu; u64 e = ((u64)addr + size + 0x3fff) & ~0x3fffull;
#ifdef _WIN32
    if (!VirtualAlloc(g_mem + a, (size_t)(e - a), MEM_COMMIT, PAGE_READWRITE)) { app_error("Out of memory."); exit(1); }
#else
    if (mprotect(g_mem + a, e - a, PROT_READ|PROT_WRITE)) { perror("mprotect"); exit(1); }
#endif
    return addr;
}
void report(CPU *c) {
    fprintf(stderr, "eax=%08x ecx=%08x edx=%08x ebx=%08x esp=%08x ebp=%08x esi=%08x edi=%08x\n",
            c->eax, c->ecx, c->edx, c->ebx, c->esp, c->ebp, c->esi, c->edi);
    fprintf(stderr, "last functions entered:");
    for (u32 k = 24; k; k--) fprintf(stderr, " %x", c->trace[(c->ti - k) & 255]);
    fprintf(stderr, "\n");
}
_Noreturn void rc_trap(CPU *c, u32 addr, const char *why) {
    fprintf(stderr, "\n*** TRAP at %08x: %s\n", addr, why); report(c);
    STACKTRACE();
#ifndef __APPLE__
    app_error("The game stopped with an error. Please send the file corum3.log.");
#endif
    _exit(3);
}
#ifdef _WIN32
static LONG WINAPI on_fault(EXCEPTION_POINTERS *x) {
    EXCEPTION_RECORD *r = x->ExceptionRecord; fprintf(stderr, "\n*** exception %08lx at program offset %llx", r->ExceptionCode, (u64)r->ExceptionAddress - (u64)GetModuleHandleW(0));
    if (r->ExceptionCode == EXCEPTION_ACCESS_VIOLATION) {
        u64 off = r->ExceptionInformation[1] - (u64)g_mem;
        if (off < (1ull << 32)) fprintf(stderr, ", guest address %08llx", off);
        else fprintf(stderr, ", address %llx", (u64)r->ExceptionInformation[1]);
    }
    fprintf(stderr, "\n"); report(&g_cpu);
    app_error("The game stopped with an error. Please send the file corum3.log.");
    _exit(4);
}
#else
static void on_fault(int sig, siginfo_t *si, void *u) {
    (void)u; intptr_t off = (u8 *)si->si_addr - g_mem;
    fprintf(stderr, "\n*** signal %d, ", sig);
    if (off >= 0 && off < (1ll << 32)) fprintf(stderr, "guest address %08llx\n", (long long)off);
    else fprintf(stderr, "host address %p\n", si->si_addr);
    report(&g_cpu);
    STACKTRACE();
    _exit(4);
}
#endif
void rc_call(CPU *c, u8 *m, u32 addr) {
    if (addr - rc_image_base < rc_image_size) {
        rc_fn f = g_dispatch[addr - rc_image_base];
        if (f) { f(c, m); return; }
        fprintf(stderr, "\nmissed code target %x: add it to extra.txt and retranslate\n", addr);
        rc_trap(c, addr, "indirect call to untranslated code");
    }
    if (addr >= THUNK_BASE && addr < THUNK_BASE + thunk_count*16) { thunk_run(c, m, (addr - THUNK_BASE)/16); return; }
    rc_trap(c, addr, "indirect call outside the program");
}
/* Call guest code from the host (stdcall: the callee pops its arguments). */
u32 guest_call(u32 fn, int n, const u32 *args) {
    CPU *c = &g_cpu; u8 *m = g_mem;
    for (int k = n; k--;) PUSH(args[k]);
    PUSH(0xdeadbeefu);
    rc_call(c, m, fn);
    return c->eax;
}
double rc_ld80(const u8 *m, u32 a) {
    u64 f = L64(m, a); u16 e = L16(m, a + 8);
    double v = (e & 0x7fff) || f ? ldexp((double)f, (e & 0x7fff) - 16383 - 63) : 0.0;
    return e >> 15 ? -v : v;
}
void rc_st80(u8 *m, u32 a, double v) {
    int e = 0; double x = frexp(fabs(v), &e);
    u64 f = x ? (u64)ldexp(x, 64) : 0;
    W64(m, a, f); W16(m, a + 8, (u16)((x ? e + 16382 : 0) | (signbit(v) ? 0x8000 : 0)));
}
void runtime_init(const char *exe) {
#ifdef _WIN32
    g_mem = VirtualAlloc(0, 1ull << 32, MEM_RESERVE, PAGE_NOACCESS); if (!g_mem) { app_error("Could not reserve memory. 64-bit Windows is needed."); exit(1); }
    SetUnhandledExceptionFilter(on_fault);
#else
    g_mem = mmap(0, 1ull << 32, PROT_NONE, MAP_PRIVATE|MAP_ANON|MAP_NORESERVE, -1, 0);
    if (g_mem == MAP_FAILED) { perror("mmap"); exit(1); }
    struct sigaction sa = {0}; sa.sa_sigaction = on_fault; sa.sa_flags = SA_SIGINFO;
    sigaction(SIGSEGV, &sa, 0); sigaction(SIGBUS, &sa, 0);
#endif
    FILE *f = fopen(exe, "rb"); if (!f) { perror(exe); exit(1); }
    static u8 hdr[4096]; fread(hdr, 1, sizeof hdr, f);
    u32 pe = L32(hdr, 0x3c), n = L16(hdr, pe + 6), sec = pe + 24 + L16(hdr, pe + 20);
    mem_map(rc_image_base, rc_image_size);
    memcpy(g_mem + rc_image_base, hdr, sizeof hdr);
    for (u32 k = 0; k < n; k++, sec += 40) {
        u32 vs = L32(hdr, sec+8), va = L32(hdr, sec+12), rs = L32(hdr, sec+16), rp = L32(hdr, sec+20);
        (void)vs; if (va + rs > rc_image_size) rs = rc_image_size - va;
        fseek(f, rp, SEEK_SET); fread(g_mem + rc_image_base + va, 1, rs, f);
    }
    fclose(f);
    g_dispatch = calloc(rc_image_size, sizeof *g_dispatch);
    for (u32 k = 0; k < rc_entry_count; k++) g_dispatch[rc_entries[k].addr - rc_image_base] = rc_entries[k].fn;
    /* 1 MB stack and a TEB with an empty exception chain */
    mem_map(STACK_TOP - 0x100000, 0x100000); mem_map(TEB, 0x1000);
    g_cpu.esp = STACK_TOP - 64; g_cpu.fs = TEB; g_cpu.fcw = 0x27f;
    W32(g_mem, TEB, 0xffffffffu); W32(g_mem, TEB + 4, STACK_TOP); W32(g_mem, TEB + 0x18, TEB);
    win32_init();
}
#ifndef NO_MAIN
/* Started without a folder: look next to the program, then in the current folder's parent. */
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
/* Go into the game folder.  Saves belong next to it as the player sees it, even when it is a link to somewhere else. */
char g_beside[1024];
static int enter(const char *d) {
    char from[1024], full[2048]; if (!getcwd(from, sizeof from)) from[0] = 0;
    if (chdir(d)) return 0;
    if (access("Corum3.exe", R_OK)) { if (from[0]) (void)!chdir(from); return 0; }
    int absolute = d[0] == '/' || d[0] == '\\' || (d[0] && d[1] == ':');
    snprintf(full, sizeof full, "%s%s%s", absolute ? "" : from, absolute ? "" : "/", d);
    size_t n = strlen(full); while (n && strchr("/\\", full[n-1])) full[--n] = 0;
    char *q = full + n; while (q > full && !strchr("/\\", q[-1])) q--;
    if (q > full + 1 && strcmp(q, ".") && strcmp(q, "..") && (size_t)(q - full) < sizeof g_beside) { q[-1] = 0; strcpy(g_beside, full); }
    return 1;
}
#ifdef _WIN32
extern void win_start(char *dir, unsigned n);
static int find_game(void) {
    char d[1024], p[1100]; win_start(d, sizeof d);
    snprintf(p, sizeof p, "%s\\CORUM3", d); if (enter(p)) return 1;
    snprintf(p, sizeof p, "%s\\..\\CORUM3", d); if (enter(p)) return 1;
    return enter(d);
}
#elif defined __linux__
extern void linux_start(char *dir, unsigned n);
static int find_game(void) {
    char d[1024], p[1100]; linux_start(d, sizeof d);
    snprintf(p, sizeof p, "%s/CORUM3", d); if (enter(p)) return 1;
    snprintf(p, sizeof p, "%s/../CORUM3", d); if (enter(p)) return 1;
    return enter(d) || enter("CORUM3") || enter("../CORUM3");
}
#else
static int find_game(void) {
    char p[1024], *q; u32 n = sizeof p;
    if (!_NSGetExecutablePath(p, &n) && (q = strstr(p, ".app/Contents/"))) {
        *q = 0; if ((q = strrchr(p, '/'))) { snprintf(q, sizeof p - (size_t)(q - p), "/CORUM3"); if (enter(p)) return 1; } }
    return enter("../CORUM3");
}
#endif
int main(int argc, char **argv) {
    extern int pad_watch(void); if (argc > 1 && !strcmp(argv[1], "--controllers")) return pad_watch();
    if (argc > 1) { if (!enter(argv[1])) { fprintf(stderr, "%s: Corum3.exe not found\n", argv[1]); return 1; } }
    else if (!find_game()) { app_error("The CORUM3 game folder was not found. Put it next to this program."); return 1; }
    runtime_init("Corum3.exe");
    video_init();
    CPU *c = &g_cpu; u8 *m = g_mem;
    PUSH(0xdeadbeefu);
    rc_call(c, m, rc_image_entry);
    return 0;
}
#endif
