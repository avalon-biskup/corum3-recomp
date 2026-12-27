/* SDL window and keyboard, the Windows message queue, USER32/GDI32, and DirectInput. */
#include "runtime.h"
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <time.h>
#define HWND 0x1234u
static SDL_Window *win; static SDL_Renderer *ren; static SDL_Texture *tex; static int tw, th;
static u32 wndproc; static int quit_posted; static u32 *frame; static int shots;
/* All timing goes through this clock, which the test controller can run faster than real time. */
static double speed = 1;
static u64 real_us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (u64)t.tv_sec*1000000 + (u64)t.tv_nsec/1000; }
static u64 base_real, base_game;
u64 now_us(void) { u64 r = real_us(); if (!base_real) base_real = base_game = r; return base_game + (u64)((double)(r - base_real)*speed); }
u64 now_ms(void) { return now_us()/1000; }
static void set_speed(double v) { u64 g = now_us(); base_real = real_us(); base_game = g; speed = v; }
void sleep_ms(u32 ms) { if (ms > 100) ms = 100; if (ms) SDL_Delay((u32)(ms/speed)); }
void pad_init(int chosen); void pad_setting(const char *key, int control); void pad_event(const SDL_Event *e); void pad_keys(u8 *keys); void pad_press(const char *what, int ms);    /* pad.c */
/* What the launcher chose: "key=number" lines in userdata/settings.txt.  width: the picture (640 = 4:3, 768 = 16:10, 848 = 16:9);
   window: window height, 0 = fit the screen; controller: see pad.c, like the pad_ lines.  RC_WIDE overrides the width. */
static struct { int width, window, fullscreen, stretch, smooth, whole, vsync, controller; } set = {640, 0, 0, 0, 0, 0, 0, 0};
static void read_settings(void) {
    static const struct { const char *key; int *v; } keys[] = {{"width", &set.width}, {"window", &set.window}, {"fullscreen", &set.fullscreen},
        {"stretch", &set.stretch}, {"smooth", &set.smooth}, {"whole", &set.whole}, {"vsync", &set.vsync}, {"controller", &set.controller}};
    char p[1100], l[100], k[32]; int v; snprintf(p, sizeof p, "%s/settings.txt", g_user); FILE *f = fopen(p, "r");
    if (f) { while (fgets(l, sizeof l, f)) if (sscanf(l, "%31[a-z0-9_]=%d", k, &v) == 2) { pad_setting(k, v); for (unsigned j = 0; j < sizeof keys/sizeof *keys; j++) if (!strcmp(k, keys[j].key)) *keys[j].v = v; }
        fclose(f); }
    else { snprintf(p, sizeof p, "%s/display.txt", g_user); if ((f = fopen(p, "r"))) { if (fscanf(f, "%d", &v) == 1) set.width = v; fclose(f); } }   /* older versions */
    const char *e = getenv("RC_WIDE"); if (e) set.width = atoi(e);
    wide_set(set.width == 768 || set.width == 848 ? set.width : 640);
}
/* Black bars keep the picture's shape; "stretch" makes the game fill the window (4:3 screens stay centred in a wide one). */
static void fit_picture(int w, int h) { if (set.stretch) SDL_RenderSetLogicalSize(ren, 0, 0); else SDL_RenderSetLogicalSize(ren, w, h); }
void video_init(void) {
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO)) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); exit(1); }
    read_settings();
    int s = 2; SDL_Rect u; if (!SDL_GetDisplayUsableBounds(0, &u) && ((int)rc_w*2 > u.w || 960 > u.h)) s = 1;
#ifdef _WIN32
    if (s == 2 && u.h > 1900 && (int)rc_w*3 <= u.w) s = 3;        /* 4K screens: Windows counts real pixels */
