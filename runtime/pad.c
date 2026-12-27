/* Game controllers: buttons and sticks press the game's own keys, so the game sees a keyboard. */
#include "runtime.h"
#define SDL_MAIN_HANDLED
#include <SDL.h>
#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>
#endif
static SDL_GameController *pads[8]; static int choice = -1;
/* What the launcher's Buttons window can change: a game key and its control, SDL's button number or a trigger. The left stick and the D-pad always move.
   X acts and confirms, Z goes back, Escape is the menu, D hides the status display, 1 to 5 use the quick items. */
enum { LEFT_TRIGGER = 30, RIGHT_TRIGGER = 31 };
static struct { const char *setting; SDL_Scancode k; int control; } map[] = {
    {"pad_act", SDL_SCANCODE_X, SDL_CONTROLLER_BUTTON_A}, {"pad_back", SDL_SCANCODE_Z, SDL_CONTROLLER_BUTTON_B},
    {"pad_c", SDL_SCANCODE_C, SDL_CONTROLLER_BUTTON_X}, {"pad_s", SDL_SCANCODE_S, SDL_CONTROLLER_BUTTON_Y},
    {"pad_menu", SDL_SCANCODE_ESCAPE, SDL_CONTROLLER_BUTTON_START}, {"pad_status", SDL_SCANCODE_D, SDL_CONTROLLER_BUTTON_BACK},
    {"pad_item1", SDL_SCANCODE_1, SDL_CONTROLLER_BUTTON_LEFTSHOULDER}, {"pad_item2", SDL_SCANCODE_2, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER},
    {"pad_item3", SDL_SCANCODE_3, LEFT_TRIGGER}, {"pad_item4", SDL_SCANCODE_4, RIGHT_TRIGGER}, {"pad_item5", SDL_SCANCODE_5, SDL_CONTROLLER_BUTTON_RIGHTSTICK} };
void pad_setting(const char *key, int control) { for (unsigned i = 0; i < sizeof map/sizeof *map; i++) if (!strcmp(key, map[i].setting)) map[i].control = control; }
static int held(SDL_GameController *c, int control) {
    if (control == LEFT_TRIGGER || control == RIGHT_TRIGGER) return SDL_GameControllerGetAxis(c, control == LEFT_TRIGGER ? SDL_CONTROLLER_AXIS_TRIGGERLEFT : SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 10000;
    return control >= 0 && control < SDL_CONTROLLER_BUTTON_MAX && SDL_GameControllerGetButton(c, (SDL_GameControllerButton)control);
}
/* The launcher's "controller" setting: 0 any, -1 none, else this maker and model. */
static int model(int index) { return (int)((u32)SDL_JoystickGetDeviceVendor(index) << 16 | SDL_JoystickGetDeviceProduct(index)); }

/* Tests: RC_PAD=NAME,VENDOR,PRODUCT (hex) plugs in a made-up controller; "pad" lines in the RC_CTL file press it. */
static SDL_Joystick *fake; static u64 until_b[SDL_CONTROLLER_BUTTON_MAX], until_a[SDL_CONTROLLER_AXIS_MAX];
static void plug_fake(void) {
    static char name[64]; unsigned v = 0, p = 0; const char *e = getenv("RC_PAD"); if (!e || sscanf(e, "%63[^,],%x,%x", name, &v, &p) < 1) return;
    SDL_VirtualJoystickDesc d = {.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION, .type = SDL_JOYSTICK_TYPE_GAMECONTROLLER, .naxes = SDL_CONTROLLER_AXIS_MAX, .nbuttons = SDL_CONTROLLER_BUTTON_MAX,
        .vendor_id = (Uint16)v, .product_id = (Uint16)p, .button_mask = (1u << SDL_CONTROLLER_BUTTON_MAX) - 1, .axis_mask = (1u << SDL_CONTROLLER_AXIS_MAX) - 1, .name = name};
    int i = SDL_JoystickAttachVirtualEx(&d); if (i < 0 || !(fake = SDL_JoystickOpen(i))) { fprintf(stderr, "RC_PAD: %s\n", SDL_GetError()); return; }
    SDL_JoystickSetVirtualAxis(fake, SDL_CONTROLLER_AXIS_TRIGGERLEFT, -32768); SDL_JoystickSetVirtualAxis(fake, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, -32768);
}
void pad_press(const char *what, int ms) {      /* a button name, or an axis and its direction: leftx- lefty+ */
    char n[32]; snprintf(n, sizeof n, "%s", what); size_t l = strlen(n); int sign = l && n[l-1] == '-' ? -1 : l && n[l-1] == '+' ? 1 : 0; if (sign) n[l-1] = 0;
    int b = sign ? -1 : SDL_GameControllerGetButtonFromString(n), a = sign ? SDL_GameControllerGetAxisFromString(n) : -1;
    if (fake && b >= 0) { SDL_JoystickSetVirtualButton(fake, b, 1); until_b[b] = now_ms() + (u64)ms; }
    else if (fake && a >= 0) { SDL_JoystickSetVirtualAxis(fake, a, (Sint16)(sign*32767)); until_a[a] = now_ms() + (u64)ms; }
    else fprintf(stderr, "ctl: no pad control %s\n", what);
}
static void release_fake(void) {
    if (!fake) return; u64 t = now_ms();
    for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX; b++) if (until_b[b] && t > until_b[b]) { until_b[b] = 0; SDL_JoystickSetVirtualButton(fake, b, 0); }
    for (int a = 0; a < SDL_CONTROLLER_AXIS_MAX; a++) if (until_a[a] && t > until_a[a]) { until_a[a] = 0; SDL_JoystickSetVirtualAxis(fake, a, a >= SDL_CONTROLLER_AXIS_TRIGGERLEFT ? -32768 : 0); }
}

