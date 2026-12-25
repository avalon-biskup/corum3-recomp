/* DirectSound effects and MCI "CD" music (CORUM3/Music/trackNN.ogg), mixed into one SDL audio device.
   Also the mixer (music volume) and the in-memory mmio WAV reader. */
#include "runtime.h"
#include <SDL.h>
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libswresample/swresample.h>
#define RATE 44100
static SDL_AudioDeviceID dev; static FILE *rec; static float peak_fx, peak_mus; static u32 n_plays;

/* ---- effects */
typedef struct { int used, playing, loop, ch, bits, rate, is3d; u32 mem, size, obj; double pos; int vol, pan, freq; float x, y, z, pl, pr; } sbuf;
static sbuf bufs[1024]; static int nbuf;
static sbuf *SB(u32 o) { return &bufs[L32(g_mem, o + 4)]; }
static void regain(sbuf *b) {                     /* centibels, pan and distance to left/right gain */
    float g = powf(10.f, (float)b->vol/2000.f), l = 1, r = 1;
    if (b->pan > 0) l = powf(10.f, (float)-b->pan/2000.f); else if (b->pan < 0) r = powf(10.f, (float)b->pan/2000.f);
    if (b->is3d) { float d = sqrtf(b->x*b->x + b->y*b->y + b->z*b->z);
        if (d > 1) g /= 1 + 0.01f*(d - 1);          /* the game sets a rolloff factor of 0.01 */
        if (d > 0) { float p = b->x/d*fminf(1, d/200); l *= sqrtf((1 - p)/2)*1.414f; r *= sqrtf((1 + p)/2)*1.414f; } }
    b->pl = g*l; b->pr = g*r;
}
static float sample(sbuf *b, u32 frame, int ch) {
    u32 p = b->mem + (frame*(u32)b->ch + (u32)(b->ch > 1 ? ch : 0))*(u32)(b->bits/8);
    return b->bits == 8 ? ((float)g_mem[p] - 128)/128 : (float)(s16)L16(g_mem, p)/32768;
}
/* ---- music: a thread decodes the track while the callback plays what is ready */
static struct { s16 *pcm; u32 cap; SDL_atomic_t ready, done, stop; u32 pos; int playing, notify, ended; SDL_Thread *th; char path[1400]; } mus;
static float mus_vol = 1;
static int SDLCALL decode_track(void *unused) {
    (void)unused; AVFormatContext *fc = 0; const AVCodec *cd = 0;
    if (avformat_open_input(&fc, mus.path, 0, 0) >= 0 && avformat_find_stream_info(fc, 0) >= 0) {
        int s = av_find_best_stream(fc, AVMEDIA_TYPE_AUDIO, -1, -1, &cd, 0); AVCodecContext *c = s >= 0 ? avcodec_alloc_context3(cd) : 0;
        if (c) { avcodec_parameters_to_context(c, fc->streams[s]->codecpar); SwrContext *sw = 0; AVChannelLayout st = AV_CHANNEL_LAYOUT_STEREO;
            AVPacket *p = av_packet_alloc(); AVFrame *f = av_frame_alloc();
            if (avcodec_open2(c, cd, 0) >= 0 && swr_alloc_set_opts2(&sw, &st, AV_SAMPLE_FMT_S16, RATE, &c->ch_layout, c->sample_fmt, c->sample_rate, 0, 0) >= 0 && swr_init(sw) >= 0) {
                int eof = 0; while (!eof && !SDL_AtomicGet(&mus.stop)) {
                    if (av_read_frame(fc, p) < 0) { avcodec_send_packet(c, 0); eof = 1; }
                    else { if (p->stream_index == s) avcodec_send_packet(c, p); int skip = p->stream_index != s; av_packet_unref(p); if (skip) continue; }
                    while (avcodec_receive_frame(c, f) >= 0) { u32 at = (u32)SDL_AtomicGet(&mus.ready); if (at >= mus.cap) break;
                        u8 *o = (u8 *)(mus.pcm + at*2);
                        int n = swr_convert(sw, &o, (int)(mus.cap - at), (const u8 **)f->data, f->nb_samples);
                        if (n > 0) SDL_AtomicSet(&mus.ready, (int)at + n); } } }
            swr_free(&sw); av_packet_free(&p); av_frame_free(&f); avcodec_free_context(&c); }
    } else fprintf(stderr, "music: cannot read %s\n", mus.path);
    avformat_close_input(&fc); SDL_AtomicSet(&mus.done, 1); return 0;
}
static double track_secs(u32 t) {
    static double len[100]; if (t > 99) return 0; if (len[t]) return len[t] > 0 ? len[t] : 0;
    char w[64], p[1400]; snprintf(w, sizeof w, "Music\\track%02u.ogg", t); AVFormatContext *fc = 0; len[t] = -1;
    if (host_path(w, p) && avformat_open_input(&fc, p, 0, 0) >= 0) { avformat_find_stream_info(fc, 0);
        if (fc->duration > 0) len[t] = (double)fc->duration/AV_TIME_BASE;
        avformat_close_input(&fc); }
    return len[t] > 0 ? len[t] : 0;
}
static void music_stop(void) {
    if (dev) SDL_LockAudioDevice(dev);
    mus.playing = mus.ended = 0;
    if (dev) SDL_UnlockAudioDevice(dev);
    if (mus.th) { SDL_AtomicSet(&mus.stop, 1); SDL_WaitThread(mus.th, 0); mus.th = 0; }
    free(mus.pcm); mus.pcm = 0;
}
static int music_play(u32 t, int notify) {
    char w[64]; music_stop(); double s = track_secs(t); snprintf(w, sizeof w, "Music\\track%02u.ogg", t);
    if (s <= 0 || !host_path(w, mus.path)) { fprintf(stderr, "music: no track %u\n", t); return 0; }
    if (g_verbose) fprintf(stderr, "music track %u (%.0f s)\n", t, s);
    mus.cap = (u32)((s + 2)*RATE); mus.pcm = malloc((size_t)mus.cap*4); mus.pos = 0; mus.notify = notify;
    SDL_AtomicSet(&mus.ready, 0); SDL_AtomicSet(&mus.done, 0); SDL_AtomicSet(&mus.stop, 0);
    mus.th = SDL_CreateThread(decode_track, "music", 0); SDL_LockAudioDevice(dev); mus.playing = 1; SDL_UnlockAudioDevice(dev); return 1;
}
/* Called from the message pump: report a finished track so the game can repeat it. */
void sound_poll(void) { if (mus.ended) { mus.ended = 0; if (mus.notify) post_msg(0x3b9, 1, 1); } }

