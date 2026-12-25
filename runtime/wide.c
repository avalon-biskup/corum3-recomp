/* Widescreen: the view is rc_w x 480 instead of 640 x 480.  Most of it is constants changed by patches.txt;
   this file keeps the camera sensible and the interface centred. */
#include "runtime.h"
#include "funcs.h"
u32 rc_w = 640, rc_pad, rc_ui;
static int side;                                    /* width of the black bars in this room */
void wide_set(int w) { rc_w = (u32)w; rc_pad = rc_ui = (u32)(w - 640)/2; }
/* The camera object: view left edge +54, limits left/right +1c/+24, map width +6c, kind +14. */
#define CAM 0x5186e0u
static s32 g(u8 *m, u32 o) { return (s32)L32(m, CAM + o); }
static void camera(u8 *m, int limits) {
    if (!rc_pad) return;
    s32 w = (s32)rc_w, pad = (s32)rc_pad, x = g(m, 0x54), map = g(m, 0x6c), l = g(m, 0x1c), r = g(m, 0x24); side = 0;
    if (L32(m, 0x5123ac) != 2) { x = -pad; side = pad; }                                              /* title and Game Over pictures */
    else if (g(m, 0x14) == 4) { s32 k = (x + pad + 320)/640; x = (k < 0 ? 0 : k)*640 - pad; side = pad; }  /* maze of separate 640-wide screens */
    else if (map < w) { x = -((w - map)/2); side = -x; }                                              /* room narrower than the view */
    else { if (limits && r - l < w) x = (l + r - w)/2; x = x > map - w ? map - w : x; x = x < 0 ? 0 : x; }
    W32(m, CAM + 0x54, (u32)x);
}
void f_00455820(CPU *restrict c, u8 *restrict m) { f_00455820_orig(c, m); camera(m, 0); }
void f_00455f90(CPU *restrict c, u8 *restrict m) { f_00455f90_orig(c, m); camera(m, 1); }
void f_0042aea0(CPU *restrict c, u8 *restrict m) { f_0042aea0_orig(c, m); camera(m, 0); }
/* The HUD stays in the corner of the picture. */
void f_0042ebf0(CPU *restrict c, u8 *restrict m) { u32 s = rc_ui; rc_ui = (u32)side; f_0042ebf0_orig(c, m); rc_ui = s; }
/* Black bars: the locked back buffer is at [5115f0], with a 16-pixel border. */
static void wipe(u8 *m) {
    u32 b = L32(m, 0x5115f0), p = L32(m, 0x49f190);
    if (side && b) for (u32 y = 16; y < 496; y++) { memset(m + b + y*p, 0, 16 + (u32)side); memset(m + b + y*p + 16 + rc_w - (u32)side, 0, (u32)side + 16); }
}
void f_004190f0(CPU *restrict c, u8 *restrict m) { f_004190f0_orig(c, m); wipe(m); }   /* world drawn, interface next */
void f_00455890(CPU *restrict c, u8 *restrict m) {
    u32 layer = L32(m, c->esp + 4); if (!layer) camera(m, 0);
    f_00455890_orig(c, m);
    if (L32(m, 0x5123ac) != 2) wipe(m);
}
