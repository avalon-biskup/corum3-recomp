/* DirectShow multimedia streams (amstream), as the game uses them, on top of FFmpeg. One movie at a time. */
#include "runtime.h"
#include <SDL.h>
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libswscale/swscale.h>
#include <libswresample/swresample.h>
static struct { AVFormatContext *fc; AVCodecContext *vc; int vs, w, h, eof, run; struct SwsContext *sws; AVFrame *fr; AVPacket *pk;
    u64 start; u8 *rgb; u32 surf; SDL_AudioDeviceID dev; char path[1400]; } mv;
static void close_movie(void) {
    if (mv.dev) SDL_CloseAudioDevice(mv.dev);
    av_frame_free(&mv.fr); av_packet_free(&mv.pk); avcodec_free_context(&mv.vc); avformat_close_input(&mv.fc);
    sws_freeContext(mv.sws); free(mv.rgb); memset(&mv, 0, sizeof mv);
}
static AVCodecContext *open_codec(AVFormatContext *fc, enum AVMediaType t, int *idx) {
    const AVCodec *cd = 0; *idx = av_find_best_stream(fc, t, -1, -1, &cd, 0); if (*idx < 0 || !cd) return 0;
    AVCodecContext *c = avcodec_alloc_context3(cd); avcodec_parameters_to_context(c, fc->streams[*idx]->codecpar);
    if (avcodec_open2(c, cd, 0) < 0) avcodec_free_context(&c);
    return c;
}
/* Sound tracks are short, so the whole track is decoded up front and queued. */
static void queue_audio(void) {
    AVFormatContext *fc = 0; int s; if (avformat_open_input(&fc, mv.path, 0, 0) < 0) return;
    avformat_find_stream_info(fc, 0); AVCodecContext *c = open_codec(fc, AVMEDIA_TYPE_AUDIO, &s);
    if (c) {
        SDL_AudioSpec want = {.freq = 44100, .format = AUDIO_S16SYS, .channels = 2, .samples = 1024};
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) == 0) mv.dev = SDL_OpenAudioDevice(0, 0, &want, 0, 0);
        if (c->ch_layout.nb_channels && c->ch_layout.order == AV_CHANNEL_ORDER_UNSPEC) av_channel_layout_default(&c->ch_layout, c->ch_layout.nb_channels);
        AVChannelLayout st = AV_CHANNEL_LAYOUT_STEREO; SwrContext *sw = 0;
        swr_alloc_set_opts2(&sw, &st, AV_SAMPLE_FMT_S16, 44100, &c->ch_layout, c->sample_fmt, c->sample_rate, 0, 0);
        if (mv.dev && sw && swr_init(sw) >= 0) {
            AVPacket *p = av_packet_alloc(); AVFrame *f = av_frame_alloc();
            while (av_read_frame(fc, p) >= 0) { if (p->stream_index == s && avcodec_send_packet(c, p) >= 0) while (avcodec_receive_frame(c, f) >= 0) {
                    int n = swr_get_out_samples(sw, f->nb_samples); u8 *b = malloc((size_t)n*4);
                    n = swr_convert(sw, &b, n, (const u8 **)f->data, f->nb_samples);
                    if (n > 0) SDL_QueueAudio(mv.dev, b, (u32)n*4);
                    free(b); }
                av_packet_unref(p); }
            av_packet_free(&p); av_frame_free(&f);
        }
        swr_free(&sw); avcodec_free_context(&c);
    }
    avformat_close_input(&fc);
}
static int next_frame(void) {
    for (;;) {
        int r = avcodec_receive_frame(mv.vc, mv.fr); if (r >= 0) return 1; if (r != AVERROR(EAGAIN)) return 0;
        r = av_read_frame(mv.fc, mv.pk);
        if (r < 0) avcodec_send_packet(mv.vc, 0);
        else { if (mv.pk->stream_index == mv.vs) avcodec_send_packet(mv.vc, mv.pk); av_packet_unref(mv.pk); }
    }
}
static void draw(void) {
    int w, h, bpp, pitch; u8 *bits; const u32 *pal; if (!surf_get(mv.surf, &w, &h, &bpp, &pitch, &bits, &pal)) return;
    mv.sws = sws_getCachedContext(mv.sws, mv.fr->width, mv.fr->height, mv.fr->format, mv.w, mv.h, bpp == 8 ? AV_PIX_FMT_BGRA : AV_PIX_FMT_RGB565LE, SWS_POINT, 0, 0, 0);
    u8 *dst[4] = {mv.rgb}; int B = bpp == 8 ? 4 : 2, ls[4] = {mv.w*B}; sws_scale(mv.sws, (const u8 *const *)mv.fr->data, mv.fr->linesize, 0, mv.fr->height, dst, ls);
    if (w > mv.w) w = mv.w; if (h > mv.h) h = mv.h;
    static u8 lut[32768]; static u32 lp[256]; static int have;
    if (bpp == 8 && (!have || memcmp(lp, pal, 1024))) { have = 1; memcpy(lp, pal, 1024);
        for (int q = 0; q < 32768; q++) { int R = (q >> 10)*255/31, G = (q >> 5 & 31)*255/31, Bl = (q & 31)*255/31, best = 1 << 30;
            for (int k = 0; k < 256; k++) {
                int dr = R - (int)(pal[k] >> 16 & 255), dg = G - (int)(pal[k] >> 8 & 255), db = Bl - (int)(pal[k] & 255);
                int e = dr*dr + dg*dg + db*db; if (e < best) { best = e; lut[q] = (u8)k; } } } }
    for (int y = 0; y < h; y++) { u8 *s = mv.rgb + y*mv.w*B, *d = bits + y*pitch;
        if (bpp == 16) memcpy(d, s, (size_t)w*2);
        else for (int x = 0; x < w; x++) d[x] = lut[(s[4*x+2] >> 3) << 10 | (s[4*x+1] >> 3) << 5 | s[4*x] >> 3]; }
}
extern const api st_m[], sm_m[], mm_m[];
API(mm_Release) { U close_movie(); return 0; }
API(mm_OpenFile) { U char win[512]; int n = 0; u16 ch; while (n < 511 && (ch = L16(m, a[1] + 2*(u32)n))) win[n++] = (char)ch; win[n] = 0;
    close_movie(); if (!host_path(win, mv.path) || avformat_open_input(&mv.fc, mv.path, 0, 0) < 0) { fprintf(stderr, "movie not found: %s\n", win); return 0x80070002u; }
    avformat_find_stream_info(mv.fc, 0); mv.vc = open_codec(mv.fc, AVMEDIA_TYPE_VIDEO, &mv.vs);
    if (!mv.vc) { fprintf(stderr, "cannot decode movie %s\n", win); close_movie(); return 0x80004005u; }
    mv.w = mv.vc->width; mv.h = mv.vc->height; mv.fr = av_frame_alloc(); mv.pk = av_packet_alloc(); mv.rgb = malloc((size_t)(mv.w + 64)*(size_t)mv.h*4);
    if (g_verbose) fprintf(stderr, "movie %s %dx%d\n", win, mv.w, mv.h);
    return 0; }
