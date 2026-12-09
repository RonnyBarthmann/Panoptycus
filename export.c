#include "export.h"
#include "mapgen.h"
#include "pngout.h"
#include <SDL.h>
#include <stdlib.h>
#include <string.h>
#include <stdatomic.h>

void (*ExportProgressCb)(int permille) = NULL;
const char *ExportModeNames[EXP_MODES] = { "Map", "Overlay", "Collision Map", "Map mit Overlay", "Markers", "Map mit Marker" };
int ExportHasAlpha(int mode) { return mode == EXP_OVERLAY || mode == EXP_MARK; }

#define XS 512

typedef struct {
    int layout, variant, mode, bpp, W, H, rows, cx0, cy0, nCols;
    unsigned char *strip;
    atomic_int next;
    volatile int *cancel;
    int strip_y;
} Job;

static void Over(unsigned char *d, unsigned src) {          /* src (RGBA, gerade Alpha) über opakes RGB d */
    unsigned a = src >> 24; if (!a) return;
    unsigned r = src & 255, g = (src >> 8) & 255, b = (src >> 16) & 255;
    d[0] = (unsigned char)((d[0] * (255 - a) + r * a) / 255);
    d[1] = (unsigned char)((d[1] * (255 - a) + g * a) / 255);
    d[2] = (unsigned char)((d[2] * (255 - a) + b * a) / 255);
}

static int Worker(void *arg) {
    Job *J = (Job *)arg;
    int mode = J->mode;
    int needColl = mode == EXP_COLL, needGfx = mode == EXP_MAP || mode == EXP_OVERLAY || mode == EXP_MAPOVL || mode == EXP_MAPMARK, needMark = mode == EXP_MARK || mode == EXP_MAPMARK;
    unsigned char *coll = needColl ? (unsigned char *)malloc(XS * XS) : NULL;
    unsigned *g = needGfx ? (unsigned *)malloc(XS * XS * 4) : NULL, *o = needGfx ? (unsigned *)malloc(XS * XS * 4) : NULL, *mk = needMark ? (unsigned *)malloc(XS * XS * 4) : NULL;
    for (;;) {
        int col = atomic_fetch_add(&J->next, 1);
        if (col >= J->nCols || (J->cancel && *J->cancel)) break;
        int cx = J->cx0 + col, cy = J->cy0 + J->strip_y / XS;
        int ho = 0;
        if (needColl || needGfx) MapgenRenderChunk(J->layout, J->variant, cx, cy, XS, coll, g, o, &ho);
        if (needMark) MapgenRenderMarkers(J->layout, J->variant, cx, cy, XS, mk);
        int px0 = col * XS, w = J->W - px0 < XS ? J->W - px0 : XS, h = J->rows;
        for (int y = 0; y < h; y++) {
            unsigned char *d = J->strip + ((size_t)y * J->W + px0) * J->bpp;
            for (int x = 0; x < w; x++, d += J->bpp) {
                size_t i = (size_t)y * XS + x;
                switch (mode) {
                case EXP_COLL: d[0] = coll[i] ? 0 : 255; break;
                case EXP_OVERLAY: { unsigned q = ho ? o[i] : 0; memcpy(d, &q, 4); break; }
                case EXP_MARK: memcpy(d, &mk[i], 4); break;
                default: {
                    d[0] = (unsigned char)(g[i] & 255); d[1] = (unsigned char)((g[i] >> 8) & 255); d[2] = (unsigned char)((g[i] >> 16) & 255);
                    if (mode == EXP_MAPOVL && ho) Over(d, o[i]);
                    if (mode == EXP_MAPMARK) Over(d, mk[i]);
                }
                }
            }
        }
    }
    free(coll); free(g); free(o); free(mk);
    return 0;
}

int ExportMap(int layoutIdx, int variant, int mode, const char *path, int nThreads, volatile int *progress, volatile int *cancel) {
    const LayoutConf *lc = MapgenLayoutConfOf(layoutIdx);
    if (!lc || mode < 0 || mode >= EXP_MODES) return 1;
    int W = lc->width, H = lc->height;
    int bpp = mode == EXP_COLL ? 1 : ExportHasAlpha(mode) ? 4 : 3;
    if (nThreads <= 0) { nThreads = SDL_GetCPUCount(); if (nThreads < 1) nThreads = 1; if (nThreads > 32) nThreads = 32; }
    PngW *png = PngOpen(path, W, H, bpp);
    if (!png) return 2;
    Job J; memset(&J, 0, sizeof J);
    J.layout = layoutIdx; J.variant = variant; J.mode = mode; J.bpp = bpp; J.W = W; J.H = H; J.cancel = cancel;
    J.nCols = (W + XS - 1) / XS;
    J.cx0 = (int)((long)layoutIdx * MAP_GRID / XS); J.cy0 = (int)((long)variant * MAP_GRID / XS);
    J.strip = (unsigned char *)malloc((size_t)W * XS * bpp);
    if (!J.strip) { PngClose(png); return 3; }
    int err = 0;
    SDL_Thread *th[32];
    for (int y0 = 0; y0 < H && !err; y0 += XS) {
        if (cancel && *cancel) { err = 4; break; }
        J.rows = H - y0 < XS ? H - y0 : XS; J.strip_y = y0; atomic_store(&J.next, 0);
        int nt = nThreads < J.nCols ? nThreads : J.nCols;
        for (int i = 0; i < nt; i++) th[i] = SDL_CreateThread(Worker, "export", &J);
        for (int i = 0; i < nt; i++) SDL_WaitThread(th[i], NULL);
        if (cancel && *cancel) { err = 4; break; }
        err = PngRows(png, J.strip, J.rows);
        if (progress) *progress = (int)((double)(y0 + J.rows) * 1000.0 / H);
        if (ExportProgressCb) ExportProgressCb((int)((double)(y0 + J.rows) * 1000.0 / H));
    }
    free(J.strip);
    int e2 = PngClose(png);
    if (err) remove(path);
    return err ? err : e2;
}