#endif
    int ww = (int)rc_w*s, wh = 480*s;
    if (set.window >= 480) { wh = set.window; if (u.h > 0 && wh > u.h) wh = u.h; ww = wh*(int)rc_w/480; if (u.w > 0 && ww > u.w) { ww = u.w; wh = ww*480/(int)rc_w; } }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, set.smooth ? "linear" : "nearest");
    win = SDL_CreateWindow("Corum III", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, ww, wh, SDL_WINDOW_RESIZABLE | (set.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0));
    ren = SDL_CreateRenderer(win, -1, set.vsync ? SDL_RENDERER_PRESENTVSYNC : 0); if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    if (!win || !ren) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); exit(1); }
#ifdef __linux__
    extern void window_icon(SDL_Window *w); window_icon(win);
#endif
    SDL_RenderSetIntegerScale(ren, set.whole && !set.stretch); fit_picture((int)rc_w, 480);
    pad_init(set.controller);
}
/* Test aids: RC_SHOTS=dir saves a BMP every RC_SHOT_MS; RC_KEYS="3000:Return,3500:Down" presses keys; RC_QUIT_MS ends the run. */
static u64 t0; static u8 fake[SDL_NUM_SCANCODES], keys[SDL_NUM_SCANCODES];
static void save_frame(const char *p) {
    SDL_Surface *s = frame ? SDL_CreateRGBSurfaceWithFormatFrom(frame, tw, th, 32, tw*4, SDL_PIXELFORMAT_ARGB8888) : 0;
    if (s) { SDL_SaveBMP(s, p); SDL_FreeSurface(s); }
}
/* RC_CTL=file: commands appended to the file run live: key NAME [ms] | pad CONTROL [ms] | shot PATH | speed N | poke ADDR VAL | peek ADDR | msg M W L | quit (hex) */
static u64 until[SDL_NUM_SCANCODES];
static void control(void) {
    static const char *path; static int init; static long at; static u64 next; if (!init) { init = 1; path = getenv("RC_CTL"); } if (!path) return;
    u64 t = real_us(); if (t < next) return; next = t + 15000; FILE *f = fopen(path, "r"); if (!f) return; fseek(f, at, SEEK_SET); char l[400], a[300]; int ms; double v;
    while (fgets(l, sizeof l, f) && strchr(l, '\n')) { at = ftell(f); a[0] = 0; ms = 120;
        if (sscanf(l, "key %299s %d", a, &ms) >= 1) {
            for (char *c = a; *c; c++) if (*c == '_') *c = ' ';
            SDL_Scancode k = SDL_GetScancodeFromName(a);
            if (k) until[k] = now_ms() + (u64)ms; else fprintf(stderr, "ctl: no key %s\n", a); }
        else if (sscanf(l, "pad %299s %d", a, &ms) >= 1) pad_press(a, ms);
        else if (sscanf(l, "shot %299s", a) == 1) save_frame(a); else if (sscanf(l, "speed %lf", &v) == 1 && v > 0) set_speed(v); else if (!strncmp(l, "quit", 4)) exit(0);
        else { u32 x, y, z;
            if (sscanf(l, "poke %x %x", &x, &y) == 2) W32(g_mem, x, y);
            else if (sscanf(l, "peek %x", &x) == 1) fprintf(stderr, "peek %x = %x\n", x, L32(g_mem, x));
            else if (sscanf(l, "msg %x %x %x", &x, &y, &z) == 3) post_msg(x, y, z); } }
    fclose(f);
}
static void test_hooks(void) {
    control();
    u64 t = now_ms(); if (!t0) t0 = t; t -= t0;
    static u64 next; const char *dir = getenv("RC_SHOTS"), *iv = getenv("RC_SHOT_MS"), *q = getenv("RC_QUIT_MS"), *k = getenv("RC_KEYS");
    if (dir && frame && t >= next) { next = t + (iv ? (u64)atoi(iv) : 1000); char p[600]; snprintf(p, sizeof p, "%s/shot%04d_%06llu.bmp", dir, shots++, (unsigned long long)t);
        save_frame(p); }
    if (q && t > (u64)atoi(q)) { fprintf(stderr, "test run finished\n"); report(&g_cpu); exit(0); }
    const char *x = getenv("RC_CLOSE_MS"); static int closed; if (x && !closed && t > (u64)atoi(x)) { SDL_Event e = {.type = SDL_QUIT}; SDL_PushEvent(&e); closed = 1; }
    for (int j = 0; j < SDL_NUM_SCANCODES; j++) fake[j] = until[j] > now_ms();
    while (k && *k) { u64 at = strtoull(k, (char **)&k, 10); char nm[32]; int n = 0; if (*k == ':') k++;
        while (*k && *k != ',') { if (n < 31) nm[n++] = *k; k++; } nm[n] = 0; if (*k) k++;
        if (t >= at && t < at + 120) { SDL_Scancode sc = SDL_GetScancodeFromName(nm); if (sc) fake[sc] = 1; } }
}
const u8 *key_state(void) {
    test_hooks();
    const u8 *s = SDL_GetKeyboardState(0); for (int k = 0; k < SDL_NUM_SCANCODES; k++) keys[k] = s[k] | fake[k]; pad_keys(keys); return keys;
}
void video_present(const u8 *bits, int w, int h, int pitch, int bpp, const u32 *pal) {
    if (!tex || w != tw || h != th) {
        if (tex) SDL_DestroyTexture(tex);
        tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h); tw = w; th = h;
        fit_picture(w, h); free(frame); frame = malloc((size_t)(w*h*4)); }
    for (int y = 0; y < h; y++) { const u8 *s = bits + y*pitch; u32 *d = frame + y*w;
        if (bpp == 8) for (int x = 0; x < w; x++) d[x] = pal[s[x]];
        else for (int x = 0; x < w; x++) { u16 v; memcpy(&v, s + 2*x, 2); d[x] = 0xff000000u | (u32)(v >> 11)*255/31 << 16 | (u32)(v >> 5 & 63)*255/63 << 8 | (u32)(v & 31)*255/31; } }
    SDL_UpdateTexture(tex, 0, frame, w*4); SDL_RenderClear(ren);
    int ow = 0, oh = 0; SDL_Rect r, *to = 0;
    if (set.stretch && !SDL_GetRendererOutputSize(ren, &ow, &oh)) { r.h = oh; r.w = h == 480 && w < (int)rc_w ? ow*w/(int)rc_w : ow; r.x = (ow - r.w)/2; r.y = 0; to = &r; }
    SDL_RenderCopy(ren, tex, 0, to); SDL_RenderPresent(ren);
    test_hooks();
}
/* ---- messages */
typedef struct { u32 msg, wp, lp; } wmsg; static wmsg q[256]; static unsigned qh, qt;
void post_msg(u32 msg, u32 wp, u32 lp) { if (qt - qh < 256) q[qt++ & 255] = (wmsg){msg, wp, lp}; }
static u32 send(u32 msg, u32 wp, u32 lp) { if (!wndproc) return 0; u32 a[4] = {HWND, msg, wp, lp}; return guest_call(wndproc, 4, a); }
static const struct { u8 vk; SDL_Scancode sc; } vks[] = { {8,SDL_SCANCODE_BACKSPACE},{9,SDL_SCANCODE_TAB},{13,SDL_SCANCODE_RETURN},{16,SDL_SCANCODE_LSHIFT},{16,SDL_SCANCODE_RSHIFT},
    {17,SDL_SCANCODE_LCTRL},{17,SDL_SCANCODE_RCTRL},{18,SDL_SCANCODE_LALT},{18,SDL_SCANCODE_RALT},{27,SDL_SCANCODE_ESCAPE},{32,SDL_SCANCODE_SPACE},{33,SDL_SCANCODE_PAGEUP},{34,SDL_SCANCODE_PAGEDOWN},
    {35,SDL_SCANCODE_END},{36,SDL_SCANCODE_HOME},{37,SDL_SCANCODE_LEFT},{38,SDL_SCANCODE_UP},{39,SDL_SCANCODE_RIGHT},{40,SDL_SCANCODE_DOWN},{45,SDL_SCANCODE_INSERT},{46,SDL_SCANCODE_DELETE} };
