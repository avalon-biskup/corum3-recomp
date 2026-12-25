/* DirectDraw 1: surfaces are 8- or 16-bit images in guest memory; the primary one is shown by video_present. */
#include "runtime.h"
typedef struct { int w, h, bpp, pitch, primary; u32 bits, obj, pal, back, caps, key; } surf;
static surf surfs[256]; static int nsurf;
static u32 pals[16][256], npal, pal_obj[16];            /* entries as 0xffRRGGBB */
static int g_bpp = 8; static surf *g_primary; static int g_dirty;
int scr_w(void) { return g_bpp == 8 ? (int)rc_w : 640; }   /* the 16-bit mode is only for movies */
extern const api dd_m[], sf_m[], pl_m[], cl_m[];
static surf *S(u32 o) { return &surfs[L32(g_mem, o + 4)]; }

static u64 last_present, last_flip; static int vb_waited;
void video_flush(int force) {
    if (!g_primary || !g_dirty) return;
    u64 t = now_ms(); if (!force && t - last_present < 12) return;
    last_present = t; g_dirty = 0;
    video_present(g_mem + g_primary->bits, g_primary->w, g_primary->h, g_primary->pitch, g_primary->bpp,
                  pals[g_primary->pal ? L32(g_mem, g_primary->pal + 4) : 0]);
}
static void changed(surf *s) { if (s == g_primary) { g_dirty = 1; video_flush(0); } }
static surf *new_surf(int w, int h, int bpp) {
    int k = 0; while (k < nsurf && surfs[k].bits) k++;
    if (k == 256) { fprintf(stderr, "too many surfaces\n"); exit(1); }
    if (k == nsurf) nsurf++;
    surf *s = &surfs[k]; memset(s, 0, sizeof *s); s->w = w; s->h = h; s->bpp = bpp; s->pitch = (w*bpp/8 + 7) & ~7;
    s->bits = heap_alloc((u32)(s->pitch*(h + 1)), 1); s->key = 0xffffffffu;
    s->obj = com_new("IDirectDrawSurface", sf_m, 36, (u32)k); return s;
}
API(fail) { U return 0x80004005u; }
API(DirectDrawCreate) { U W32(m, a[1], com_new("IDirectDraw", dd_m, 23, 0)); return 0; }
static void put_desc(u8 *m, u32 d, int w, int h, int bpp, int pitch, u32 bits, u32 caps) {
    memset(m + d, 0, 108); W32(m, d, 108); W32(m, d+4, 0x100f); W32(m, d+8, (u32)h); W32(m, d+12, (u32)w); W32(m, d+16, (u32)pitch); W32(m, d+36, bits);
    W32(m, d+72, 32); W32(m, d+76, bpp == 8 ? 0x60 : 0x40); W32(m, d+84, (u32)bpp);
    if (bpp == 16) { W32(m, d+88, 0xf800); W32(m, d+92, 0x7e0); W32(m, d+96, 0x1f); }
    W32(m, d+104, caps);
}
/* IDirectDraw */
API(dd_CreatePalette) { U u32 k = npal < 15 ? npal++ : 15;
    for (u32 j = 0; j < 256; j++) { u32 e = L32(m, a[2] + 4*j); pals[k][j] = 0xff000000u | (e & 0xff) << 16 | (e & 0xff00) | (e >> 16 & 0xff); }
    pal_obj[k] = com_new("IDirectDrawPalette", pl_m, 7, k); W32(m, a[3], pal_obj[k]); return 0; }
API(dd_CreateClipper) { U W32(m, a[2], com_new("IDirectDrawClipper", cl_m, 9, 0)); return 0; }
API(dd_CreateSurface) { U u32 d = a[1], fl = L32(m, d+4), caps = fl & 1 ? L32(m, d+104) : 0; surf *s;
    if (caps & 0x200) { s = new_surf(scr_w(), 480, g_bpp); s->primary = 1; g_primary = s;
        if (fl & 0x20) { surf *b = new_surf(scr_w(), 480, g_bpp); b->caps = 4; s->back = b->obj; } }
    else { int w = fl & 4 ? (int)L32(m, d+12) : scr_w(), h = fl & 2 ? (int)L32(m, d+8) : 480, bpp = fl & 0x1000 ? (int)L32(m, d+84) : g_bpp; s = new_surf(w, h, bpp); }
    s->caps = caps; W32(m, a[2], s->obj);
    if (g_verbose) fprintf(stderr, "surface %dx%dx%d caps %x\n", s->w, s->h, s->bpp, caps);
    return 0; }
