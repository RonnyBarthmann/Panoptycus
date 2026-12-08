/* Software-Rasterizer (siehe raster.h) */
#include <stdlib.h>
#include <math.h>
#include "raster.h"

Gfx GfxNew(int w, int h) {
    Gfx g; g.w = w; g.h = h; g.ox = g.oy = 0; g.px = (unsigned int *)calloc((size_t)w * h, 4);
    return g;
}
void GfxFree(Gfx *g) { free(g->px); g->px = NULL; }

/* Farbe c (nur RGB) mit Deckkraft a (0..1) über den Pixel legen; x, y in Pufferkoordinaten */
void GfxBlend(Gfx *g, int x, int y, unsigned int c, double a) {
    if (x < 0 || y < 0 || x >= g->w || y >= g->h || a <= 0) return;
    if (a > 1) a = 1;
    unsigned int *p = &g->px[(size_t)y * g->w + x];
    unsigned int d = *p;
    unsigned int da8 = d >> 24;
    if (a >= 0.999) { *p = (c & 0xFFFFFFu) | 0xFF000000u; return; }
    double da = da8 / 255.0;
    double oa = a + da * (1 - a);
    if (oa <= 0) return;
    double wa = a / oa, wd = da * (1 - a) / oa;
    int r = (int)(GFX_R(c) * wa + GFX_R(d) * wd + 0.5);
    int gg = (int)(GFX_G(c) * wa + GFX_G(d) * wd + 0.5);
    int b = (int)(GFX_B(c) * wa + GFX_B(d) * wd + 0.5);
    *p = GC(r, gg, b) | ((unsigned int)(oa * 255 + 0.5) << 24);
}
static double Cov(double d) { double a = 0.5 - d; return a < 0 ? 0 : a > 1 ? 1 : a; }   /* Kantenabdeckung aus Abstand (Pixel) */

void GfxFill(Gfx *g, unsigned int c, int a) {
    for (int i = 0; i < g->w * g->h; i++) g->px[i] = (c & 0xFFFFFFu) | ((unsigned int)a << 24);
}

unsigned int GfxMix(unsigned int a, unsigned int b, double t) {
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    return GC((int)(GFX_R(a) + (GFX_R(b) - GFX_R(a)) * t), (int)(GFX_G(a) + (GFX_G(b) - GFX_G(a)) * t), (int)(GFX_B(a) + (GFX_B(b) - GFX_B(a)) * t));
}

/* Pixelbereich (Pufferkoordinaten) einer Weltkoordinaten-Box, auf den Puffer begrenzt */
static int Range(const Gfx *g, double wx0, double wy0, double wx1, double wy1, int *x0, int *y0, int *x1, int *y1) {
    *x0 = (int)floor(wx0 - g->ox) - 1; *x1 = (int)ceil(wx1 - g->ox) + 1;
    *y0 = (int)floor(wy0 - g->oy) - 1; *y1 = (int)ceil(wy1 - g->oy) + 1;
    if (*x0 < 0) *x0 = 0;
    if (*y0 < 0) *y0 = 0;
    if (*x1 > g->w - 1) *x1 = g->w - 1;
    if (*y1 > g->h - 1) *y1 = g->h - 1;
    return *x0 <= *x1 && *y0 <= *y1;
}