void pad_init(int chosen) {
    choice = chosen; if (choice == -1) return;
    if (getenv("RC_PAD")) SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER)) { fprintf(stderr, "controllers: %s\n", SDL_GetError()); choice = -1; return; }
    plug_fake();
}
void pad_event(const SDL_Event *e) {
    if (e->type == SDL_CONTROLLERDEVICEADDED && (!choice || model(e->cdevice.which) == choice)) {
        if (SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(e->cdevice.which))) return;     /* already open */
        for (int j = 0; j < 8; j++) if (!pads[j]) { if ((pads[j] = SDL_GameControllerOpen(e->cdevice.which))) fprintf(stderr, "controller: %s\n", SDL_GameControllerName(pads[j])); break; } }
    else if (e->type == SDL_CONTROLLERDEVICEREMOVED)
        for (int j = 0; j < 8; j++) if (pads[j] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pads[j])) == e->cdevice.which) { SDL_GameControllerClose(pads[j]); pads[j] = 0; }
}
/* Adds the keys that controllers hold down. */
void pad_keys(u8 *keys) {
    release_fake();
    for (int j = 0; j < 8; j++) { SDL_GameController *c = pads[j]; if (!c) continue;
        for (unsigned k = 0; k < sizeof map/sizeof *map; k++) if (held(c, map[k].control)) keys[map[k].k] = 1;
        for (int d = 0; d < 4; d++) { static const SDL_Scancode way[] = {SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT};
            if (held(c, SDL_CONTROLLER_BUTTON_DPAD_UP + d)) keys[way[d]] = 1; }
        float x = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTX), y = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTY), d = x*x + y*y;
        if (d > 12000.f*12000.f) {             /* eight equal directions: an axis counts from 22.5 degrees */
            if (x*x > .1464f*d) keys[x < 0 ? SDL_SCANCODE_LEFT : SDL_SCANCODE_RIGHT] = 1;
            if (y*y > .1464f*d) keys[y < 0 ? SDL_SCANCODE_UP : SDL_SCANCODE_DOWN] = 1; } }
}

/* --controllers, for the launchers: prints "model name" lines and an empty line at the start and after each change, until its input closes.
   Between a '+' and a '-' on its input it also prints "! model control" for each press the Buttons window can use. */
static SDL_atomic_t listening;
static int SDLCALL read_input(void *p) { (void)p; for (int c; (c = fgetc(stdin)) != EOF;) if (c == '+' || c == '-') SDL_AtomicSet(&listening, c == '+'); _Exit(0); }
static int usable(int control) { return control != SDL_CONTROLLER_BUTTON_GUIDE && (control < SDL_CONTROLLER_BUTTON_DPAD_UP || control > SDL_CONTROLLER_BUTTON_DPAD_RIGHT); }
static void report_presses(void) {
    static u32 before[8]; static int on, ticks; int now_on = SDL_AtomicGet(&listening);
    if (now_on != on) { on = now_on; ticks = 0; SDL_Event e = {.type = SDL_CONTROLLERDEVICEADDED};
        for (int j = 0; j < 8; j++) if (pads[j]) { SDL_GameControllerClose(pads[j]); pads[j] = 0; }
        for (int i = 0; on && i < SDL_NumJoysticks(); i++) if (SDL_IsGameController(i)) { e.cdevice.which = i; pad_event(&e); }
        for (int j = 0; j < 8; j++) before[j] = ~0u; }     /* what is already held doesn't count */
    const char *test = getenv("RC_PAD_PRESS"); if (on && test && ++ticks == 40) pad_press(test, 200);
    for (int j = 0; j < 8; j++) { if (!pads[j]) continue; u32 h = 0; SDL_Joystick *s = SDL_GameControllerGetJoystick(pads[j]);
        for (int c = 0; c < 32; c++) if (usable(c) && held(pads[j], c)) h |= 1u << c;
        for (int c = 0; c < 32; c++) if (h & ~before[j] & 1u << c) printf("! %d %d\n", (int)((u32)SDL_JoystickGetVendor(s) << 16 | SDL_JoystickGetProduct(s)), c);
        before[j] = h; }
}
int pad_watch(void) {
    SDL_SetMainReady(); SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1"); if (SDL_Init(SDL_INIT_GAMECONTROLLER)) return 1;
    choice = 0; plug_fake(); SDL_DetachThread(SDL_CreateThread(read_input, "input", 0));
    char last[2048] = "?", now[2048];
    for (;;) {
        int fast = SDL_AtomicGet(&listening);
#ifdef __APPLE__
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, fast ? .015 : .3, 0);       /* macOS announces controllers there */
#else
        SDL_Delay(fast ? 15 : 300);
#endif
        release_fake(); SDL_GameControllerUpdate();
        for (SDL_Event e; SDL_PollEvent(&e);) if (e.type == SDL_CONTROLLERDEVICEREMOVED || (fast && e.type == SDL_CONTROLLERDEVICEADDED)) pad_event(&e);
        report_presses(); size_t n = 0; now[0] = 0;
        for (int i = 0; i < SDL_NumJoysticks() && n < sizeof now - 200; i++) if (SDL_IsGameController(i) && model(i) != 0 && model(i) != -1) {
            const char *s = SDL_GameControllerNameForIndex(i); n += (size_t)snprintf(now + n, 150, "%d %.120s", model(i), s ? s : "Controller"); now[n++] = '\n'; now[n] = 0; }
        if (strcmp(last, now)) { strcpy(last, now); printf("%s\n", now); }
        if (fflush(stdout)) return 0;
    }
}