API(dd_EnumDisplayModes) { U const int md[][3] = {{(int)rc_w,480,8},{640,480,16}}; u32 d = heap_alloc(108, 1);
    for (int k = 0; k < 2; k++) { put_desc(m, d, md[k][0], md[k][1], md[k][2], md[k][0]*md[k][2]/8, 0, 0); u32 g[2] = {d, a[3]}; if (!guest_call(a[4], 2, g)) break; }
    heap_free(d); return 0; }
API(dd_GetDisplayMode) { U put_desc(m, a[1], scr_w(), 480, g_bpp, scr_w()*g_bpp/8, 0, 0); return 0; }
API(dd_SetDisplayMode) { U if (g_verbose) fprintf(stderr, "display mode %ux%ux%u\n", a[1], a[2], a[3]); g_bpp = (int)a[3]; return 0; }
API(dd_WaitForVerticalBlank) { U vb_waited = 1; video_flush(1);
    static u64 next; const u64 per = 16667, t = now_us();
    if (next < t || next > t + 2*per) next = t - t % per + per; else if (next - t < 500) next += per;
    sleep_ms((u32)((next - t)/1000)); next += per; return 0; }
const api dd_m[23] = { {"QueryInterface",3,api_qi},{"AddRef",1,api_one},{"Release",1,api_ok},{"Compact",1,api_ok},{"CreateClipper",4,api_dd_CreateClipper},
    {"CreatePalette",5,api_dd_CreatePalette},{"CreateSurface",4,api_dd_CreateSurface},{"DuplicateSurface"},{"EnumDisplayModes",5,api_dd_EnumDisplayModes},
    {"EnumSurfaces"},{"FlipToGDISurface",1,api_ok},{"GetCaps"},{"GetDisplayMode",2,api_dd_GetDisplayMode},{"GetFourCCCodes"},{"GetGDISurface"},
    {"GetMonitorFrequency"},{"GetScanLine"},{"GetVerticalBlankStatus"},{"Initialize"},{"RestoreDisplayMode",1,api_ok},{"SetCooperativeLevel",3,api_ok},
    {"SetDisplayMode",4,api_dd_SetDisplayMode},{"WaitForVerticalBlank",3,api_dd_WaitForVerticalBlank} };