void GfxEllipseS(Gfx *g, double cx, double cy, double rx, double ry, unsigned int c, unsigned int c2, double alpha) {
    int x0, y0, x1, y1;
    if (!Range(g, cx - rx - 1, cy - ry - 1, cx + rx + 1, cy + ry + 1, &x0, &y0, &x1, &y1)) return;
    double rm = rx < ry ? rx : ry;
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
        double dx = (x + 0.5 + g->ox - cx) / rx, dy = (y + 0.5 + g->oy - cy) / ry;
        double d = (sqrt(dx * dx + dy * dy) - 1.0) * rm;
        double cv = Cov(d);
        if (cv <= 0) continue;
        double t = (dx * 0.5 + dy * 0.8 + 1.0) / 2.0;
        GfxBlend(g, x, y, c == c2 ? c : GfxMix(c, c2, t), cv * alpha);
    }
}
void GfxEllipse(Gfx *g, double cx, double cy, double rx, double ry, unsigned int c, double alpha) { GfxEllipseS(g, cx, cy, rx, ry, c, c, alpha); }
void GfxCircle(Gfx *g, double cx, double cy, double r, unsigned int c, double alpha) { GfxEllipseS(g, cx, cy, r, r, c, c, alpha); }
void GfxEllipseO(Gfx *g, double cx, double cy, double rx, double ry, double o, unsigned int c, unsigned int c2) {
    GfxEllipse(g, cx, cy, rx + o, ry + o, 0, 1);
    GfxEllipseS(g, cx, cy, rx, ry, c, c2, 1);
}
void GfxRing(Gfx *g, double cx, double cy, double rx, double ry, double th, unsigned int c, double alpha) {
    int x0, y0, x1, y1;
    if (!Range(g, cx - rx - th - 1, cy - ry - th - 1, cx + rx + th + 1, cy + ry + th + 1, &x0, &y0, &x1, &y1)) return;
    double rm = rx < ry ? rx : ry;
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
        double dx = (x + 0.5 + g->ox - cx) / rx, dy = (y + 0.5 + g->oy - cy) / ry;
        double d = fabs(sqrt(dx * dx + dy * dy) - 1.0) * rm - th / 2;
        GfxBlend(g, x, y, c, Cov(d) * alpha);
    }
}
void GfxCapsule(Gfx *g, double x0, double y0, double x1, double y1, double r0, double r1, unsigned int c, double alpha) {
    double rm = r0 > r1 ? r0 : r1;
    int ax, ay, bx, by;
    if (!Range(g, fmin(x0, x1) - rm - 1, fmin(y0, y1) - rm - 1, fmax(x0, x1) + rm + 1, fmax(y0, y1) + rm + 1, &ax, &ay, &bx, &by)) return;
    double vx = x1 - x0, vy = y1 - y0, l2 = vx * vx + vy * vy;
    for (int y = ay; y <= by; y++) for (int x = ax; x <= bx; x++) {
        double px = x + 0.5 + g->ox - x0, py = y + 0.5 + g->oy - y0;
        double t = l2 > 0 ? (px * vx + py * vy) / l2 : 0; if (t < 0) t = 0; if (t > 1) t = 1;
        double dx = px - vx * t, dy = py - vy * t;
        double d = sqrt(dx * dx + dy * dy) - (r0 + (r1 - r0) * t);
        GfxBlend(g, x, y, c, Cov(d) * alpha);
    }
}
void GfxLine(Gfx *g, double x0, double y0, double x1, double y1, double w, unsigned int c) { GfxCapsule(g, x0, y0, x1, y1, w / 2, w / 2, c, 1); }

void GfxRRect(Gfx *g, double x0, double y0, double x1, double y1, double r, unsigned int c, double alpha) {
    int ax, ay, bx, by;
    if (!Range(g, x0 - 1, y0 - 1, x1 + 1, y1 + 1, &ax, &ay, &bx, &by)) return;
    double cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, hx = (x1 - x0) / 2 - r, hy = (y1 - y0) / 2 - r;
    for (int y = ay; y <= by; y++) for (int x = ax; x <= bx; x++) {
        double qx = fabs(x + 0.5 + g->ox - cx) - hx, qy = fabs(y + 0.5 + g->oy - cy) - hy;
        double ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
        double d = sqrt(ox * ox + oy * oy) + fmin(fmax(qx, qy), 0) - r;
        GfxBlend(g, x, y, c, Cov(d) * alpha);
    }
}