static u32 sc_to_vk(int sc) {
    if (sc >= SDL_SCANCODE_A && sc <= SDL_SCANCODE_Z) return (u32)('A' + sc - SDL_SCANCODE_A);
    if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_9) return (u32)('1' + sc - SDL_SCANCODE_1);
    if (sc == SDL_SCANCODE_0) return '0';
    if (sc >= SDL_SCANCODE_F1 && sc <= SDL_SCANCODE_F12) return (u32)(0x70 + sc - SDL_SCANCODE_F1);
    for (unsigned k = 0; k < sizeof vks/sizeof *vks; k++) if (vks[k].sc == (SDL_Scancode)sc) return vks[k].vk;
    return 0;
}
void pump(void) {
    SDL_Event e; video_flush(0); sound_poll();
    while (SDL_PollEvent(&e)) switch (e.type) {
        case SDL_QUIT: if (quit_posted++) exit(0); post_msg(0x10, 0, 0); break;
        case SDL_KEYDOWN: case SDL_KEYUP: {
            if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_RETURN && (e.key.keysym.mod & KMOD_ALT)) {
                if (!e.key.repeat) SDL_SetWindowFullscreen(win, SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN_DESKTOP ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP); break; }
            u32 vk = sc_to_vk(e.key.keysym.scancode); if (vk) post_msg(e.type == SDL_KEYDOWN ? 0x100 : 0x101, vk, e.type == SDL_KEYDOWN ? 1 : 0xc0000001u); break; }
        case SDL_CONTROLLERDEVICEADDED: case SDL_CONTROLLERDEVICEREMOVED: pad_event(&e); break;
        case SDL_WINDOWEVENT: if (e.window.event == SDL_WINDOWEVENT_EXPOSED) SDL_RenderPresent(ren); break;
    }
    key_state();
}
static void put_msg(u8 *m, u32 p, wmsg *w) { W32(m, p, HWND); W32(m, p+4, w->msg); W32(m, p+8, w->wp); W32(m, p+12, w->lp); W32(m, p+16, (u32)now_ms()); W32(m, p+20, 0); W32(m, p+24, 0); }
API(PeekMessageA) { U pump(); if (qh == qt) return 0; put_msg(m, a[0], &q[qh & 255]); if (a[4] & 1) qh++; return 1; }
API(GetMessageA) { U while (pump(), qh == qt) SDL_Delay(5); wmsg w = q[qh++ & 255]; put_msg(m, a[0], &w); return w.msg != 0x12; }
API(DispatchMessageA) { U return send(L32(m, a[0]+4), L32(m, a[0]+8), L32(m, a[0]+12)); }
API(PostMessageA) { U post_msg(a[1], a[2], a[3]); return 1; }
API(PostQuitMessage) { U post_msg(0x12, a[0], 0); return 0; }
API(RegisterClassA) { U wndproc = L32(m, a[0]+4); return 1; }
API(CreateWindowExA) { U send(1, 0, 0); return HWND; }
API(ShowWindow) { U send(0x1c, 1, 0); return 1; }
API(DestroyWindow) { U send(2, 0, 0); return 1; }
API(handle) { U return 0x2000; }
API(DefWindowProcA) { U if (a[1] == 0x10) send(2, 0, 0); return 0; }
static u32 setr(u8 *m, u32 p, u32 l, u32 t, u32 r, u32 b) { W32(m, p, l); W32(m, p+4, t); W32(m, p+8, r); W32(m, p+12, b); return 1; }
API(SetRect) { U return setr(m, a[0], a[1], a[2], a[3], a[4]); }
API(WindowRect) { U return setr(m, a[1], 0, 0, (u32)scr_w(), 480); }
API(PtInRect) { U s32 x = (s32)a[1], y = (s32)a[2]; return x >= (s32)L32(m, a[0]) && x < (s32)L32(m, a[0]+8) && y >= (s32)L32(m, a[0]+4) && y < (s32)L32(m, a[0]+12); }
API(GetSystemMetrics) { U return a[0] == 0 ? (u32)scr_w() : a[0] == 1 ? 480 : 4; }
API(GetAsyncKeyState) { U const u8 *s = key_state(); u32 vk = a[0];
    for (int k = 4; k < SDL_NUM_SCANCODES; k++) if (s[k] && sc_to_vk(k) == vk) return 0x8000; return 0; }
