/* Game controllers: buttons and sticks press the game's own keys, so the game sees a keyboard. */
#include "runtime.h"
#define SDL_MAIN_HANDLED
#include <SDL.h>
#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>
#endif
static SDL_GameController *pads[8]; static int choice = -1;
/* The game's keys: X acts and confirms, Z goes back, Escape is the menu, D hides the status display, 1 to 5 use the quick items. */
static const struct { SDL_GameControllerButton b; SDL_Scancode k; } map[] = {
    {SDL_CONTROLLER_BUTTON_DPAD_UP, SDL_SCANCODE_UP}, {SDL_CONTROLLER_BUTTON_DPAD_DOWN, SDL_SCANCODE_DOWN},
    {SDL_CONTROLLER_BUTTON_DPAD_LEFT, SDL_SCANCODE_LEFT}, {SDL_CONTROLLER_BUTTON_DPAD_RIGHT, SDL_SCANCODE_RIGHT},
    {SDL_CONTROLLER_BUTTON_A, SDL_SCANCODE_X}, {SDL_CONTROLLER_BUTTON_B, SDL_SCANCODE_Z}, {SDL_CONTROLLER_BUTTON_X, SDL_SCANCODE_C}, {SDL_CONTROLLER_BUTTON_Y, SDL_SCANCODE_S},
    {SDL_CONTROLLER_BUTTON_START, SDL_SCANCODE_ESCAPE}, {SDL_CONTROLLER_BUTTON_BACK, SDL_SCANCODE_D},
    {SDL_CONTROLLER_BUTTON_LEFTSHOULDER, SDL_SCANCODE_1}, {SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, SDL_SCANCODE_2}, {SDL_CONTROLLER_BUTTON_RIGHTSTICK, SDL_SCANCODE_5} };
/* The launcher's "controller" setting: 0 any, -1 none, else this maker and model. */
static int model(int index) { return (int)((u32)SDL_JoystickGetDeviceVendor(index) << 16 | SDL_JoystickGetDeviceProduct(index)); }

/* Tests: RC_PAD=NAME,VENDOR,PRODUCT (hex) plugs in a made-up controller; "pad" lines in the RC_CTL file press it. */
static SDL_Joystick *fake; static u64 until_b[SDL_CONTROLLER_BUTTON_MAX], until_a[SDL_CONTROLLER_AXIS_MAX];
static void plug_fake(void) {
    static char name[64]; unsigned v = 0, p = 0; const char *e = getenv("RC_PAD"); if (!e || sscanf(e, "%63[^,],%x,%x", name, &v, &p) < 1) return;
    SDL_VirtualJoystickDesc d = {.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION, .type = SDL_JOYSTICK_TYPE_GAMECONTROLLER, .naxes = SDL_CONTROLLER_AXIS_MAX, .nbuttons = SDL_CONTROLLER_BUTTON_MAX,
        .vendor_id = (Uint16)v, .product_id = (Uint16)p, .button_mask = (1u << SDL_CONTROLLER_BUTTON_MAX) - 1, .axis_mask = (1u << SDL_CONTROLLER_AXIS_MAX) - 1, .name = name};
    int i = SDL_JoystickAttachVirtualEx(&d); if (i < 0 || !(fake = SDL_JoystickOpen(i))) fprintf(stderr, "RC_PAD: %s\n", SDL_GetError());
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
    for (int a = 0; a < SDL_CONTROLLER_AXIS_MAX; a++) if (until_a[a] && t > until_a[a]) { until_a[a] = 0; SDL_JoystickSetVirtualAxis(fake, a, 0); }
}

void pad_init(int chosen) {
    choice = chosen; if (choice == -1) return;
    if (getenv("RC_PAD")) SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER)) { fprintf(stderr, "controllers: %s\n", SDL_GetError()); choice = -1; return; }
    plug_fake();
}
void pad_event(const SDL_Event *e) {
    if (e->type == SDL_CONTROLLERDEVICEADDED && (!choice || model(e->cdevice.which) == choice)) {
        for (int j = 0; j < 8; j++) if (!pads[j]) { if ((pads[j] = SDL_GameControllerOpen(e->cdevice.which))) fprintf(stderr, "controller: %s\n", SDL_GameControllerName(pads[j])); break; } }
    else if (e->type == SDL_CONTROLLERDEVICEREMOVED)
        for (int j = 0; j < 8; j++) if (pads[j] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pads[j])) == e->cdevice.which) { SDL_GameControllerClose(pads[j]); pads[j] = 0; }
}
/* Adds the keys that controllers hold down. */
void pad_keys(u8 *keys) {
    release_fake();
    for (int j = 0; j < 8; j++) { SDL_GameController *c = pads[j]; if (!c) continue;
        for (unsigned k = 0; k < sizeof map/sizeof *map; k++) if (SDL_GameControllerGetButton(c, map[k].b)) keys[map[k].k] = 1;
        float x = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTX), y = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTY), d = x*x + y*y;
        if (d > 12000.f*12000.f) {             /* eight equal directions: an axis counts from 22.5 degrees */
            if (x*x > .1464f*d) keys[x < 0 ? SDL_SCANCODE_LEFT : SDL_SCANCODE_RIGHT] = 1;
            if (y*y > .1464f*d) keys[y < 0 ? SDL_SCANCODE_UP : SDL_SCANCODE_DOWN] = 1; }
        if (SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 10000) keys[SDL_SCANCODE_3] = 1;
        if (SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 10000) keys[SDL_SCANCODE_4] = 1; }
}

/* --controllers, for the launchers: prints "model name" lines and an empty line at the start and after each change, until its input closes. */
static int SDLCALL wait_end(void *p) { (void)p; while (fgetc(stdin) != EOF) {} _Exit(0); }
int pad_watch(void) {
    SDL_SetMainReady(); if (SDL_Init(SDL_INIT_GAMECONTROLLER)) return 1;
    plug_fake(); SDL_DetachThread(SDL_CreateThread(wait_end, "end", 0));
    char last[2048] = "?", now[2048];
    for (;;) {
#ifdef __APPLE__
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, .3, 0);       /* macOS announces controllers there */
#else
        SDL_Delay(300);
#endif
        SDL_GameControllerUpdate(); SDL_FlushEvents(SDL_FIRSTEVENT, SDL_LASTEVENT); size_t n = 0; now[0] = 0;
        for (int i = 0; i < SDL_NumJoysticks() && n < sizeof now - 200; i++) if (SDL_IsGameController(i) && model(i) != 0 && model(i) != -1) {
            const char *s = SDL_GameControllerNameForIndex(i); n += (size_t)snprintf(now + n, 150, "%d %.120s", model(i), s ? s : "Controller"); now[n++] = '\n'; now[n] = 0; }
        if (strcmp(last, now)) { strcpy(last, now); printf("%s\n", now); if (fflush(stdout)) return 0; }
    }
}