API(mm_GetMediaStream) { U W32(m, a[2], com_new("IDirectDrawMediaStream", st_m, 15, 0)); return 0; }
API(mm_SetState) { U if (!mv.fc) return 0; mv.run = (int)a[1];
    if (a[1]) { queue_audio(); mv.start = now_us(); if (mv.dev) SDL_PauseAudioDevice(mv.dev, 0); }
    else if (mv.dev) SDL_PauseAudioDevice(mv.dev, 1);
    return 0; }
const api mm_m[17] = { {"QueryInterface",3,api_qi},{"AddRef",1,api_one},{"Release",1,api_mm_Release},{"GetInformation"},{"GetMediaStream",3,api_mm_GetMediaStream},{"EnumMediaStreams"},{"GetState"},
    {"SetState",2,api_mm_SetState},{"GetTime"},{"GetDuration"},{"Seek"},{"GetEndOfStreamEventHandle"},{"Initialize",4,api_ok},{"GetFilterGraph"},{"GetFilter"},{"AddMediaStream",5,api_ok},{"OpenFile",3,api_mm_OpenFile} };
API(st_GetFormat) { U if (!mv.fc) return 0x80004005u; if (a[1]) surf_desc(m, a[1], mv.w, mv.h); return 0; }
API(st_CreateSample) { U mv.surf = a[1] ? a[1] : surf_create(mv.w, mv.h); W32(m, a[4], com_new("IDirectDrawStreamSample", sm_m, 10, 0)); return 0; }
const api st_m[15] = { {"QueryInterface",3,api_qi},{"AddRef",1,api_one},{"Release",1,api_ok},{"GetMultiMediaStream"},{"GetInformation"},{"SetSameFormat"},{"AllocateSample"},{"CreateSharedSample"},
    {"SendEndOfStream"},{"GetFormat",5,api_st_GetFormat},{"SetFormat"},{"GetDirectDraw"},{"SetDirectDraw"},{"CreateSample",5,api_st_CreateSample},{"GetTimePerFrame"} };
API(sm_Update) { U const u32 END = 0x40003; pump(); if (!mv.fc || mv.eof) return END;
    AVStream *s = mv.fc->streams[mv.vs];
    for (;;) { if (!next_frame()) { mv.eof = 1; return END; }
        u64 pts = mv.fr->best_effort_timestamp == AV_NOPTS_VALUE ? 0 : (u64)(av_q2d(s->time_base)*(double)mv.fr->best_effort_timestamp*1e6), due = mv.start + pts;
        if (due + 100000 < now_us()) continue;                 /* late: drop the frame */
        while (now_us() < due) { u64 w = (due - now_us())/1000; sleep_ms(w > 10 ? 10 : w ? (u32)w : 1); pump(); }
        break; }
    draw(); return 0; }
API(sm_GetSurface) { U if (a[1]) W32(m, a[1], mv.surf); if (a[2]) { W32(m, a[2], 0); W32(m, a[2]+4, 0); W32(m, a[2]+8, (u32)mv.w); W32(m, a[2]+12, (u32)mv.h); } return 0; }
const api sm_m[10] = { {"QueryInterface",3,api_qi},{"AddRef",1,api_one},{"Release",1,api_ok},{"GetMediaStream"},{"GetSampleTimes"},{"SetSampleTimes"},{"Update",5,api_sm_Update},{"CompletionStatus"},{"GetSurface",3,api_sm_GetSurface},{"SetRect"} };
API(CoCreateInstance) { U                                       /* the only class the game asks for is the multimedia stream */
    if (L32(m, a[0]) != 0x49c47ce5u) return 0x80040154u; W32(m, a[4], com_new("IAMMultiMediaStream", mm_m, 17, 0)); return 0; }
const api movie_apis[] = { {"CoCreateInstance",5,api_CoCreateInstance},{0} };
