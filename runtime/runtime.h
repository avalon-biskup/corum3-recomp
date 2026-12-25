#pragma once
#include "image.h"
#include <stdio.h>
#include <stdlib.h>
#define THUNK_BASE 0xf0000000u
#define TEB        0x7ffde000u
#define STACK_TOP  0x00200000u
extern CPU g_cpu; extern u8 *g_mem; extern u32 thunk_count;
u32 mem_map(u32 addr, u32 size);
void report(CPU *c);
u32 guest_call(u32 fn, int n, const u32 *args);
void thunk_run(CPU *c, u8 *m, u32 idx);
void win32_init(void);
void runtime_init(const char *exe);
u32 heap_alloc(u32 size, int zero); void heap_free(u32 p); u32 heap_size(u32 p);

/* ---- API tables, one per runtime file; nargs is the number of stdcall dwords popped (-1: cdecl) */
typedef u32 (*api_fn)(CPU *c, u8 *m, const u32 *a);
typedef struct { const char *name; int nargs; api_fn fn; } api;
extern const api user_apis[], ddraw_apis[], misc_apis[], movie_apis[], sound_apis[];          /* end with a null name */
extern int g_verbose;
u32 com_new(const char *cls, const api *methods, int n, u32 data);  /* new guest COM object; data is at +4 */
FILE *user_file(const char *win_path, const char *mode);
u64 now_ms(void); u64 now_us(void);
extern char g_beside[];                     /* folder holding the game folder, or empty */
extern char g_user[];                       /* folder for saves and settings */
int host_path(const char *win, char *out);  /* file in the game folder */
u32 ini_value(const char *key, u32 dflt);
#define API(n) static u32 api_##n(CPU *c, u8 *m, const u32 *a)
#define U (void)c;(void)m;(void)a;
u32 api_ok(CPU *c, u8 *m, const u32 *a), api_one(CPU *c, u8 *m, const u32 *a);   /* return 0 and 1 */
u32 api_qi(CPU *c, u8 *m, const u32 *a);                                         /* QueryInterface: the same object */
#define STR(p) ((char *)(m + (p)))
/* ---- video / input */
void sound_poll(void); void video_init(void); void video_flush(int force); void pump(void); void sleep_ms(u32 ms);
void post_msg(u32 msg, u32 wp, u32 lp);
int scr_w(void); void wide_set(int w); int launcher(int width); void app_error(const char *msg);
const u8 *key_state(void);
void video_present(const u8 *bits, int w, int h, int pitch, int bpp, const u32 *pal);
/* ---- surfaces, for movie.c */
int surf_get(u32 obj, int *w, int *h, int *bpp, int *pitch, u8 **bits, const u32 **pal);
u32 surf_create(int w, int h); void surf_desc(u8 *m, u32 d, int w, int h);
