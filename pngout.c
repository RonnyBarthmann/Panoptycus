#include "pngout.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

struct PngW {
    FILE *f; z_stream z; int w, h, ch, rowsDone, err;
    unsigned char *out; size_t outCap; unsigned char *line;
};

static void Be32(unsigned char *p, unsigned v) { p[0] = (unsigned char)(v >> 24); p[1] = (unsigned char)(v >> 16); p[2] = (unsigned char)(v >> 8); p[3] = (unsigned char)v; }

static void Chunk(PngW *p, const char *type, const unsigned char *data, size_t n) {
    unsigned char hd[8]; Be32(hd, (unsigned)n); memcpy(hd + 4, type, 4);
    unsigned long crc = crc32(0, (const unsigned char *)type, 4);
    if (n) crc = crc32(crc, data, (unsigned)n);
    unsigned char tl[4]; Be32(tl, (unsigned)crc);
    if (fwrite(hd, 1, 8, p->f) != 8 || (n && fwrite(data, 1, n, p->f) != n) || fwrite(tl, 1, 4, p->f) != 4) p->err = 1;
}

PngW *PngOpen(const char *path, int w, int h, int channels) {
    if (w < 1 || h < 1 || (channels != 1 && channels != 3 && channels != 4)) return NULL;
    PngW *p = (PngW *)calloc(1, sizeof *p);
    p->f = fopen(path, "wb");
    if (!p->f) { free(p); return NULL; }
    p->w = w; p->h = h; p->ch = channels;
    static const unsigned char sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    fwrite(sig, 1, 8, p->f);
    unsigned char ihdr[13]; Be32(ihdr, (unsigned)w); Be32(ihdr + 4, (unsigned)h);
    ihdr[8] = 8; ihdr[9] = channels == 1 ? 0 : channels == 3 ? 2 : 6; ihdr[10] = ihdr[11] = ihdr[12] = 0;
    Chunk(p, "IHDR", ihdr, 13);
    if (deflateInit(&p->z, 3) != Z_OK) { fclose(p->f); free(p); return NULL; }
    p->outCap = 1 << 18; p->out = (unsigned char *)malloc(p->outCap);
    p->line = (unsigned char *)malloc((size_t)w * channels + 1);
    return p;
}

static void Pump(PngW *p, int flush) {
    for (;;) {
        p->z.next_out = p->out; p->z.avail_out = (uInt)p->outCap;
        int r = deflate(&p->z, flush);
        size_t got = p->outCap - p->z.avail_out;
        if (got) Chunk(p, "IDAT", p->out, got);
        if (r == Z_STREAM_END) break;
        if (r != Z_OK && r != Z_BUF_ERROR) { p->err = 1; break; }
        if (p->z.avail_out != 0 && p->z.avail_in == 0) break;
    }
}

int PngRows(PngW *p, const unsigned char *rows, int n) {
    size_t rb = (size_t)p->w * p->ch;
    for (int i = 0; i < n && p->rowsDone < p->h; i++, p->rowsDone++) {
        const unsigned char *src = rows + (size_t)i * rb;
        p->line[0] = 0; memcpy(p->line + 1, src, rb);
        p->z.next_in = p->line; p->z.avail_in = (uInt)(rb + 1);
        Pump(p, Z_NO_FLUSH);
    }
    return p->err;
}

int PngClose(PngW *p) {
    if (!p) return 1;
    p->z.next_in = p->line; p->z.avail_in = 0;
    Pump(p, Z_FINISH);
    Chunk(p, "IEND", NULL, 0);
    deflateEnd(&p->z);
    int err = p->err | (p->rowsDone != p->h) | (fclose(p->f) != 0);
    free(p->out); free(p->line); free(p);
    return err;
}
