/* Linux version of launcher.m, drawn with SDL (and its built-in test font) so it needs no toolkit,
   plus the start-up chores Linux needs. */
#include "runtime.h"
#include <SDL.h>
#include <SDL_test_font.h>
#include <unistd.h>
static void text(SDL_Renderer *r, int x, int y, int s, u32 rgb, const char *t) {      /* 8x8 letters, s times larger */
    SDL_RenderSetScale(r, (float)s, (float)s);
    SDL_SetRenderDrawColor(r, (Uint8)(rgb >> 16), (Uint8)(rgb >> 8), (Uint8)rgb, 255);
    SDLTest_DrawString(r, (float)x/(float)s, (float)y/(float)s, t); SDL_RenderSetScale(r, 1, 1);
}
static void box(SDL_Renderer *r, SDL_Rect b, u32 rgb, int fill) {
    SDL_SetRenderDrawColor(r, (Uint8)(rgb >> 16), (Uint8)(rgb >> 8), (Uint8)rgb, 255);
    if (fill) SDL_RenderFillRect(r, &b); else SDL_RenderDrawRect(r, &b);
}
void window_icon(SDL_Window *w) {
    const char *d = getenv("APPDIR"); char p[1100]; if (!d) return;
    snprintf(p, sizeof p, "%s/icon.bmp", d); SDL_Surface *s = SDL_LoadBMP(p); if (s) { SDL_SetWindowIcon(w, s); SDL_FreeSurface(s); }
}
/* The window shown before the game: pick the picture shape.  Returns the chosen width, or 0 to quit. */
int launcher(int width) {
    static const int w[3] = {640, 768, 848};
    static const char *const t[3] = {"Original (4:3)", "Widescreen (16:10)", "Widescreen (16:9)"};
    const SDL_Rect play = {250, 262, 190, 44}, quit = {40, 262, 190, 44};
    int pick = 0, result = -1; for (int k = 0; k < 3; k++) if (w[k] == width) pick = k;
    SDL_Window *win = SDL_CreateWindow("Corum III", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 480, 330, 0);
    SDL_Renderer *r = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE) : 0;
    if (!r) { if (win) SDL_DestroyWindow(win); return width; }                         /* no launcher: start with the last choice */
    window_icon(win); SDL_RaiseWindow(win);
    while (result < 0) {
        box(r, (SDL_Rect){0, 0, 480, 330}, 0x1c1a18, 1);
        text(r, 40, 24, 3, 0xf0a030, "Corum III"); text(r, 40, 66, 1, 0xb8b0a4, "Choose the screen shape. Movies always play in 4:3.");
        for (int k = 0; k < 3; k++) { int y = 96 + 50*k;
            box(r, (SDL_Rect){40, y, 400, 42}, k == pick ? 0x5a3c14 : 0x2c2926, 1); if (k == pick) box(r, (SDL_Rect){40, y, 400, 42}, 0xf0a030, 0);
            text(r, 58, y + 13, 2, 0xffffff, t[k]); }
        box(r, quit, 0x3a3632, 1); text(r, quit.x + 63, quit.y + 14, 2, 0xffffff, "Quit");
        box(r, play, 0xc07818, 1); text(r, play.x + 63, play.y + 14, 2, 0xffffff, "Play");
        SDL_RenderPresent(r);
        SDL_Event e; if (!SDL_WaitEventTimeout(&e, 250)) continue;
        if (e.type == SDL_QUIT) result = 0;
        else if (e.type == SDL_KEYDOWN) switch (e.key.keysym.sym) {
            case SDLK_ESCAPE: result = 0; break;
            case SDLK_RETURN: case SDLK_KP_ENTER: result = w[pick]; break;
            case SDLK_UP: if (pick > 0) pick--; break;
            case SDLK_DOWN: if (pick < 2) pick++; break; }
        else if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
            SDL_Point p = {e.button.x, e.button.y};
            for (int k = 0; k < 3; k++) { SDL_Rect b = {40, 96 + 50*k, 400, 42}; if (SDL_PointInRect(&p, &b)) { pick = k; if (e.button.clicks == 2) result = w[k]; } }
            if (SDL_PointInRect(&p, &play)) result = w[pick]; else if (SDL_PointInRect(&p, &quit)) result = 0; }
    }
    SDLTest_CleanupTextDrawing(); SDL_DestroyRenderer(r); SDL_DestroyWindow(win); SDL_PumpEvents(); SDL_FlushEvents(SDL_FIRSTEVENT, SDL_LASTEVENT);
    return result;
}
/* Folder holding the AppImage (or the plain program), and a log file there when not started from a terminal. */
void linux_start(char *dir, unsigned n) {
    const char *a = getenv("APPIMAGE"); char *q, p[1100];
    if (a) snprintf(dir, n, "%s", a);
    else { ssize_t k = readlink("/proc/self/exe", dir, n - 1); dir[k > 0 ? k : 0] = 0; }
    if ((q = strrchr(dir, '/'))) *q = 0;
    if (!isatty(2) && !getenv("RC_CONSOLE")) { snprintf(p, sizeof p, "%s/corum3.log", dir); if (!access(dir, W_OK) && !freopen(p, "w", stderr)) return; }
    setvbuf(stderr, 0, _IONBF, 0);
}
