/* Start-up chores Linux needs. */
#include "runtime.h"
#include <SDL.h>
#include <unistd.h>
void window_icon(SDL_Window *w) {
    const char *d = getenv("APPDIR"); char p[1100]; if (!d) return;
    snprintf(p, sizeof p, "%s/icon.bmp", d); SDL_Surface *s = SDL_LoadBMP(p); if (s) { SDL_SetWindowIcon(w, s); SDL_FreeSurface(s); }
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