/* IDirectDrawSurface */
static void rect(u8 *m, u32 p, surf *s, int *r) { if (p) for (int k = 0; k < 4; k++) r[k] = (int)L32(m, p + 4*(u32)k); else { r[0] = r[1] = 0; r[2] = s->w; r[3] = s->h; } }
static u32 px(const u8 *m, surf *s, int x, int y) { u32 p = s->bits + (u32)(y*s->pitch); return s->bpp == 8 ? m[p + (u32)x] : L16(m, p + 2*(u32)x); }
static void blit(u8 *m, surf *d, const int *dr, surf *s, const int *sr, int key) {
    int dw = dr[2]-dr[0], dh = dr[3]-dr[1], sw = sr[2]-sr[0], sh = sr[3]-sr[1]; if (dw <= 0 || dh <= 0 || sw <= 0 || sh <= 0 || d->bpp != s->bpp) return;
    int B = d->bpp/8, x0 = dr[0] < 0 ? -dr[0] : 0, y0 = dr[1] < 0 ? -dr[1] : 0, x1 = dr[2] > d->w ? d->w - dr[0] : dw, y1 = dr[3] > d->h ? d->h - dr[1] : dh;
    if (dw == sw && sr[0] + x0 < 0) x0 = -sr[0];
    if (dw == sw && sr[0] + x1 > s->w) x1 = s->w - sr[0];
    for (int y = y0; y < y1; y++) { int sy = sr[1] + y*sh/dh; if (sy < 0 || sy >= s->h || x1 <= x0) continue;
        u8 *dp = m + d->bits + (dr[1] + y)*d->pitch + dr[0]*B;
        if (dw == sw && !key) memmove(dp + x0*B, m + s->bits + sy*s->pitch + (sr[0] + x0)*B, (size_t)((x1 - x0)*B));
        else for (int x = x0; x < x1; x++) { int sx = sr[0] + x*sw/dw; if (sx < 0 || sx >= s->w) continue; u32 v = px(m, s, sx, sy);
            if (key && v == s->key) continue; if (B == 1) dp[x] = (u8)v; else { u16 t = (u16)v; memcpy(dp + 2*x, &t, 2); } } }
}
API(sf_Blt) { U surf *d = S(a[0]); int dr[4], sr[4]; rect(m, a[1], d, dr);
    if (a[4] & 0x400) { u32 v = L32(m, a[5] + 80); for (int y = dr[1] < 0 ? 0 : dr[1]; y < dr[3] && y < d->h; y++) for (int x = dr[0] < 0 ? 0 : dr[0]; x < dr[2] && x < d->w; x++)
            { u32 p = d->bits + (u32)(y*d->pitch); if (d->bpp == 8) m[p + (u32)x] = (u8)v; else W16(m, p + 2*(u32)x, (u16)v); } }
    else if (a[2]) { surf *s = S(a[2]); rect(m, a[3], s, sr); blit(m, d, dr, s, sr, (a[4] & 0x8000) != 0);
        /* "Game Speed" settings that skip the vertical blank relied on slow hardware: cap them at 100 frames a second */
        if (d == g_primary) { u64 t = now_us(); if (!vb_waited && t - last_flip < 10000) sleep_ms((u32)((10000 - (t - last_flip))/1000)); vb_waited = 0; last_flip = now_us(); } }
    changed(d); return 0; }
API(sf_BltFast) { U surf *d = S(a[0]), *s = S(a[3]); int sr[4]; rect(m, a[4], s, sr); int dr[4] = {(int)a[1], (int)a[2], (int)a[1]+sr[2]-sr[0], (int)a[2]+sr[3]-sr[1]};
    blit(m, d, dr, s, sr, a[5] & 1); changed(d); return 0; }
API(sf_Flip) { U surf *s = S(a[0]); if (s->back) { surf *b = S(s->back); u32 t = s->bits; s->bits = b->bits; b->bits = t; } g_dirty = 1; video_flush(1); return 0; }
API(sf_GetAttachedSurface) { U surf *s = S(a[0]); if (!s->back) return 0x887600ffu; W32(m, a[2], s->back); return 0; }
API(sf_Lock) { U surf *s = S(a[0]); int r[4]; rect(m, a[1], s, r); put_desc(m, a[2], s->w, s->h, s->bpp, s->pitch, s->bits + (u32)(r[1]*s->pitch + r[0]*s->bpp/8), s->caps); return 0; }
API(sf_GetSurfaceDesc) { U surf *s = S(a[0]); put_desc(m, a[1], s->w, s->h, s->bpp, s->pitch, 0, s->caps); return 0; }
API(sf_Unlock) { U changed(S(a[0])); return 0; }
API(sf_GetPixelFormat) { U u8 t[108]; put_desc(t, 0, 0, 0, S(a[0])->bpp, 0, 0, 0); memcpy(m + a[1], t + 72, 32); return 0; }
API(sf_GetCaps) { U W32(m, a[1], S(a[0])->caps); return 0; }
API(sf_SetColorKey) { U if (a[1] & 8) S(a[0])->key = a[2] ? L32(m, a[2]) : 0xffffffffu; return 0; }
API(sf_SetPalette) { U surf *s = S(a[0]); s->pal = a[1]; changed(s); return 0; }
API(sf_Release) { U surf *s = S(a[0]); if (s == g_primary) g_primary = 0;
    if (s->back) { surf *b = S(s->back); heap_free(b->bits); b->bits = 0; s->back = 0; }
    if (s->bits) { heap_free(s->bits); s->bits = 0; } return 0; }