API(GetSystemPaletteEntries) { U memset(m + a[3], 0, 4*a[2]); return a[2]; }

/* ---- DirectInput: keyboard only */
static const u16 dik[256] = { [0x01]=SDL_SCANCODE_ESCAPE,[0x02]=SDL_SCANCODE_1,SDL_SCANCODE_2,SDL_SCANCODE_3,SDL_SCANCODE_4,SDL_SCANCODE_5,SDL_SCANCODE_6,SDL_SCANCODE_7,SDL_SCANCODE_8,SDL_SCANCODE_9,SDL_SCANCODE_0,
    SDL_SCANCODE_MINUS,SDL_SCANCODE_EQUALS,SDL_SCANCODE_BACKSPACE,SDL_SCANCODE_TAB,SDL_SCANCODE_Q,SDL_SCANCODE_W,SDL_SCANCODE_E,SDL_SCANCODE_R,SDL_SCANCODE_T,SDL_SCANCODE_Y,SDL_SCANCODE_U,SDL_SCANCODE_I,SDL_SCANCODE_O,SDL_SCANCODE_P,
    SDL_SCANCODE_LEFTBRACKET,SDL_SCANCODE_RIGHTBRACKET,SDL_SCANCODE_RETURN,SDL_SCANCODE_LCTRL,SDL_SCANCODE_A,SDL_SCANCODE_S,SDL_SCANCODE_D,SDL_SCANCODE_F,SDL_SCANCODE_G,SDL_SCANCODE_H,SDL_SCANCODE_J,SDL_SCANCODE_K,SDL_SCANCODE_L,
    SDL_SCANCODE_SEMICOLON,SDL_SCANCODE_APOSTROPHE,SDL_SCANCODE_GRAVE,SDL_SCANCODE_LSHIFT,SDL_SCANCODE_BACKSLASH,SDL_SCANCODE_Z,SDL_SCANCODE_X,SDL_SCANCODE_C,SDL_SCANCODE_V,SDL_SCANCODE_B,SDL_SCANCODE_N,SDL_SCANCODE_M,
    SDL_SCANCODE_COMMA,SDL_SCANCODE_PERIOD,SDL_SCANCODE_SLASH,SDL_SCANCODE_RSHIFT,SDL_SCANCODE_KP_MULTIPLY,SDL_SCANCODE_LALT,SDL_SCANCODE_SPACE,SDL_SCANCODE_CAPSLOCK,SDL_SCANCODE_F1,SDL_SCANCODE_F2,SDL_SCANCODE_F3,SDL_SCANCODE_F4,
    SDL_SCANCODE_F5,SDL_SCANCODE_F6,SDL_SCANCODE_F7,SDL_SCANCODE_F8,SDL_SCANCODE_F9,SDL_SCANCODE_F10,[0x47]=SDL_SCANCODE_KP_7,SDL_SCANCODE_KP_8,SDL_SCANCODE_KP_9,SDL_SCANCODE_KP_MINUS,SDL_SCANCODE_KP_4,SDL_SCANCODE_KP_5,SDL_SCANCODE_KP_6,
    SDL_SCANCODE_KP_PLUS,SDL_SCANCODE_KP_1,SDL_SCANCODE_KP_2,SDL_SCANCODE_KP_3,SDL_SCANCODE_KP_0,SDL_SCANCODE_KP_PERIOD,[0x57]=SDL_SCANCODE_F11,SDL_SCANCODE_F12,[0x9c]=SDL_SCANCODE_KP_ENTER,SDL_SCANCODE_RCTRL,[0xb8]=SDL_SCANCODE_RALT,
    [0xc7]=SDL_SCANCODE_HOME,SDL_SCANCODE_UP,SDL_SCANCODE_PAGEUP,[0xcb]=SDL_SCANCODE_LEFT,[0xcd]=SDL_SCANCODE_RIGHT,[0xcf]=SDL_SCANCODE_END,SDL_SCANCODE_DOWN,SDL_SCANCODE_PAGEDOWN,SDL_SCANCODE_INSERT,SDL_SCANCODE_DELETE };