static void SDLCALL mix(void *u, Uint8 *out, int len) {
    (void)u; s16 *o = (s16 *)out; int n = len/4; static float a[8192]; if (n > 4096) n = 4096; memset(a, 0, sizeof a);
    for (int k = 0; k < nbuf; k++) { sbuf *b = &bufs[k]; if (!b->used || !b->playing) continue;
        u32 fr = b->size/(u32)(b->ch*b->bits/8); double st = (double)(b->freq ? b->freq : b->rate)/RATE; if (!fr) { b->playing = 0; continue; }
        for (int i = 0; i < n; i++) {
            if (b->pos >= fr) { if (!b->loop) { b->playing = 0; b->pos = 0; break; } b->pos = fmod(b->pos, fr); }
            u32 q = (u32)b->pos, q2 = q + 1 < fr ? q + 1 : b->loop ? 0 : q; float t = (float)(b->pos - q);
            float L = sample(b, q, 0)*(1 - t) + sample(b, q2, 0)*t, R = b->ch > 1 ? sample(b, q, 1)*(1 - t) + sample(b, q2, 1)*t : L;
            a[2*i] += L*b->pl; a[2*i+1] += R*b->pr; if (fabsf(a[2*i]) > peak_fx) peak_fx = fabsf(a[2*i]); b->pos += st; } }
    if (mus.playing) { u32 have = (u32)SDL_AtomicGet(&mus.ready);
        for (int i = 0; i < n && mus.pos < have; i++, mus.pos++) {
            float L = mus.pcm[2*mus.pos]/32768.f*mus_vol, R = mus.pcm[2*mus.pos+1]/32768.f*mus_vol;
            a[2*i] += L; a[2*i+1] += R; if (fabsf(L) > peak_mus) peak_mus = fabsf(L); }
        if (mus.pos >= have && SDL_AtomicGet(&mus.done) && (u32)SDL_AtomicGet(&mus.ready) == have) { mus.playing = 0; mus.ended = 1; } }
    for (int i = 0; i < 2*n; i++) { float v = a[i]; o[i] = (s16)(v > 1 ? 32767 : v < -1 ? -32767 : v*32767); }
    if (2*n*2 < len) memset(out + 4*n, 0, (size_t)(len - 4*n));
    if (rec) fwrite(out, 1, (size_t)len, rec);
}
static void report_audio(void) {
    if (getenv("RC_AUDIO_STATS")) fprintf(stderr, "audio: %u effects played, effect peak %.3f, music peak %.3f\n", n_plays, peak_fx, peak_mus);
    if (rec) fclose(rec); rec = 0;
}
static int audio_open(void) {
    if (dev) return 1;
    SDL_AudioSpec want = {.freq = RATE, .format = AUDIO_S16SYS, .channels = 2, .samples = 1024, .callback = mix};
    const char *r = getenv("RC_WAV"); if (r) rec = fopen(r, "wb");      /* test aid: raw 16-bit stereo copy of the output */
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) || !(dev = SDL_OpenAudioDevice(0, 0, &want, 0, 0))) { fprintf(stderr, "no audio: %s\n", SDL_GetError()); return 0; }
    u32 v = ini_value("MusicVol", 200); mus_vol = (float)(v > 200 ? 200 : v)/200;
    atexit(report_audio); SDL_PauseAudioDevice(dev, 0); return 1;
}
#define LOCK SDL_LockAudioDevice(dev)
#define UNLOCK SDL_UnlockAudioDevice(dev)
extern const api b_m[], b3_m[], l3_m[], ds_m[];
API(DirectSoundCreate) { U if (!audio_open()) return 0x88780078u; W32(m, a[1], com_new("IDirectSound", ds_m, 11, 0)); return 0; }
API(ds_CreateSoundBuffer) { U u32 d = a[1], fl = L32(m, d+4), wf = L32(m, d+16); int k = 0; while (k < nbuf && bufs[k].used) k++;
    if (k == 1024) return 0x8007000eu;
    sbuf b = {.used = 1}; b.ch = 2; b.bits = 16; b.rate = RATE; b.is3d = !(fl & 1) && (fl & 0x10);
    if (!(fl & 1)) { if (!wf || L16(m, wf) != 1) return 0x88780064u; b.ch = L16(m, wf+2); b.rate = (int)L32(m, wf+4); b.bits = L16(m, wf+14); b.size = L32(m, d+8);
        if (b.ch < 1 || b.ch > 2 || (b.bits != 8 && b.bits != 16) || b.rate < 100 || !b.size) return 0x88780064u; b.mem = heap_alloc(b.size, 1); if (!b.mem) return 0x8007000eu; }
    b.obj = com_new("IDirectSoundBuffer", b_m, 21, (u32)k); regain(&b); W32(m, a[2], b.obj);
    LOCK; bufs[k] = b; if (k == nbuf) nbuf++; UNLOCK; return 0; }