/* gedrehtes Rechteck */
void GfxBox(Gfx *g, double cx, double cy, double hx, double hy, double rot, unsigned int c, double alpha) {
    double rr = sqrt(hx * hx + hy * hy);
    int ax, ay, bx, by;
    if (!Range(g, cx - rr - 1, cy - rr - 1, cx + rr + 1, cy + rr + 1, &ax, &ay, &bx, &by)) return;
    double co = cos(rot), si = sin(rot);
    for (int y = ay; y <= by; y++) for (int x = ax; x <= bx; x++) {
        double px = x + 0.5 + g->ox - cx, py = y + 0.5 + g->oy - cy;
        double u = px * co + py * si, v = -px * si + py * co;
        double qx = fabs(u) - hx, qy = fabs(v) - hy;
        double ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
        double d = sqrt(ox * ox + oy * oy) + fmin(fmax(qx, qy), 0);
        GfxBlend(g, x, y, c, Cov(d) * alpha);
    }
}

/* Polygon (gerade-ungerade-Regel) mit 3x3-Überabtastung */
void GfxPoly(Gfx *g, const double *pt, int n, unsigned int c, double alpha) {
    double minx = 1e18, maxx = -1e18, miny = 1e18, maxy = -1e18;
    for (int i = 0; i < n; i++) { minx = fmin(minx, pt[2 * i]); maxx = fmax(maxx, pt[2 * i]); miny = fmin(miny, pt[2 * i + 1]); maxy = fmax(maxy, pt[2 * i + 1]); }
    int ax, ay, bx, by;
    if (!Range(g, minx, miny, maxx, maxy, &ax, &ay, &bx, &by)) return;
    for (int y = ay; y <= by; y++) for (int x = ax; x <= bx; x++) {
        int hit = 0;
        for (int sy = 0; sy < 3; sy++) for (int sx = 0; sx < 3; sx++) {
            double px = x + g->ox + (sx + 0.5) / 3, py = y + g->oy + (sy + 0.5) / 3; int in = 0;
            for (int i = 0, j = n - 1; i < n; j = i++) {
                double xi = pt[2 * i], yi = pt[2 * i + 1], xj = pt[2 * j], yj = pt[2 * j + 1];
                if (((yi > py) != (yj > py)) && (px < (xj - xi) * (py - yi) / (yj - yi) + xi)) in = !in;
            }
            hit += in;
        }
        if (hit) GfxBlend(g, x, y, c, alpha * hit / 9.0);
    }
}

void GfxLeaf(Gfx *g, double x0, double y0, double x1, double y1, double w, unsigned int c, unsigned int edge) {
    double pt[48]; int n = 0;
    double dx = x1 - x0, dy = y1 - y0, l = sqrt(dx * dx + dy * dy); if (l < 1e-6) return;
    double nx = -dy / l, ny = dx / l;
    for (int side = 0; side < 2; side++)
        for (int i = 0; i <= 10; i++) {
            int k = side ? 10 - i : i;
            double t = k / 10.0, ww = w * sin(3.14159265 * pow(t, 0.75)) * 0.5 * (side ? -1 : 1);
            pt[2 * n] = x0 + dx * t + nx * ww; pt[2 * n + 1] = y0 + dy * t + ny * ww; n++;
        }
    double big[48];
    double mx = (x0 + x1) / 2, my = (y0 + y1) / 2;
    for (int i = 0; i < n; i++) { big[2 * i] = mx + (pt[2 * i] - mx) * 1.06 + (pt[2 * i] - mx > 0 ? 1 : -1) * 0.8; big[2 * i + 1] = my + (pt[2 * i + 1] - my) * 1.06; }
    GfxPoly(g, big, n, edge, 1);
    GfxPoly(g, pt, n, c, 1);
}

unsigned int GfxHash(unsigned int a, unsigned int b) {
    unsigned int h = a * 374761393u + b * 668265263u; h = (h ^ (h >> 13)) * 1274126177u; return h ^ (h >> 16);
}
double GfxRnd(unsigned int a, unsigned int b) { return (GfxHash(a, b) & 0xFFFFFF) / 16777216.0; }
