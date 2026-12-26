/* Start-up chores Windows needs. */
#include <windows.h>
#include <stdio.h>
/* Folder holding the program, and a log file there (or in the temporary folder), as there is no console. */
void win_start(char *dir, unsigned n) {
    GetModuleFileNameA(0, dir, n); char *q = strrchr(dir, '\\'), p[1100]; if (q) *q = 0;
    if (!getenv("RC_CONSOLE")) {
        snprintf(p, sizeof p, "%s\\corum3.log", dir);
        if (!freopen(p, "w", stderr)) { char t[MAX_PATH]; GetTempPathA(sizeof t, t); snprintf(p, sizeof p, "%scorum3.log", t); freopen(p, "w", stderr); }
    }
    setvbuf(stderr, 0, _IONBF, 0);
}