const api ds_m[11] = { {"QueryInterface",3,api_qi},{"AddRef",1,api_one},{"Release",1,api_ok},{"CreateSoundBuffer",4,api_ds_CreateSoundBuffer},{"GetCaps"},{"DuplicateSoundBuffer"},
    {"SetCooperativeLevel",3,api_ok},{"Compact",1,api_ok},{"GetSpeakerConfig"},{"SetSpeakerConfig",2,api_ok},{"Initialize",2,api_ok} };
API(b_QI) { U u32 iid = L32(m, a[1]), lis = L32(m, 0x4997c0);           /* listener IID as stored in the game */
    W32(m, a[2], iid == lis ? com_new("IDirectSound3DListener", l3_m, 18, 0) : com_new("IDirectSound3DBuffer", b3_m, 21, L32(m, a[0] + 4))); return 0; }
API(b_Release) { U sbuf *b = SB(a[0]); if (!b->used) return 0; LOCK; b->used = b->playing = 0; UNLOCK; heap_free(b->mem); b->mem = 0; return 0; }
API(b_GetStatus) { U sbuf *b = SB(a[0]); W32(m, a[1], b->playing ? (b->loop ? 5 : 1) : 0); return 0; }
API(b_Lock) { U sbuf *b = SB(a[0]); u32 off = a[1], n = a[2]; if (a[7] & 2) { off = 0; n = b->size; } if (off >= b->size || n > b->size) return 0x80070057u;
    u32 n1 = n > b->size - off ? b->size - off : n; W32(m, a[3], b->mem + off); W32(m, a[4], n1); if (a[5]) W32(m, a[5], n > n1 ? b->mem : 0); if (a[6]) W32(m, a[6], n - n1); return 0; }