API(dev_GetDeviceState) { U memset(m + a[2], 0, a[1]); if (a[1] != 256) return 0x80004005u;
    const u8 *s = key_state(); for (u32 k = 0; k < 256; k++) if (dik[k] && s[dik[k]]) m[a[2] + k] = 0x80; return 0; }
static const api dev_m[27] = { {"QueryInterface",3,api_qi},{"AddRef",1,api_one},{"Release",1,api_ok},{"GetCapabilities"},{"EnumObjects"},{"GetProperty"},{"SetProperty",3,api_ok},
    {"Acquire",1,api_ok},{"Unacquire",1,api_ok},{"GetDeviceState",3,api_dev_GetDeviceState},{"GetDeviceData"},{"SetDataFormat",2,api_ok},{"SetEventNotification",2,api_ok},
    {"SetCooperativeLevel",3,api_ok},[25]={"Poll",1,api_ok} };
API(di_CreateDevice) { U W32(m, a[2], com_new("IDirectInputDevice", dev_m, 27, 0)); return 0; }
static const api di_m[8] = { {"QueryInterface",3,api_qi},{"AddRef",1,api_one},{"Release",1,api_ok},{"CreateDevice",4,api_di_CreateDevice},{"EnumDevices",5,api_ok},{"GetDeviceStatus"},{"RunControlPanel"},{"Initialize",3,api_ok} };
API(DirectInputCreateA) { U W32(m, a[2], com_new("IDirectInput", di_m, 8, 0)); return 0; }

