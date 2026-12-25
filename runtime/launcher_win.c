/* Windows version of launcher.m, plus the start-up chores Windows needs. */
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <commctrl.h>
#include <stdio.h>
int launcher(int width) {
    const TASKDIALOG_BUTTON shapes[] = {{640, L"Original (4:3)"}, {768, L"Widescreen (16:10)"}, {848, L"Widescreen (16:9)"}};
    const TASKDIALOG_BUTTON buttons[] = {{IDOK, L"Play"}, {IDCANCEL, L"Quit"}};
    TASKDIALOGCONFIG t = {.cbSize = sizeof t, .hInstance = GetModuleHandleW(0), .dwFlags = TDF_ALLOW_DIALOG_CANCELLATION,
        .pszWindowTitle = L"Corum III", .pszMainIcon = MAKEINTRESOURCEW(1), .pszMainInstruction = L"Corum III",
        .pszContent = L"Choose the screen shape. Movies always play in 4:3.",
        .cButtons = 2, .pButtons = buttons, .nDefaultButton = IDOK, .cRadioButtons = 3, .pRadioButtons = shapes, .nDefaultRadioButton = width};
    int pressed = 0, shape = 0;
    if (FAILED(TaskDialogIndirect(&t, &pressed, &shape, 0))) return width;      /* no dialog: start with the last choice */
    return pressed == IDOK ? shape : 0;
}
/* Folder holding the program, and a log file there (or in the temporary folder), as there is no console. */
void win_start(char *dir, unsigned n) {
    GetModuleFileNameA(0, dir, n); char *q = strrchr(dir, '\\'), p[1100]; if (q) *q = 0;
    if (!getenv("RC_CONSOLE")) {
        snprintf(p, sizeof p, "%s\\corum3.log", dir);
        if (!freopen(p, "w", stderr)) { char t[MAX_PATH]; GetTempPathA(sizeof t, t); snprintf(p, sizeof p, "%scorum3.log", t); freopen(p, "w", stderr); }
    }
    setvbuf(stderr, 0, _IONBF, 0);
}