API(b_Play) { U sbuf *b = SB(a[0]); if (!b->mem) return 0; LOCK; b->playing = 1; b->loop = a[3] & 1; UNLOCK; n_plays++; return 0; }
API(b_Stop) { U LOCK; SB(a[0])->playing = 0; UNLOCK; return 0; }
API(b_SetPos) { U sbuf *b = SB(a[0]); LOCK; b->pos = (double)(a[1]/(u32)(b->ch*b->bits/8)); UNLOCK; return 0; }
API(b_SetVolume) { U sbuf *b = SB(a[0]); int v = (s32)a[1]; LOCK; b->vol = v > 0 ? 0 : v < -10000 ? -10000 : v; regain(b); UNLOCK; return 0; }
API(b_SetPan) { U sbuf *b = SB(a[0]); LOCK; b->pan = (s32)a[1]; regain(b); UNLOCK; return 0; }
API(b_SetFreq) { U SB(a[0])->freq = (int)a[1]; return 0; }
const api b_m[21] = { {"QueryInterface",3,api_b_QI},{"AddRef",1,api_one},{"Release",1,api_b_Release},{"GetCaps"},{"GetCurrentPosition"},{"GetFormat"},{"GetVolume"},{"GetPan"},{"GetFrequency"},
    {"GetStatus",2,api_b_GetStatus},{"Initialize"},{"Lock",8,api_b_Lock},{"Play",4,api_b_Play},{"SetCurrentPosition",2,api_b_SetPos},{"SetFormat",2,api_ok},{"SetVolume",2,api_b_SetVolume},
    {"SetPan",2,api_b_SetPan},{"SetFrequency",2,api_b_SetFreq},{"Stop",1,api_b_Stop},{"Unlock",5,api_ok},{"Restore",1,api_ok} };
API(b3_SetPosition) { U sbuf *b = SB(a[0]); LOCK; memcpy(&b->x, &a[1], 4); memcpy(&b->y, &a[2], 4); memcpy(&b->z, &a[3], 4); regain(b); UNLOCK; return 0; }
const api b3_m[21] = { {"QueryInterface",3,api_qi},{"AddRef",1,api_one},{"Release",1,api_ok},[12]={"SetAllParameters",3,api_ok},{"SetConeAngles",4,api_ok},{"SetConeOrientation",5,api_ok},
    {"SetConeOutsideVolume",3,api_ok},{"SetMaxDistance",3,api_ok},{"SetMinDistance",3,api_ok},{"SetMode",3,api_ok},{"SetPosition",5,api_b3_SetPosition},{"SetVelocity",5,api_ok} };
const api l3_m[18] = { {"QueryInterface",3,api_qi},{"AddRef",1,api_one},{"Release",1,api_ok},[10]={"SetAllParameters",3,api_ok},{"SetDistanceFactor",3,api_ok},{"SetDopplerFactor",3,api_ok},
    {"SetOrientation",8,api_ok},{"SetPosition",5,api_ok},{"SetRolloffFactor",3,api_ok},{"SetVelocity",5,api_ok},{"CommitDeferredSettings",1,api_ok} };