const api sf_m[36] = { {"QueryInterface",3,api_qi},{"AddRef",1,api_one},{"Release",1,api_sf_Release},{"AddAttachedSurface",2,api_ok},{"AddOverlayDirtyRect"},
    {"Blt",6,api_sf_Blt},{"BltBatch"},{"BltFast",6,api_sf_BltFast},{"DeleteAttachedSurface",3,api_ok},{"EnumAttachedSurfaces"},{"EnumOverlayZOrders"},
    {"Flip",3,api_sf_Flip},{"GetAttachedSurface",3,api_sf_GetAttachedSurface},{"GetBltStatus",2,api_ok},{"GetCaps",2,api_sf_GetCaps},{"GetClipper"},{"GetColorKey"},
    {"GetDC",2,api_fail},{"GetFlipStatus",2,api_ok},{"GetOverlayPosition"},{"GetPalette"},{"GetPixelFormat",2,api_sf_GetPixelFormat},{"GetSurfaceDesc",2,api_sf_GetSurfaceDesc},
    {"Initialize"},{"IsLost",1,api_ok},{"Lock",5,api_sf_Lock},{"ReleaseDC",2,api_ok},{"Restore",1,api_ok},{"SetClipper",2,api_ok},{"SetColorKey",3,api_sf_SetColorKey},
    {"SetOverlayPosition"},{"SetPalette",2,api_sf_SetPalette},{"Unlock",2,api_sf_Unlock},{"UpdateOverlay"},{"UpdateOverlayDisplay"},{"UpdateOverlayZOrder"} };
/* palette and clipper */
API(pl_SetEntries) { U u32 *p = pals[L32(m, a[0] + 4)];
    for (u32 k = 0; k < a[3] && a[2] + k < 256; k++) { u32 e = L32(m, a[4] + 4*k); p[a[2] + k] = 0xff000000u | (e & 0xff) << 16 | (e & 0xff00) | (e >> 16 & 0xff); }
    g_dirty = 1; video_flush(0); return 0; }
API(pl_GetEntries) { U u32 *p = pals[L32(m, a[0] + 4)];
    for (u32 k = 0; k < a[3] && a[2] + k < 256; k++) { u32 e = p[a[2] + k]; W32(m, a[4] + 4*k, (e >> 16 & 0xff) | (e & 0xff00) | (e & 0xff) << 16); } return 0; }
const api pl_m[7] = { {"QueryInterface",3,api_qi},{"AddRef",1,api_one},{"Release",1,api_ok},{"GetCaps"},{"GetEntries",5,api_pl_GetEntries},{"Initialize"},{"SetEntries",5,api_pl_SetEntries} };
const api cl_m[9] = { {"QueryInterface",3,api_qi},{"AddRef",1,api_one},{"Release",1,api_ok},{"GetClipList"},{"GetHWnd"},{"Initialize"},{"IsClipListChanged"},{"SetClipList",3,api_ok},{"SetHWnd",3,api_ok} };
const api ddraw_apis[] = { {"DirectDrawCreate",3,api_DirectDrawCreate},{0} };
/* ---- used by movie.c */
int surf_get(u32 obj, int *w, int *h, int *bpp, int *pitch, u8 **bits, const u32 **pal) {
    if (!obj) return 0; surf *s = S(obj); if (!s->bits) return 0; *w = s->w; *h = s->h; *bpp = s->bpp; *pitch = s->pitch; *bits = g_mem + s->bits;
    *pal = pals[g_primary && g_primary->pal ? L32(g_mem, g_primary->pal + 4) : 0]; return 1; }
u32 surf_create(int w, int h) { return new_surf(w, h, g_bpp)->obj; }
void surf_desc(u8 *m, u32 d, int w, int h) { put_desc(m, d, w, h, g_bpp, w*g_bpp/8, 0, 0x40); W32(m, d+4, 0x1007); }