#define E(n,k) {#n, k, api_##n},
const api user_apis[] = { E(PeekMessageA,5) E(GetMessageA,4) E(DispatchMessageA,1) E(PostMessageA,4) E(PostQuitMessage,1) E(RegisterClassA,1) E(CreateWindowExA,12)
    E(ShowWindow,2) E(DestroyWindow,1) E(DefWindowProcA,4) E(SetRect,5) E(GetSystemMetrics,1) E(GetAsyncKeyState,1) E(PtInRect,3) E(GetSystemPaletteEntries,4)
    {"TranslateMessage",1,api_one},{"TranslateAcceleratorA",3,api_ok},{"LoadAcceleratorsA",2,api_handle},{"LoadIconA",2,api_handle},{"LoadCursorA",2,api_handle},
    {"GetStockObject",1,api_handle},{"SelectObject",2,api_handle},{"SetBkColor",2,api_ok},{"SetBkMode",2,api_one},{"SetTextColor",2,api_ok},{"TextOutA",5,api_one},
    {"UpdateWindow",1,api_one},{"GetWindowRect",2,api_WindowRect},{"GetClientRect",2,api_WindowRect},{"ClientToScreen",2,api_one},{"SetWindowPos",7,api_one},
    {"GetDC",1,api_handle},{"ReleaseDC",2,api_one},{"SetCursor",1,api_ok},{"ShowCursor",1,api_ok},{0} };
const api misc_apis[] = { E(DirectInputCreateA,4){0} };

void app_error(const char *msg) { fprintf(stderr, "%s\n", msg); SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Corum III", msg, 0); }