/* ---- MCI: a CD drive holding the OGG tracks */
static u32 ntracks(void) { static u32 n; if (!n) while (n < 99 && track_secs(n + 1) > 0) n++; return n; }
API(mciSendCommandA) { U u32 p = a[3];
    switch (a[1]) {
    case 0x803: if (!audio_open() || !ntracks()) return 263; W32(m, p + 4, 1); return 0;
    case 0x804: case 0x80d: return 0;                              /* close: the game closes its query handle while music may play */
    case 0x808: music_stop(); return 0;
    case 0x806: { u32 from = a[2] & 4 ? L32(m, p + 4) : 1; return music_play(from & 255, a[2] & 1) ? 0 : 282; }
    case 0x814: { u32 item = L32(m, p + 8), r = 0;
        if (item == 3) r = ntracks();
        else if (item == 1) { double s = track_secs(L32(m, p + 12)); u32 t = (u32)s; r = t/60 | (t%60) << 8 | (u32)((s - t)*75) << 16; }
        W32(m, p + 4, r); return 0; }
    default: fprintf(stderr, "mci command %x ignored\n", a[1]); return 0;
    } }
/* ---- mixer: one line with one control, the music volume */
API(mixerOpen) { U W32(m, a[0], 1); return 0; }
API(mixerGetLineInfoA) { U W32(m, a[1] + 12, 1); return 0; }
API(mixerGetLineControlsA) { U W32(m, L32(m, a[1] + 20) + 4, 1); return 0; }
API(mixerSetControlDetails) { U u32 v = L32(m, L32(m, a[1] + 20)); mus_vol = (float)(v > 65535 ? 65535 : v)/65535; return 0; }
/* ---- mmio on a WAV image in memory */
static struct { u32 p, n, pos; } mm[64]; static u32 mmi;
API(mmioOpenA) { U if (!a[1] || L32(m, a[1] + 4) != 0x204d454d) return 0; u32 k = mmi++ & 63; mm[k].p = L32(m, a[1] + 24); mm[k].n = L32(m, a[1] + 20); mm[k].pos = 0; return k + 1; }
API(mmioDescend) { U u32 k = (a[0] - 1) & 63, riff = a[3] & 0x20, want = L32(m, a[1] + (riff ? 8 : 0));
    while (mm[k].pos + 8 <= mm[k].n) { u32 at = mm[k].p + mm[k].pos, id = L32(m, at), sz = L32(m, at + 4), data = mm[k].pos + 8;
        if (riff ? (id == 0x46464952 && L32(m, at + 8) == want) : (id == want || !(a[3] & 0x10))) {
            u32 left = mm[k].n - data; if (sz > left) sz = left;
            W32(m, a[1], id); W32(m, a[1]+4, sz); if (riff) W32(m, a[1]+8, want); W32(m, a[1]+12, data); W32(m, a[1]+16, 0); mm[k].pos = data + (riff ? 4 : 0); return 0; }
        if (sz > mm[k].n) break;
        mm[k].pos = data + sz + (sz & 1); }
    return 265; }
API(mmioRead) { U u32 k = (a[0] - 1) & 63, n = a[2], left = mm[k].pos < mm[k].n ? mm[k].n - mm[k].pos : 0; if (n > left) n = left;
    memcpy(m + a[1], m + mm[k].p + mm[k].pos, n); mm[k].pos += n; return n; }
API(mmioAscend) { U u32 k = (a[0] - 1) & 63; mm[k].pos = L32(m, a[1]+12) + L32(m, a[1]+4); return 0; }
#define E(n,k) {#n, k, api_##n},
const api sound_apis[] = { {"#1",3,api_DirectSoundCreate}, E(mciSendCommandA,4) {"mciGetErrorStringA",3,api_ok}, {"mixerGetNumDevs",0,api_one}, E(mixerOpen,5) {"mixerClose",1,api_ok},
    {"mixerGetDevCapsA",3,api_ok}, E(mixerGetLineInfoA,3) E(mixerGetLineControlsA,3) E(mixerSetControlDetails,3) E(mmioOpenA,3) E(mmioDescend,4) E(mmioRead,3) E(mmioAscend,3) {0} };
