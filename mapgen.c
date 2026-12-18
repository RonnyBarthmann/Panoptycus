/* Kartengenerator: Wegenetze (Layouts) und Chunk-Grafik/-Kollision. Chunk-Verwaltung: siehe unten. */
#include <SDL.h>
#ifdef _WIN32
#include <windows.h>
#endif
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "raster.h"
#include "mapgen.h"

#define PI 3.14159265358979
#define PATH_HALF 250.0                 /* halbe Wegbreite: Wege sind 500 Pixel breit */

/* ================================================================== */
/* Zufall und Rauschen                                                */
/* ================================================================== */

typedef struct { unsigned s; } Rng;
static unsigned RngNext(Rng *r) { unsigned x = r->s; x ^= x << 13; x ^= x >> 17; x ^= x << 5; r->s = x ? x : 0x9E3779B9u; return r->s; }
static double Rng01(Rng *r) { return (RngNext(r) & 0xFFFFFF) / 16777216.0; }
static int RngInt(Rng *r, int n) { return n > 0 ? (int)(RngNext(r) % (unsigned)n) : 0; }
static void RngSeed(Rng *r, unsigned a, unsigned b, unsigned c) { r->s = GfxHash(GfxHash(a, b), c) | 1u; for (int i = 0; i < 3; i++) RngNext(r); }

static double Smooth(double t) { return t * t * (3 - 2 * t); }
/* Wertrauschen 0..1, stetig über die ganze Welt */
static double VNoise(double x, double y, unsigned seed) {
    double fx = floor(x), fy = floor(y);
    int ix = (int)fx, iy = (int)fy;
    double tx = Smooth(x - fx), ty = Smooth(y - fy);
    double a = GfxRnd(ix + seed * 7919u, iy), b = GfxRnd(ix + 1 + seed * 7919u, iy);
    double c = GfxRnd(ix + seed * 7919u, iy + 1), d = GfxRnd(ix + 1 + seed * 7919u, iy + 1);
    return (a + (b - a) * tx) * (1 - ty) + (c + (d - c) * tx) * ty;
}
static double Fbm(double x, double y, unsigned seed) {
    return VNoise(x, y, seed) * 0.5 + VNoise(x * 2.03, y * 2.03, seed + 1) * 0.3 + VNoise(x * 4.1, y * 4.1, seed + 2) * 0.2;
}

/* Zellmuster (Pflaster): liefert Zell-ID, Abstand zum Zellkern (f1) und zum zweitnächsten (f2) */
static void Cells(double x, double y, double cell, unsigned seed, unsigned *id, double *f1, double *f2) {
    double gx = x / cell, gy = y / cell;
    int ix = (int)floor(gx), iy = (int)floor(gy);
    double b1 = 1e9, b2 = 1e9; unsigned bid = 0;
    for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {
        int cx = ix + i, cy = iy + j;
        unsigned h = GfxHash(cx + seed * 31u, cy * 17 + (int)seed);
        double px = cx + 0.15 + (h & 1023) / 1023.0 * 0.7, py = cy + 0.15 + ((h >> 10) & 1023) / 1023.0 * 0.7;
        double dx = px - gx, dy = py - gy, d = sqrt(dx * dx + dy * dy);
        if (d < b1) { b2 = b1; b1 = d; bid = h; } else if (d < b2) b2 = d;
    }
    *id = bid; *f1 = b1 * cell; *f2 = b2 * cell;
}

/* ================================================================== */
/* Layout: Wegenetz als Baum auf einem verschobenen Gitter            */
/* ================================================================== */

struct MapLayout {
    LayoutConf conf;
    int    nNode;  double *nx, *ny; int *parent, *kind; double *rad;   /* kind: 0 Hauptweg, 1 Seitengasse */
    int    nSeg;   double *sax, *say, *sbx, *sby, *sr; int *sNode;     /* Segmente: Wegstücke und Plätze */
    int    gw, gh; int *cellStart, *cellList;                          /* Beschleunigung: Segmente je 512er-Zelle */
    int    start, boss;
    double startX, startY, startDx, startDy;
    int    nWay;   double *way;
    int    nSpawn; MgSpawn *spawn;
    double pathLen;
};

#define CELL 512

static double SegDist(double px, double py, double ax, double ay, double bx, double by, double *tOut) {
    double vx = bx - ax, vy = by - ay, l2 = vx * vx + vy * vy;
    double t = l2 > 0 ? ((px - ax) * vx + (py - ay) * vy) / l2 : 0;
    if (t < 0) t = 0; else if (t > 1) t = 1;
    if (tOut) *tOut = t;
    double dx = px - (ax + vx * t), dy = py - (ay + vy * t);
    return sqrt(dx * dx + dy * dy);
}

static void BuildAccel(MapLayout *L) {
    L->gw = (L->conf.width + CELL - 1) / CELL; L->gh = (L->conf.height + CELL - 1) / CELL;
    int nc = L->gw * L->gh;
    int *cnt = (int *)calloc((size_t)nc + 1, sizeof(int));
    const double Q = 950.0;
    for (int pass = 0; pass < 2; pass++) {
        if (pass == 1) {
            int sum = 0; for (int i = 0; i < nc; i++) { int c = cnt[i]; cnt[i] = sum; sum += c; }
            cnt[nc] = sum; L->cellStart = (int *)malloc(((size_t)nc + 1) * sizeof(int)); memcpy(L->cellStart, cnt, ((size_t)nc + 1) * sizeof(int));
            L->cellList = (int *)malloc(((size_t)sum + 1) * sizeof(int));
            for (int i = 0; i < nc; i++) cnt[i] = L->cellStart[i];
        }
        for (int s = 0; s < L->nSeg; s++) {
            double r = L->sr[s] + Q;
            double minx = fmin(L->sax[s], L->sbx[s]) - r, maxx = fmax(L->sax[s], L->sbx[s]) + r;
            double miny = fmin(L->say[s], L->sby[s]) - r, maxy = fmax(L->say[s], L->sby[s]) + r;
            int x0 = (int)floor(minx / CELL), x1 = (int)floor(maxx / CELL), y0 = (int)floor(miny / CELL), y1 = (int)floor(maxy / CELL);
            if (x0 < 0) x0 = 0;
            if (y0 < 0) y0 = 0;
            if (x1 >= L->gw) x1 = L->gw - 1;
            if (y1 >= L->gh) y1 = L->gh - 1;
            for (int cy = y0; cy <= y1; cy++) for (int cx = x0; cx <= x1; cx++) {
                /* genauer: Abstand Segment - Zellrechteck */
                double mx = (cx + 0.5) * CELL, my = (cy + 0.5) * CELL;
                double d = SegDist(mx, my, L->sax[s], L->say[s], L->sbx[s], L->sby[s], NULL) - L->sr[s] - CELL * 0.7072;
                if (d > Q) continue;
                int ci = cy * L->gw + cx;
                if (pass == 0) cnt[ci]++; else L->cellList[cnt[ci]++] = s;
            }
        }
    }
    free(cnt);
}

/* Vorzeichenbehafteter Abstand zum Wegnetz (negativ = auf dem Weg). Weit entfernt: 1000.
 * seg/t: nächstes Wegstück und Position darauf (nur für Erdwege) */
static double PathField(const MapLayout *L, double x, double y, int *seg, double *t) {
    if (x < 0 || y < 0 || x >= L->conf.width || y >= L->conf.height) { if (seg) *seg = -1; return 1000.0; }
    int ci = ((int)y / CELL) * L->gw + (int)x / CELL;
    double best = 1000.0; int bs = -1; double bt = 0;
    for (int k = L->cellStart[ci]; k < L->cellStart[ci + 1]; k++) {
        int s = L->cellList[k]; double tt;
        double d = SegDist(x, y, L->sax[s], L->say[s], L->sbx[s], L->sby[s], &tt) - L->sr[s];
        if (d < best) { best = d; bs = s; bt = tt; }
    }
    if (seg) *seg = bs;
    if (t) *t = bt;
    return best;
}

static void AddSeg(MapLayout *L, double ax, double ay, double bx, double by, double r, int node) {
    int s = L->nSeg++;
    L->sax[s] = ax; L->say[s] = ay; L->sbx[s] = bx; L->sby[s] = by; L->sr[s] = r; L->sNode[s] = node;
}

MapLayout *MapgenBuildLayout(const LayoutConf *conf) {
    if (conf->width < 4096 || conf->height < 4096 || conf->spacing < 1000) return NULL;
    MapLayout *L = (MapLayout *)calloc(1, sizeof *L);
    L->conf = *conf;
    const double margin = 800;
    int cols = (int)((conf->width - 2 * margin) / conf->spacing), rows = (int)((conf->height - 2 * margin) / conf->spacing);
    if (cols < 2) cols = 2;
    if (rows < 2) rows = 2;
    double cw = (conf->width - 2 * margin) / cols, ch = (conf->height - 2 * margin) / rows;
    int cap = cols * rows + 8;
    L->nx = (double *)calloc(cap, sizeof(double)); L->ny = (double *)calloc(cap, sizeof(double));
    L->parent = (int *)calloc(cap, sizeof(int)); L->kind = (int *)calloc(cap, sizeof(int)); L->rad = (double *)calloc(cap, sizeof(double));
    int *occ = (int *)malloc(sizeof(int) * (size_t)cols * rows);     /* Knoten-Index je Gitterzelle oder -1 */
    int *dead = (int *)calloc((size_t)cols * rows, sizeof(int));
    for (int i = 0; i < cols * rows; i++) occ[i] = -1;
    Rng rng; RngSeed(&rng, conf->seed, 0xA11CE, 1);
    int vertical = conf->height >= conf->width;
    /* Gitterzelle (i = Spalte, j = Zeile) -> Position mit Versatz */
    #define POSX(i, j) (margin + ((i) + 0.5) * cw + (Rng01(&jr) - 0.5) * cw * 0.40)
    #define POSY(i, j) (margin + ((j) + 0.5) * ch + (Rng01(&jr) - 0.5) * ch * 0.40)
    static const int DI[4] = { 1, -1, 0, 0 }, DJ[4] = { 0, 0, 1, -1 };
    /* Hauptweg: zufälliger Weg ohne Selbstberührung von einem Ende zum anderen, mit Zurücksetzen */
    int path[4096], plen = 0, ok = 0;
    for (int attempt = 0; attempt < 40 && !ok; attempt++) {
        memset(dead, 0, sizeof(int) * (size_t)cols * rows);
        plen = 0;
        int si = vertical ? cols / 4 + RngInt(&rng, (cols + 1) / 2) : cols - 1;
        int sj = vertical ? rows - 1 : rows / 4 + RngInt(&rng, (rows + 1) / 2);
        int ci = si, cj = sj;
        path[plen++] = cj * cols + ci; dead[cj * cols + ci] = 1;
        int guard = 0;
        while (guard++ < 200000) {
            int goal = vertical ? (cj == 0) : (ci == 0);
            if (goal && plen >= conf->spineNodes * 0.7) { ok = 1; break; }
            if (goal && attempt > 25) { ok = 1; break; }
            double w[4]; double tot = 0; int remaining = vertical ? cj : ci;
            int wantMore = plen + remaining < conf->spineNodes;
            for (int d = 0; d < 4; d++) {
                int ni = ci + DI[d], nj = cj + DJ[d];
                w[d] = 0;
                if (ni < 0 || nj < 0 || ni >= cols || nj >= rows || dead[nj * cols + ni]) continue;
                int fwd = vertical ? (DJ[d] < 0) : (DI[d] < 0), back = vertical ? (DJ[d] > 0) : (DI[d] > 0);
                w[d] = fwd ? (wantMore ? 1.2 : 3.0) : back ? 0.5 : (wantMore ? 2.6 : 1.4);
                tot += w[d];
            }
            if (tot <= 0) {                                          /* Sackgasse: zurück */
                if (plen <= 1) break;
                plen--; ci = path[plen - 1] % cols; cj = path[plen - 1] / cols;
                continue;
            }
            double pick = Rng01(&rng) * tot; int d = 0;
            for (; d < 3; d++) { if (pick < w[d]) break; pick -= w[d]; }
            ci += DI[d]; cj += DJ[d]; path[plen++] = cj * cols + ci; dead[cj * cols + ci] = 1;
            if (plen >= 4000) break;
        }
        if (!ok) continue;
    }
    if (!ok) { free(occ); free(dead); free(L->nx); free(L->ny); free(L->parent); free(L->kind); free(L->rad); free(L); return NULL; }
    Rng jr; RngSeed(&jr, conf->seed, 0xB0B, 2);
    for (int k = 0; k < plen; k++) {
        int ci = path[k] % cols, cj = path[k] / cols, n = L->nNode++;
        L->nx[n] = POSX(ci, cj); L->ny[n] = POSY(ci, cj); L->parent[n] = n - 1; L->kind[n] = 0; occ[path[k]] = n;
    }
    L->start = 0; L->boss = plen - 1;
    /* Seitengassen */
    int guard = 0;
    for (int b = 0; b < conf->branches && guard < conf->branches * 40; guard++) {
        int from = 1 + RngInt(&rng, L->nNode - 1);
        if (from >= L->nNode) continue;
        int ci = -1, cj = -1;
        for (int j = 0; j < rows && ci < 0; j++) for (int i = 0; i < cols; i++) if (occ[j * cols + i] == from) { ci = i; cj = j; break; }
        if (ci < 0) continue;
        int len = conf->branchMin + RngInt(&rng, conf->branchMax - conf->branchMin + 1);
        int prev = from, made = 0;
        for (int s = 0; s < len; s++) {
            int tries[4], nt = 0;
            for (int d = 0; d < 4; d++) { int ni = ci + DI[d], nj = cj + DJ[d]; if (ni >= 0 && nj >= 0 && ni < cols && nj < rows && occ[nj * cols + ni] < 0) tries[nt++] = d; }
            if (!nt) break;
            int d = tries[RngInt(&rng, nt)];
            ci += DI[d]; cj += DJ[d];
            int n = L->nNode++;
            L->nx[n] = POSX(ci, cj); L->ny[n] = POSY(ci, cj); L->parent[n] = prev; L->kind[n] = 1; occ[cj * cols + ci] = n; prev = n; made++;
        }
        if (made >= 1) b++;
    }
    /* Plätze: Start, Boss, Gassenenden, zufällige Kreuzungen */
    int *childCount = (int *)calloc(L->nNode, sizeof(int));
    for (int i = 1; i < L->nNode; i++) childCount[L->parent[i]]++;
    L->rad[L->start] = 480; L->rad[L->boss] = 900;
    for (int i = 1; i < L->nNode; i++) if (childCount[i] == 0 && i != L->boss) L->rad[i] = 560;
    for (int p = 0; p < conf->plazas; p++) { int i = 1 + RngInt(&rng, L->nNode - 1); if (L->rad[i] == 0) L->rad[i] = 420 + RngInt(&rng, 200); }
    /* Segmente */
    int segCap = L->nNode * 2 + 4;
    L->sax = (double *)malloc(segCap * sizeof(double)); L->say = (double *)malloc(segCap * sizeof(double));
    L->sbx = (double *)malloc(segCap * sizeof(double)); L->sby = (double *)malloc(segCap * sizeof(double));
    L->sr = (double *)malloc(segCap * sizeof(double)); L->sNode = (int *)malloc(segCap * sizeof(int));
    for (int i = 1; i < L->nNode; i++) {
        int p = L->parent[i];
        AddSeg(L, L->nx[i], L->ny[i], L->nx[p], L->ny[p], PATH_HALF, i);
        L->pathLen += hypot(L->nx[i] - L->nx[p], L->ny[i] - L->ny[p]);
    }
    for (int i = 0; i < L->nNode; i++) if (L->rad[i] > 0) AddSeg(L, L->nx[i], L->ny[i], L->nx[i], L->ny[i], L->rad[i], -1 - i);
    BuildAccel(L);
    /* Start */
    L->startX = L->nx[0]; L->startY = L->ny[0];
    { int c1 = L->nNode > 1 ? 1 : 0; double dx = L->nx[c1] - L->nx[0], dy = L->ny[c1] - L->ny[0], l = hypot(dx, dy); if (l < 1) l = 1; L->startDx = dx / l; L->startDy = dy / l; }
    /* Route: Rundgang durch alle Seitengassen, zuletzt der Hauptweg zum Boss */
    L->way = (double *)malloc(sizeof(double) * 2 * MAPGEN_MAX_WAY);
    {
        int *first = (int *)malloc(sizeof(int) * L->nNode), *next = (int *)malloc(sizeof(int) * L->nNode);
        for (int i = 0; i < L->nNode; i++) first[i] = next[i] = -1;
        /* Kinder: Hauptweg-Kind zuletzt (Liste von hinten füllen) */
        for (int i = L->nNode - 1; i >= 1; i--) if (L->kind[i] == 0) { next[i] = first[L->parent[i]]; first[L->parent[i]] = i; }
        for (int i = L->nNode - 1; i >= 1; i--) if (L->kind[i] == 1) { next[i] = first[L->parent[i]]; first[L->parent[i]] = i; }
        /* Hauptweg-Kind soll als letztes besucht werden: Branches stehen jetzt vorn */
        int stack[4096], iter[4096], sp = 0;
        stack[0] = 0; iter[0] = first[0]; sp = 1;
        L->nWay = 0;
        L->way[0] = L->nx[0]; L->way[1] = L->ny[0]; L->nWay = 1;
        while (sp > 0 && L->nWay < MAPGEN_MAX_WAY - 2) {
            int n = stack[sp - 1], c = iter[sp - 1];
            if (c < 0) {                                              /* fertig: zurück zum Elternknoten */
                sp--;
                if (sp > 0 && L->kind[n] == 1) { int p = stack[sp - 1]; L->way[2 * L->nWay] = L->nx[p]; L->way[2 * L->nWay + 1] = L->ny[p]; L->nWay++; }
                continue;
            }
            iter[sp - 1] = next[c];
            if (L->kind[c] == 1 && !conf->tourBranches) continue;
            L->way[2 * L->nWay] = L->nx[c]; L->way[2 * L->nWay + 1] = L->ny[c]; L->nWay++;
            if (sp < 4000) { stack[sp] = c; iter[sp] = first[c]; sp++; }
        }
        free(first); free(next);
    }
    /* Monster */
    L->spawn = (MgSpawn *)malloc(sizeof(MgSpawn) * MAPGEN_MAX_SPAWN);
    {
        Rng sr; RngSeed(&sr, conf->seed, 0x5A, 3);
        int n = 0, reserve = 220;
        double stepLen = 1000.0 / (conf->density > 0.05 ? conf->density : 0.05);
        for (int i = 1; i < L->nNode; i++) {
            int p = L->parent[i];
            double ax = L->nx[p], ay = L->ny[p], bx = L->nx[i], by = L->ny[i];
            double len = hypot(bx - ax, by - ay), dx = (bx - ax) / len, dy = (by - ay) / len;
            for (double s = 500 + Rng01(&sr) * stepLen * 0.5; s < len - 400; s += stepLen * (0.6 + Rng01(&sr) * 0.8)) {
                int pack = 1 + RngInt(&sr, 3);
                for (int k = 0; k < pack && n < MAPGEN_MAX_SPAWN - reserve; k++) {
                    double along = s + (Rng01(&sr) - 0.5) * 160, across = (Rng01(&sr) - 0.5) * 300;
                    double x = ax + dx * along - dy * across, y = ay + dy * along + dx * across;
                    if (hypot(x - L->startX, y - L->startY) < 1100) continue;
                    L->spawn[n].x = x; L->spawn[n].y = y; L->spawn[n].role = SPAWN_NORMAL; n++;
                }
            }
        }
        for (int i = 1; i < L->nNode; i++) if (L->rad[i] > 0 && i != L->boss) {            /* Platz: Ring aus Monstern + Wächter */
            int ring = 5 + (int)(L->rad[i] / 120);
            for (int k = 0; k < ring && n < MAPGEN_MAX_SPAWN - reserve; k++) {
                double a = k * 2 * PI / ring, rr = L->rad[i] * (0.45 + 0.25 * Rng01(&sr));
                L->spawn[n].x = L->nx[i] + cos(a) * rr; L->spawn[n].y = L->ny[i] + sin(a) * rr; L->spawn[n].role = SPAWN_NORMAL; n++;
            }
        }
        for (int i = 1; i < L->nNode && n < MAPGEN_MAX_SPAWN - 1; i++) {                    /* Unter-Bosse: Gassenenden und bei großen Karten entlang der Gassen */
            int mini = 0;
            if (childCount[i] == 0 && i != L->boss) mini = 1;
            else if (conf->style != MAPSTYLE_FIELD && L->kind[i] == 0 && i % 14 == 7) mini = 1;
            else if (conf->style != MAPSTYLE_FIELD && L->kind[i] == 1 && i % 9 == 4) mini = 1;
            if (mini) { L->spawn[n].x = L->nx[i]; L->spawn[n].y = L->ny[i]; L->spawn[n].role = SPAWN_MINIBOSS; n++; }
        }
        L->spawn[n].x = L->nx[L->boss]; L->spawn[n].y = L->ny[L->boss]; L->spawn[n].role = SPAWN_BOSS; n++;
        L->nSpawn = n;
    }
    free(childCount); free(occ); free(dead);
    return L;
}

void MapgenFreeLayout(MapLayout *L) {
    if (!L) return;
    free(L->nx); free(L->ny); free(L->parent); free(L->kind); free(L->rad);
    free(L->sax); free(L->say); free(L->sbx); free(L->sby); free(L->sr); free(L->sNode);
    free(L->cellStart); free(L->cellList); free(L->way); free(L->spawn); free(L);
}

void MapgenLayoutInfo(const MapLayout *l, double *startX, double *startY, double *startDirX, double *startDirY,
                      const double **wayXY, int *nWay, const MgSpawn **spawns, int *nSpawn, double *pathLen) {
    if (startX) *startX = l->startX;
    if (startY) *startY = l->startY;
    if (startDirX) *startDirX = l->startDx;
    if (startDirY) *startDirY = l->startDy;
    if (wayXY) *wayXY = l->way;
    if (nWay) *nWay = l->nWay;
    if (spawns) *spawns = l->spawn;
    if (nSpawn) *nSpawn = l->nSpawn;
    if (pathLen) *pathLen = l->pathLen;
}

/* ================================================================== */
/* Gestaltung: Themen je Kapitel / Stufe                              */
/* ================================================================== */

enum { TREE_LEAFY, TREE_CONIFER, TREE_DEAD, TREE_SNOW, TREE_CRYSTAL, TREE_EMBER, TREE_VOID };
enum { POND_WATER, POND_MUD, POND_ICE, POND_LAVA, POND_VOID, POND_BLOOD };

typedef struct {
    unsigned g1, g2, g3, verge;                 /* Boden: Grundfarben, Flecken, Wegrand */
    unsigned st1, st2, st3, gap;                /* Pflaster */
    unsigned roof1, roof2, wall, trim;          /* Gebäude / Mauern */
    unsigned water, shore;                      /* Teiche */
    unsigned trunk, leaf1, leaf2;               /* Bäume */
    unsigned glowc;                             /* Leuchtfarbe (Risse, Runen, Kristalle) */
    int    tree, pond;
    double houses, trees, ponds, gardens, decor, arches, glow, wallEdge, fenceEdge, hedgeEdge;
    double decay;
} Theme;

static unsigned Mix(unsigned a, unsigned b, double t) { return GfxMix(a, b, t); }

static void ThemeField(Theme *t, int v) {
    static const Theme T[10] = {
      /* 0 Grenzland: Dorf und Wiesen */
      { GC(92,150,64), GC(112,168,76), GC(150,122,84), GC(82,140,58), GC(150,140,128), GC(170,160,144), GC(124,116,106), GC(66,60,54),
        GC(178,86,60), GC(146,66,46), GC(218,204,172), GC(120,86,60), GC(70,130,190), GC(190,180,140), GC(96,66,40), GC(60,130,50), GC(86,158,62), GC(255,230,140),
        TREE_LEAFY, POND_WATER, 0.50, 0.55, 0.20, 0.30, 0.55, 0.30, 0.0, 0.25, 0.30, 0.20, 0 },
      /* 1 Dunkelwald */
      { GC(40,84,48), GC(52,100,56), GC(76,60,40), GC(34,74,42), GC(116,118,108), GC(132,134,122), GC(92,92,84), GC(48,48,44),
        GC(98,76,54), GC(78,58,40), GC(120,100,76), GC(70,52,36), GC(46,92,110), GC(70,90,70), GC(70,50,34), GC(28,82,46), GC(42,108,60), GC(160,255,170),
        TREE_CONIFER, POND_WATER, 0.18, 1.00, 0.16, 0.05, 0.45, 0.25, 0.0, 0.10, 0.20, 0.50, 0 },
      /* 2 Sumpf der Vergessenen */
      { GC(84,98,52), GC(98,112,60), GC(72,58,40), GC(70,86,44), GC(116,112,96), GC(132,126,108), GC(94,90,76), GC(52,48,40),
        GC(90,76,52), GC(70,60,42), GC(108,98,74), GC(64,52,36), GC(78,96,58), GC(96,88,56), GC(66,54,38), GC(78,102,50), GC(98,124,58), GC(190,255,120),
        TREE_DEAD, POND_MUD, 0.20, 0.55, 0.60, 0.05, 0.50, 0.20, 0.0, 0.15, 0.15, 0.40, 0 },
      /* 3 Aschewüste */
      { GC(150,130,108), GC(170,148,120), GC(112,100,88), GC(140,120,100), GC(132,120,110), GC(150,138,126), GC(104,94,86), GC(60,54,50),
        GC(72,62,58), GC(54,46,44), GC(110,98,88), GC(60,52,48), GC(36,32,34), GC(70,62,58), GC(52,42,38), GC(70,60,52), GC(90,76,64), GC(255,150,60),
        TREE_EMBER, POND_BLOOD, 0.35, 0.18, 0.12, 0.00, 0.60, 0.25, 0.25, 0.30, 0.05, 0.05, 0 },
      /* 4 Frostgipfel */
      { GC(226,234,242), GC(242,247,252), GC(176,198,222), GC(214,226,238), GC(166,182,200), GC(186,200,216), GC(130,146,166), GC(80,92,110),
        GC(238,242,248), GC(192,204,220), GC(150,166,186), GC(110,124,144), GC(150,204,234), GC(220,236,248), GC(88,70,60), GC(224,236,246), GC(190,212,232), GC(150,230,255),
        TREE_SNOW, POND_ICE, 0.30, 0.55, 0.22, 0.00, 0.45, 0.25, 0.0, 0.20, 0.20, 0.05, 0 },
      /* 5 Kristallhöhlen */
      { GC(58,56,76), GC(72,68,94), GC(40,38,54), GC(52,50,70), GC(92,88,114), GC(110,106,134), GC(70,66,90), GC(30,28,42),
        GC(84,80,104), GC(64,60,82), GC(100,96,124), GC(70,66,90), GC(40,110,170), GC(90,130,190), GC(70,60,84), GC(90,200,255), GC(220,110,255), GC(120,240,255),
        TREE_CRYSTAL, POND_WATER, 0.10, 0.70, 0.35, 0.00, 0.45, 0.30, 0.55, 0.30, 0.0, 0.0, 0 },
      /* 6 Verlorene Stadt */
      { GC(112,108,102), GC(128,124,116), GC(80,76,70), GC(100,98,92), GC(88,90,94), GC(104,106,110), GC(70,72,76), GC(36,36,40),
        GC(122,116,108), GC(98,94,88), GC(154,146,134), GC(110,104,96), GC(64,70,70), GC(80,80,74), GC(60,50,40), GC(66,80,56), GC(80,94,64), GC(255,200,120),
        TREE_DEAD, POND_MUD, 0.80, 0.18, 0.12, 0.00, 0.85, 0.40, 0.05, 0.40, 0.0, 0.0, 0 },
      /* 7 Vulkanschmiede */
      { GC(54,46,46), GC(70,58,54), GC(34,28,28), GC(48,40,40), GC(78,70,70), GC(94,84,82), GC(60,52,52), GC(24,20,20),
        GC(70,60,64), GC(52,44,48), GC(96,84,84), GC(160,70,30), GC(255,110,30), GC(60,40,36), GC(44,34,30), GC(80,50,40), GC(110,60,44), GC(255,140,40),
        TREE_EMBER, POND_LAVA, 0.40, 0.14, 0.45, 0.00, 0.55, 0.30, 0.80, 0.30, 0.0, 0.0, 0 },
      /* 8 Schattenreich */
      { GC(44,30,66), GC(58,40,84), GC(28,20,44), GC(40,28,60), GC(70,56,96), GC(88,70,118), GC(54,42,76), GC(20,14,34),
        GC(40,28,56), GC(30,20,44), GC(66,48,88), GC(140,80,220), GC(30,10,60), GC(90,50,150), GC(34,22,48), GC(70,30,110), GC(110,50,170), GC(190,110,255),
        TREE_VOID, POND_VOID, 0.35, 0.40, 0.35, 0.00, 0.55, 0.30, 0.70, 0.30, 0.0, 0.0, 0 },
      /* 9 Der Abgrund */
      { GC(80,24,24), GC(104,32,30), GC(40,12,14), GC(70,20,22), GC(96,56,52), GC(116,70,64), GC(70,40,38), GC(24,8,8),
        GC(48,16,18), GC(32,10,12), GC(100,50,46), GC(255,60,40), GC(170,10,10), GC(120,30,24), GC(40,16,16), GC(110,20,20), GC(150,36,30), GC(255,80,50),
        TREE_VOID, POND_BLOOD, 0.35, 0.22, 0.50, 0.00, 0.60, 0.30, 0.90, 0.30, 0.0, 0.0, 0 },
    };
    *t = T[v < 0 ? 0 : v > 9 ? 9 : v];
    t->decay = v / 9.0;
}

static void ThemeTemple(Theme *t, int v) {
    double k = v / 9.0;
    memset(t, 0, sizeof *t);
    t->g1 = Mix(GC(228,224,214), GC(52,34,44), k); t->g2 = Mix(GC(244,240,232), GC(78,48,56), k); t->g3 = Mix(GC(190,186,200), GC(30,18,28), k);
    t->verge = Mix(GC(200,196,186), GC(40,26,34), k);
    t->st1 = Mix(GC(236,232,222), GC(66,42,52), k); t->st2 = Mix(GC(250,247,240), GC(92,56,64), k); t->st3 = Mix(GC(206,200,214), GC(44,28,40), k);
    t->gap = Mix(GC(150,146,150), GC(16,8,14), k);
    t->roof1 = Mix(GC(120,116,134), GC(40,24,34), k); t->roof2 = Mix(GC(96,92,112), GC(28,16,24), k);
    t->wall = Mix(GC(150,146,164), GC(60,34,46), k); t->trim = Mix(GC(236,208,120), GC(255,90,50), k);
    t->water = Mix(GC(80,160,230), GC(160,20,20), k); t->shore = Mix(GC(190,210,230), GC(80,30,30), k);
    t->trunk = Mix(GC(200,196,190), GC(70,50,50), k); t->leaf1 = Mix(GC(255,236,140), GC(255,70,40), k); t->leaf2 = Mix(GC(160,210,255), GC(180,30,70), k);
    t->glowc = k < 0.35 ? Mix(GC(255,226,130), GC(130,230,255), k / 0.35) : Mix(GC(130,230,255), GC(255,60,40), (k - 0.35) / 0.65);
    t->tree = TREE_CRYSTAL; t->pond = k < 0.5 ? POND_WATER : POND_BLOOD;
    t->houses = 0.35; t->ponds = 0.15; t->decor = 0.65; t->arches = 0.85; t->glow = 0.25 + 0.6 * k;
    t->decay = k;
}

static void ThemeRuins(Theme *t, int v) {
    double k = v / 9.0;
    memset(t, 0, sizeof *t);
    t->g1 = Mix(GC(96,140,70), GC(70,50,46), k); t->g2 = Mix(GC(116,158,80), GC(96,58,52), k); t->g3 = Mix(GC(150,128,92), GC(40,26,26), k);
    t->verge = Mix(GC(84,130,62), GC(60,40,38), k);
    t->st1 = Mix(GC(190,178,150), GC(96,84,80), k); t->st2 = Mix(GC(210,198,170), GC(120,98,92), k); t->st3 = Mix(GC(160,148,126), GC(70,58,56), k);
    t->gap = Mix(GC(84,76,60), GC(20,14,14), k);
    t->roof1 = Mix(GC(176,98,70), GC(60,30,28), k); t->roof2 = Mix(GC(150,80,56), GC(44,22,20), k);
    t->wall = Mix(GC(206,194,166), GC(104,88,84), k); t->trim = Mix(GC(240,230,200), GC(255,120,60), k);
    t->water = Mix(GC(70,140,190), GC(170,30,20), k); t->shore = Mix(GC(190,180,150), GC(70,40,36), k);
    t->trunk = Mix(GC(96,70,44), GC(46,30,28), k); t->leaf1 = Mix(GC(56,128,50), GC(100,40,30), k); t->leaf2 = Mix(GC(84,156,62), GC(130,60,40), k);
    t->glowc = Mix(GC(255,236,170), GC(255,60,30), k);
    t->tree = k < 0.4 ? TREE_LEAFY : k < 0.7 ? TREE_DEAD : TREE_EMBER; t->pond = k < 0.5 ? POND_WATER : POND_BLOOD;
    t->houses = 0.55; t->trees = 0.45; t->ponds = 0.12; t->decor = 0.7; t->arches = 0.8; t->glow = 0.1 + 0.6 * k;
    t->wallEdge = 0.55; t->hedgeEdge = 0.15 * (1 - k);
    t->decay = 0.45 + 0.55 * k;
}

/* ================================================================== */
/* Kontext einer Karte (Layout + Variante)                            */
/* ================================================================== */

typedef struct {
    const MapLayout *L;
    int      style, variant;
    unsigned seed;
    Theme    th;
    double   wox, woy;            /* Weltposition der Karte (linke obere Ecke) */
} Ctx;

static void CtxInit(Ctx *c, const MapLayout *L, int layoutIdx, int variant) {
    c->L = L; c->style = L->conf.style; c->variant = variant;
    c->seed = L->conf.seed * 2654435761u + (unsigned)variant * 40503u;
    c->wox = (double)layoutIdx * MAP_GRID; c->woy = (double)variant * MAP_GRID;
    if (c->style == MAPSTYLE_TEMPLE) ThemeTemple(&c->th, variant);
    else if (c->style == MAPSTYLE_RUINS) ThemeRuins(&c->th, variant);
    else ThemeField(&c->th, variant);
}

/* ================================================================== */
/* Boden                                                              */
/* ================================================================== */

static unsigned Shade(unsigned c, double f) {
    int r = (int)(GFX_R(c) * f), g = (int)(GFX_G(c) * f), b = (int)(GFX_B(c) * f);
    return GC(r < 0 ? 0 : r > 255 ? 255 : r, g < 0 ? 0 : g > 255 ? 255 : g, b < 0 ? 0 : b > 255 ? 255 : b);
}

/* Randgestaltung neben dem Weg: 0 nichts, 1 Mauer, 2 Zaun, 3 Hecke */
static int EdgeStyle(const Ctx *c, int seg, double along) {
    if (seg < 0 || c->L->sNode[seg] < 0) return 0;
    unsigned h = GfxHash(GfxHash(seg, (int)floor(along / 700.0)), c->seed + 99);
    double r = (h & 1023) / 1023.0, w = c->th.wallEdge, f = c->th.fenceEdge, hg = c->th.hedgeEdge;
    if (r < w) return 1;
    if (r < w + f) return 2;
    if (r < w + f + hg) return 3;
    return 0;
}

static double SegAlong(const MapLayout *L, int seg, double t) {
    double len = hypot(L->sbx[seg] - L->sax[seg], L->sby[seg] - L->say[seg]);
    return t * len;
}

/* Farbe eines Bodenpixels (lokale Kartenkoordinaten) */
static unsigned GroundPixel(const Ctx *c, double lx, double ly, double v, int seg, double t) {
    const Theme *th = &c->th;
    double dec = th->decay;
    int plaza = seg >= 0 && c->L->sNode[seg] < 0;
    if (c->style == MAPSTYLE_TEMPLE) {
        if (v < 0) {
            int ix = (int)floor(lx / 100.0), iy = (int)floor(ly / 100.0);
            unsigned col = ((ix + iy) & 1) ? th->st1 : th->st2;
            double n = Fbm(lx / 90.0, ly / 90.0, c->seed + 5);
            col = Shade(col, 0.92 + n * 0.14);
            double vein = fabs(sin((lx * 0.7 + ly) * 0.018 + n * 9.0));
            if (vein < 0.07) col = Mix(col, th->st3, 0.55);
            double gx = fmod(lx, 100.0), gy = fmod(ly, 100.0); if (gx < 0) gx += 100; if (gy < 0) gy += 100;
            if (gx < 2.2 || gy < 2.2) col = Mix(col, th->gap, 0.7);
            if (v > -36 && v < -26) col = Mix(col, th->trim, 0.85);
            if (plaza) {
                double rr = v + c->L->sr[seg];
                double ringA = fabs(rr - c->L->sr[seg] * 0.72), ringB = fabs(rr - c->L->sr[seg] * 0.40);
                double ang = atan2(ly - c->L->say[seg], lx - c->L->sax[seg]);
                double spoke = fabs(sin(ang * 6.0)) * rr;
                int on = ringA < 5 || ringB < 4 || (rr < c->L->sr[seg] * 0.72 && rr > c->L->sr[seg] * 0.40 && spoke < 3.5) || rr < 22;
                if (on) col = Mix(col, th->glowc, 0.55 + 0.4 * th->glow);
            }
            double crack = fabs(VNoise(lx / 55.0, ly / 55.0, c->seed + 11) - 0.5);
            if (crack < 0.011 + 0.02 * dec * dec) col = Mix(col, th->glowc, 0.25 + 0.7 * th->glow);
            return col;
        }
        /* Mauermasse außerhalb: Steinblöcke */
        unsigned id; double f1, f2; Cells(lx, ly, 70, c->seed + 3, &id, &f1, &f2);
        unsigned col = Mix(th->roof1, th->roof2, (id & 255) / 255.0);
        col = Shade(col, 0.85 + 0.25 * Fbm(lx / 200, ly / 200, c->seed + 8));
        if (f2 - f1 < 2.5) col = Shade(col, 0.55);
        if (v < 38) col = Mix(th->wall, th->trim, v < 6 ? 0.8 : v < 14 ? 0.1 : 0.0);
        return col;
    }
    if (v < 0) {
        unsigned id; double f1, f2;
        double cell = c->style == MAPSTYLE_RUINS ? 62.0 : 30.0;
        Cells(lx, ly, cell, c->seed + 1, &id, &f1, &f2);
        double gap = f2 - f1;
        unsigned col = Mix(th->st1, th->st2, (id & 255) / 255.0);
        if ((id >> 8) % 7 == 0) col = Mix(col, th->st3, 0.55);
        col = Shade(col, 0.88 + 0.22 * (1.0 - f1 / cell) + ((id >> 16) & 15) / 200.0);
        double gw = c->style == MAPSTYLE_RUINS ? 4.5 : 2.4;
        int hole = 0;
        double dm = Fbm(lx / 120.0, ly / 120.0, c->seed + 21);
        if (dec > 0.05 && ((id >> 4) & 255) / 255.0 < dec * 0.5 * (0.4 + dm)) hole = 1;     /* fehlende Steine */
        if (gap < gw || hole) {
            unsigned earth = Mix(th->g3, th->verge, 0.5 + 0.5 * dm);
            col = hole ? Shade(earth, 0.85 + 0.2 * dm) : Mix(th->gap, earth, c->style == MAPSTYLE_RUINS ? 0.45 : 0.0);
            if (hole && ((id >> 20) & 7) == 0) col = Mix(col, th->leaf1, 0.5);              /* Gras zwischen den Steinen */
        }
        if (v > -30 && !hole) col = Shade(col, 0.82);                                       /* Randsteine */
        if (v > -30 && v < -26) col = Shade(col, 0.7);
        double crack = fabs(VNoise(lx / 45.0, ly / 45.0, c->seed + 12) - 0.5);
        if (crack < 0.008 * (0.3 + dec * 2.5)) col = Shade(col, 0.55);
        if (th->glow > 0.1 && crack < 0.004 * th->glow * 3) col = Mix(col, th->glowc, 0.8);
        if (plaza && fabs(v + c->L->sr[seg] - c->L->sr[seg] * 0.6) < 6) col = Shade(col, 0.6);
        return col;
    }
    /* außerhalb des Weges: Gelände */
    double n = Fbm(lx / 160.0, ly / 160.0, c->seed + 31), m = Fbm(lx / 70.0, ly / 70.0, c->seed + 32);
    unsigned col = Mix(th->g1, th->g2, n);
    if (m > 0.60) col = Mix(col, th->g3, (m - 0.60) * 4.0);
    col = Shade(col, 0.9 + 0.2 * VNoise(lx / 11.0, ly / 11.0, c->seed + 33));
    if (th->glow > 0.1) {                                                                   /* leuchtende Erdspalten */
        double cr = fabs(VNoise(lx / 140.0, ly / 140.0, c->seed + 34) - 0.5);
        if (cr < 0.012 * th->glow * 1.5) col = Mix(col, th->glowc, 0.85);
        else if (cr < 0.03 * th->glow) col = Mix(col, th->glowc, 0.2);
    }
    if (c->style == MAPSTYLE_RUINS && m < 0.30) {                                           /* alte Steinplatten im Gras */
        unsigned id; double f1, f2; Cells(lx, ly, 90, c->seed + 40, &id, &f1, &f2);
        if (f2 - f1 > 5 && (id & 3) == 0 && n > 0.3) col = Mix(col, th->st1, 0.7);
    }
    if (v < 70) col = Mix(col, th->verge, 0.55 * (1.0 - v / 70.0));
    int es = EdgeStyle(c, seg, SegAlong(c->L, seg < 0 ? 0 : seg, t));
    if (v < 46 && es && !plaza) {
        double along = SegAlong(c->L, seg, t);
        if (es == 1) {                                                                      /* Mauer */
            unsigned id; double f1, f2; Cells(lx, ly, 26, c->seed + 50, &id, &f1, &f2);
            unsigned wc = Shade(Mix(th->wall, th->st3, (id & 15) / 40.0), 0.92 + ((id >> 8) & 15) / 90.0);
            double h = v < 5 ? 1.1 : v > 32 ? 0.7 : 1.0;
            if (f2 - f1 < 2.2) h *= 0.6;
            unsigned gapc = (GfxHash(seg, (int)(along / 40)) & 7) < (unsigned)(dec * 3) ? col : Shade(wc, h);
            if (v < 36) col = gapc;
        } else if (es == 2) {                                                               /* Zaun */
            double pa = fmod(along, 52.0);
            if (v > 5 && v < 13 && pa < 8) col = Shade(th->trunk, 1.2);
            else if (v > 7 && v < 11) col = Shade(th->trunk, 0.95);
            else if (v > 13 && v < 18 && pa < 11) col = Shade(col, 0.6);
        } else if (es == 3) {                                                               /* Hecke */
            double hn = VNoise(lx / 14.0, ly / 14.0, c->seed + 60);
            if (v < 40 && hn > 0.18) col = Mix(th->leaf1, th->leaf2, hn);
            else if (v < 44) col = Shade(col, 0.6);
        }
    }
    return col;
}

/* ================================================================== */
/* Objekte (Gebäude, Bäume, Teiche, Deko ...)                         */
/* ================================================================== */

typedef struct { int type; double x, y, r, rot; unsigned h; } Obj;

enum { /* groß (Zelle 768) */ OB_HOUSE = 1, OB_POND, OB_GROVE, OB_GARDEN, OB_RUINHOUSE, OB_DOME, OB_PIT, OB_STATUE, OB_FOUNTAIN, OB_CRYSTALS,
       /* mittel (Zelle 256) */ OM_TREE = 20, OM_BUSH, OM_ROCK, OM_COLUMN, OM_FALLEN, OM_BRAZIER, OM_IVY, OM_STUMP,
       /* klein (Zelle 96) */ OS_FLOWER = 40, OS_PEBBLES, OS_TUFT, OS_BONES, OS_SHARD,
       /* Wegrand-Deko, blockiert (Zelle 190) */ OD_BARREL = 60, OD_CRATE, OD_CART, OD_RUBBLE, OD_PEDESTAL, OD_BRAZIER, OD_STUB, OD_STATUE };

#define BIGCELL 768
#define MEDCELL 256
#define SMALLCELL 96
#define DECORCELL 190

static unsigned H2(const Ctx *c, int layer, int i, int j) { return GfxHash(GfxHash(i + layer * 100003, j), c->seed + layer * 977u); }
static double U01(unsigned h, int k) { return (GfxHash(h, (unsigned)k * 7919u + 13u) & 1023) / 1023.0; }

static int InMap(const Ctx *c, double x, double y, double r) { return x > r && y > r && x < c->L->conf.width - r && y < c->L->conf.height - r; }

static int BigObjAt(const Ctx *c, int i, int j, Obj *o) {
    unsigned h = H2(c, 1, i, j), h2 = GfxHash(h, 77);
    const Theme *th = &c->th;
    double u = (h & 0xFFFF) / 65535.0;
    double r = 170 + 150 * ((h >> 16) & 255) / 255.0;
    double x = i * BIGCELL + r + (BIGCELL - 2 * r) * U01(h2, 0), y = j * BIGCELL + r + (BIGCELL - 2 * r) * U01(h2, 10);
    if (!InMap(c, x, y, r)) return 0;
    double pf = PathField(c->L, x, y, NULL, NULL);
    if (pf < r * 0.95 + 70) return 0;
    double tot = th->houses + th->ponds + th->gardens + th->trees * 0.8 + (c->style == MAPSTYLE_FIELD ? 0 : 0.5);
    if (u > 0.78 + 0.0 * tot) return 0;
    double pick = U01(h2, 20) * tot;
    int type = 0;
    if (c->style == MAPSTYLE_TEMPLE) type = pick < 0.35 ? OB_DOME : pick < 0.60 ? OB_PIT : pick < 0.85 ? OB_STATUE : OB_FOUNTAIN;
    else if (c->style == MAPSTYLE_RUINS) type = pick < 0.5 ? OB_RUINHOUSE : pick < 0.75 ? OB_STATUE : pick < 0.9 ? OB_FOUNTAIN : OB_GROVE;
    else if ((c->style == MAPSTYLE_FIELD && c->variant == 5)) type = pick < 0.5 ? OB_CRYSTALS : pick < 0.8 ? OB_POND : OB_GROVE;
    else {
        if ((pick -= th->houses) < 0) type = OB_HOUSE;
        else if ((pick -= th->ponds) < 0) type = OB_POND;
        else if ((pick -= th->gardens) < 0) type = OB_GARDEN;
        else type = OB_GROVE;
    }
    if (type == OB_GARDEN || type == OB_HOUSE) r = fmin(r, 280);
    o->type = type; o->x = x; o->y = y; o->r = r; o->rot = (h2 & 1) ? 0 : PI / 2; o->h = h2;
    return 1;
}

static int MedObjAt(const Ctx *c, int i, int j, Obj *o) {
    unsigned h = H2(c, 2, i, j), h2 = GfxHash(h, 55);
    const Theme *th = &c->th;
    double dens = th->trees * (c->style == MAPSTYLE_TEMPLE ? 0.0 : 1.0);
    double r = 52 + 62 * ((h >> 16) & 255) / 255.0;
    double x = i * MEDCELL + r + (MEDCELL - 2 * r) * U01(h2, 0), y = j * MEDCELL + r + (MEDCELL - 2 * r) * U01(h2, 10);
    if (!InMap(c, x, y, r)) return 0;
    double pf = PathField(c->L, x, y, NULL, NULL);
    if (pf < 18 + r * 0.25) return 0;
    double u = (h & 0xFFFF) / 65535.0;
    int type = 0;
    if (c->style == MAPSTYLE_TEMPLE) {
        if (u > 0.10) return 0;
        type = OM_BRAZIER; r = 34;
    } else if (c->style == MAPSTYLE_RUINS) {
        if (u < 0.30 * dens + 0.04) type = OM_TREE;
        else if (u < 0.45) type = OM_COLUMN, r = 40 + (h2 & 15);
        else if (u < 0.55) type = OM_FALLEN, r = 70;
        else if (u < 0.66) type = OM_IVY;
        else if (u < 0.78) type = OM_ROCK;
        else return 0;
    } else {
        if (u < 0.34 * dens) type = OM_TREE;
        else if (u < 0.34 * dens + 0.10) type = OM_BUSH;
        else if (u < 0.34 * dens + 0.16) type = OM_ROCK;
        else if (u < 0.34 * dens + 0.19) type = OM_STUMP;
        else return 0;
    }
    o->type = type; o->x = x; o->y = y; o->r = r; o->rot = U01(h2, 20) * 6.283; o->h = h2;
    Obj big;
    int bi = (int)floor(x / BIGCELL), bj = (int)floor(y / BIGCELL);
    if (BigObjAt(c, bi, bj, &big) && hypot(big.x - x, big.y - y) < big.r + r * 0.7) return 0;
    return 1;
}

static int SmallObjAt(const Ctx *c, int i, int j, Obj *o) {
    unsigned h = H2(c, 3, i, j), h2 = GfxHash(h, 33);
    double r = 10 + 12 * ((h >> 16) & 255) / 255.0;
    double x = i * SMALLCELL + r + (SMALLCELL - 2 * r) * U01(h2, 0), y = j * SMALLCELL + r + (SMALLCELL - 2 * r) * U01(h2, 10);
    if (!InMap(c, x, y, r)) return 0;
    double u = (h & 0xFFFF) / 65535.0;
    int type;
    if (c->style == MAPSTYLE_TEMPLE) { if (u > 0.05) return 0; type = OS_SHARD; }
    else if (c->th.glow > 0.5 && u < 0.1) type = OS_SHARD;
    else if (u < 0.30) type = OS_TUFT;
    else if (u < 0.40) type = (c->th.decay > 0.5) ? OS_BONES : OS_FLOWER;
    else if (u < 0.52) type = OS_PEBBLES;
    else return 0;
    double pf = PathField(c->L, x, y, NULL, NULL);
    if (pf < 4) return 0;
    o->type = type; o->x = x; o->y = y; o->r = r; o->rot = U01(h2, 20) * 6.283; o->h = h2;
    Obj big;
    int bi = (int)floor(x / BIGCELL), bj = (int)floor(y / BIGCELL);
    if (BigObjAt(c, bi, bj, &big) && hypot(big.x - x, big.y - y) < big.r + r) return 0;
    return 1;
}

/* Deko am Wegrand (innerhalb der Wegbreite, blockiert): nur mit Abstand zu Knoten/Plätzen */
static int DecorObjAt(const Ctx *c, int i, int j, Obj *o) {
    unsigned h = H2(c, 4, i, j), h2 = GfxHash(h, 11);
    double dens = c->th.decor * 0.55;
    double u = (h & 0xFFFF) / 65535.0;
    if (u > dens) return 0;
    double r = 22 + 14 * ((h >> 16) & 255) / 255.0;
    double x = i * DECORCELL + r + (DECORCELL - 2 * r) * U01(h2, 0), y = j * DECORCELL + r + (DECORCELL - 2 * r) * U01(h2, 10);
    if (!InMap(c, x, y, r)) return 0;
    int seg; double t;
    double v = PathField(c->L, x, y, &seg, &t);
    if (seg < 0 || c->L->sNode[seg] < 0) return 0;                 /* nicht auf Plätzen */
    if (v > -r - 28 || v < -r - 62) return 0;                      /* nur ganz am Rand */
    double len = hypot(c->L->sbx[seg] - c->L->sax[seg], c->L->sby[seg] - c->L->say[seg]);
    if (t * len < 520 || (1 - t) * len < 520) return 0;            /* nicht an Kreuzungen/Ecken */
    unsigned k = (h2 >> 20) & 15; int type;
    if (c->style == MAPSTYLE_TEMPLE) type = k < 9 ? OD_PEDESTAL : k < 13 ? OD_BRAZIER : OD_STATUE;
    else if (c->style == MAPSTYLE_RUINS) type = k < 6 ? OD_STUB : k < 11 ? OD_RUBBLE : k < 13 ? OD_STATUE : OD_CRATE;
    else type = k < 5 ? OD_BARREL : k < 8 ? OD_CRATE : k < 11 ? OD_CART : OD_RUBBLE;
    if (type == OD_CART) r = 44;
    o->type = type; o->x = x; o->y = y; o->r = r; o->rot = U01(h2, 20) * 6.283; o->h = h2;
    return 1;
}

/* ================================================================== */
/* Zeichnen der Objekte                                               */
/* ================================================================== */


/* gedrehte Ellipse mit Farbverlauf (Mitte c -> Rand c2) */
static void RotEll(Gfx *g, double cx, double cy, double rx, double ry, double rot, unsigned c, unsigned c2) {
    double R = fmax(rx, ry) + 2, ca = cos(rot), sa = sin(rot), rm = fmin(rx, ry);
    int x0 = (int)floor(cx - R - g->ox), x1 = (int)ceil(cx + R - g->ox), y0 = (int)floor(cy - R - g->oy), y1 = (int)ceil(cy + R - g->oy);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= g->w) x1 = g->w - 1;
    if (y1 >= g->h) y1 = g->h - 1;
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
        double dx = x + 0.5 + g->ox - cx, dy = y + 0.5 + g->oy - cy;
        double u = (dx * ca + dy * sa) / rx, w = (-dx * sa + dy * ca) / ry;
        double q = sqrt(u * u + w * w), cv = 0.5 - (q - 1.0) * rm;
        if (cv <= 0) continue;
        GfxBlend(g, x, y, GfxMix(c, c2, q), cv > 1 ? 1 : cv);
    }
}

typedef struct { Gfx *G, *O; const Ctx *c; int overlayUsed; } Pen;

static void Shadow(Gfx *G, double x, double y, double rx, double ry, double a) { GfxEllipse(G, x + rx * 0.28, y + ry * 0.34, rx, ry, GC(0, 0, 0), a); }

static void DrawTree(Pen *p, double x, double y, double r, unsigned h) {
    const Theme *th = &p->c->th;
    Gfx *G = p->G, *O = p->O;
    double rot = U01(h, 4) * 6.283;
    Shadow(G, x, y, r * 0.95, r * 0.85, 0.30);
    GfxCircle(G, x, y, r * 0.16, th->trunk, 1);
    int type = th->tree;
    unsigned l1 = th->leaf1, l2 = th->leaf2;
    if (type == TREE_DEAD || type == TREE_EMBER) {
        for (int i = 0; i < 6; i++) {                       /* kahle Äste (Boden), kleine Krone im Overlay */
            double a = rot + i * 1.047 + U01(h, 8 + i) * 0.5, l = r * (0.7 + 0.3 * U01(h, 14 + i));
            GfxCapsule(O, x, y, x + cos(a) * l, y + sin(a) * l, r * 0.07, r * 0.025, Shade(th->trunk, 0.9 + 0.2 * U01(h, i)), 1);
            double a2 = a + 0.5; GfxCapsule(O, x + cos(a) * l * 0.5, y + sin(a) * l * 0.5, x + cos(a2) * l * 0.85, y + sin(a2) * l * 0.85, r * 0.04, r * 0.015, th->trunk, 1);
        }
        if (type == TREE_EMBER) GfxCircle(O, x, y, r * 0.18, th->glowc, 0.6);
        p->overlayUsed = 1;
        return;
    }
    if (type == TREE_CRYSTAL) {
        for (int i = 0; i < 6; i++) {
            double a = rot + i * 1.047, l = r * 0.9;
            double pt[8] = { x + cos(a - 0.22) * r * 0.2, y + sin(a - 0.22) * r * 0.2, x + cos(a) * l, y + sin(a) * l, x + cos(a + 0.22) * r * 0.2, y + sin(a + 0.22) * r * 0.2, x, y };
            GfxPoly(O, pt, 4, i & 1 ? l1 : l2, 0.95);
            GfxLine(O, x, y, x + cos(a) * l * 0.9, y + sin(a) * l * 0.9, 2, Shade(l1, 1.3));
        }
        GfxCircle(O, x, y, r * 0.14, GC(255, 255, 255), 0.7);
        p->overlayUsed = 1;
        return;
    }
    if (type == TREE_VOID) { l1 = Shade(l1, 0.8); }
    int n = type == TREE_CONIFER ? 5 : 7;
    if (type == TREE_CONIFER || type == TREE_SNOW) {        /* Nadelbaum: konzentrische Sterne */
        for (int ring = 3; ring >= 0; ring--) {
            double rr = r * (0.35 + 0.22 * ring);
            for (int i = 0; i < 9; i++) {
                double a = rot + i * 0.698 + ring * 0.3;
                GfxCapsule(O, x, y, x + cos(a) * rr, y + sin(a) * rr, rr * 0.20, rr * 0.05, Mix(l1, l2, ring / 4.0 + U01(h, i) * 0.15), 1);
            }
        }
        if (type == TREE_SNOW) for (int i = 0; i < 7; i++) GfxCircle(O, x + (U01(h, i) - 0.5) * r * 1.0, y + (U01(h, i + 9) - 0.5) * r * 1.0, r * 0.16, GC(250, 252, 255), 0.85);
        GfxCircle(O, x, y, r * 0.06, th->trunk, 1);
        p->overlayUsed = 1;
        return;
    }
    for (int i = 0; i < n; i++) {                            /* Laubbaum: Blätterklumpen */
        double a = rot + i * 6.283 / n, d = r * 0.42;
        GfxCircle(O, x + cos(a) * d, y + sin(a) * d, r * 0.45, Shade(l1, 0.78 + 0.18 * U01(h, i)), 1);
    }
    for (int i = 0; i < n; i++) {
        double a = rot + 0.4 + i * 6.283 / n, d = r * 0.26;
        GfxCircle(O, x + cos(a) * d - r * 0.04, y + sin(a) * d - r * 0.05, r * 0.34, Mix(l1, l2, 0.3 + 0.5 * U01(h, i + 8)), 1);
    }
    GfxCircle(O, x - r * 0.1, y - r * 0.12, r * 0.22, Shade(l2, 1.12), 0.9);
    for (int i = 0; i < 5; i++) GfxCircle(O, x + (U01(h, 20 + i) - 0.5) * r * 1.1, y + (U01(h, 25 + i) - 0.5) * r * 1.1, r * 0.05, Shade(l2, 1.25), 0.8);
    p->overlayUsed = 1;
}

static void DrawBush(Pen *p, double x, double y, double r, unsigned h) {
    const Theme *th = &p->c->th;
    Shadow(p->G, x, y, r * 0.6, r * 0.5, 0.28);
    for (int i = 0; i < 5; i++) GfxCircle(p->G, x + (U01(h, i) - 0.5) * r * 0.7, y + (U01(h, i + 6) - 0.5) * r * 0.7, r * (0.28 + 0.1 * U01(h, i + 12)), Mix(th->leaf1, th->leaf2, U01(h, i + 3)), 1);
    if (th->decay < 0.3 && U01(h, 2) > 0.5) for (int i = 0; i < 4; i++) GfxCircle(p->G, x + (U01(h, 20 + i) - 0.5) * r * 0.9, y + (U01(h, 24 + i) - 0.5) * r * 0.9, r * 0.07, GC(230, 80 + (int)(U01(h, i) * 100), 120), 1);
}

static void DrawRock(Pen *p, double x, double y, double r, unsigned h, unsigned c) {
    Shadow(p->G, x, y, r * 0.6, r * 0.5, 0.3);
    double pt[24]; int n = 9;
    for (int i = 0; i < n; i++) { double a = i * 6.283 / n + U01(h, 3), d = r * (0.45 + 0.2 * U01(h, 6 + i)); pt[i * 2] = x + cos(a) * d; pt[i * 2 + 1] = y + sin(a) * d; }
    GfxPoly(p->G, pt, n, Shade(c, 0.8), 1);
    for (int i = 0; i < n; i++) { pt[i * 2] = x + (pt[i * 2] - x) * 0.72 - r * 0.05; pt[i * 2 + 1] = y + (pt[i * 2 + 1] - y) * 0.72 - r * 0.06; }
    GfxPoly(p->G, pt, n, Shade(c, 1.1), 1);
    for (int i = 0; i < n; i++) { pt[i * 2] = x + (pt[i * 2] - x) * 0.5 - r * 0.04; pt[i * 2 + 1] = y + (pt[i * 2 + 1] - y) * 0.5 - r * 0.04; }
    GfxPoly(p->G, pt, n, Shade(c, 1.22), 1);
}

static void DrawPond(Pen *p, const Obj *o) {
    const Theme *th = &p->c->th; Gfx *G = p->G;
    double rx = o->r * 0.82, ry = o->r * (0.5 + 0.2 * U01(o->h, 3)), rot = U01(o->h, 6) * 3.14;
    double ca = cos(rot), sa = sin(rot);
    unsigned sh = th->shore, w = th->water;
    if (th->pond == POND_LAVA) sh = GC(40, 28, 26);
    if (th->pond == POND_ICE) sh = GC(210, 228, 244);
    /* unregelmäßiger Rand durch mehrere versetzte Ellipsen */
    for (int i = 0; i < 4; i++) {
        double a = i * 1.57 + U01(o->h, 9) * 6, d = o->r * 0.10;
        RotEll(G, o->x + cos(a) * d, o->y + sin(a) * d, rx * 1.12, ry * 1.12, rot, sh, sh);
    }
    for (int i = 0; i < 3; i++) {
        double a = i * 2.1 + U01(o->h, 13) * 6, d = o->r * 0.06;
        RotEll(G, o->x + cos(a) * d, o->y + sin(a) * d, rx, ry, rot, w, w);
    }
    RotEll(G, o->x, o->y, rx * 0.74, ry * 0.7, rot, Shade(w, 0.86), Shade(w, 0.8));
    RotEll(G, o->x + 0.1 * rx, o->y - 0.1 * ry, rx * 0.4, ry * 0.36, rot, Shade(w, 1.08), Shade(w, 1.0));
    if (th->pond == POND_LAVA || th->pond == POND_BLOOD || th->pond == POND_VOID) {
        for (int i = 0; i < 6; i++) GfxCircle(G, o->x + (U01(o->h, 20 + i) - 0.5) * rx * 1.2, o->y + (U01(o->h, 26 + i) - 0.5) * ry * 1.2, 6 + 6 * U01(o->h, i), th->glowc, 0.5);
    } else if (th->pond == POND_ICE) {
        for (int i = 0; i < 4; i++) GfxLine(G, o->x - rx * 0.6 + (U01(o->h, i)) * rx * 0.6, o->y - ry * 0.5, o->x + (U01(o->h, 5 + i) - 0.5) * rx, o->y + ry * 0.5, 2, GC(255, 255, 255));
    } else {                                                  /* Seerosen / Schilf */
        for (int i = 0; i < 4; i++) {
            double lx = o->x + (U01(o->h, 20 + i) - 0.5) * rx * 1.0, ly = o->y + (U01(o->h, 26 + i) - 0.5) * ry * 1.0;
            GfxCircle(G, lx, ly, 14, th->leaf1, 0.95);
            if (i == 1) GfxCircle(G, lx, ly, 4, GC(255, 220, 240), 1);
        }
        for (int i = 0; i < 6; i++) {
            double a = i * 1.1 + 0.5, bx = o->x + cos(a) * rx * 1.05, by = o->y + sin(a) * ry * 1.05;
            double ex = bx * 1, ey = by;
            (void)ex; (void)ey; (void)ca; (void)sa;
            GfxLine(G, bx, by, bx + 4, by - 30, 4, Shade(th->leaf1, 0.9));
            GfxCircle(G, bx + 4, by - 30, 5, th->trunk, 1);
        }
    }
}

static void DrawHouse(Pen *p, const Obj *o, int ruin) {
    const Theme *th = &p->c->th; Gfx *G = p->G;
    int ew = o->rot == 0;
    double hx = o->r * (ew ? 0.85 : 0.55) * (0.8 + 0.2 * U01(o->h, 3)), hy = o->r * (ew ? 0.55 : 0.85) * (0.8 + 0.2 * U01(o->h, 5));
    double x = o->x, y = o->y;
    double dec = th->decay;
    if (!ruin) {
        Shadow(G, x, y, hx * 1.05, hy * 1.05, 0.34);
        GfxRRect(G, x - hx - 8, y - hy - 8, x + hx + 8, y + hy + 8, 6, Shade(th->wall, 0.9), 1);
        unsigned c1 = Shade(th->roof1, 0.9 + 0.2 * U01(o->h, 7)), c2 = Shade(th->roof2, 0.9 + 0.2 * U01(o->h, 8));
        if (ew) {
            GfxRRect(G, x - hx, y - hy, x + hx, y, 4, c1, 1); GfxRRect(G, x - hx, y, x + hx, y + hy, 4, c2, 1);
            for (double ly = y - hy + 18; ly < y + hy; ly += 18) GfxLine(G, x - hx + 3, ly, x + hx - 3, ly, 2, Shade(ly < y ? c1 : c2, 0.8));
            GfxLine(G, x - hx, y, x + hx, y, 7, Shade(th->roof1, 1.2));
        } else {
            GfxRRect(G, x - hx, y - hy, x, y + hy, 4, c1, 1); GfxRRect(G, x, y - hy, x + hx, y + hy, 4, c2, 1);
            for (double lx = x - hx + 18; lx < x + hx; lx += 18) GfxLine(G, lx, y - hy + 3, lx, y + hy - 3, 2, Shade(lx < x ? c1 : c2, 0.8));
            GfxLine(G, x, y - hy, x, y + hy, 7, Shade(th->roof1, 1.2));
        }
        GfxRRect(G, x + hx * 0.4, y - hy * 0.7, x + hx * 0.4 + 30, y - hy * 0.7 + 30, 3, Shade(th->wall, 0.7), 1);        /* Schornstein */
        GfxRRect(G, x + hx * 0.4 + 6, y - hy * 0.7 + 6, x + hx * 0.4 + 24, y - hy * 0.7 + 24, 2, GC(30, 26, 26), 1);
        for (int i = 0; i < 1 + (int)(dec * 6); i++) {                                                                      /* Löcher im Dach */
            double hx2 = x + (U01(o->h, 10 + i) - 0.5) * hx * 1.5, hy2 = y + (U01(o->h, 16 + i) - 0.5) * hy * 1.5;
            if (dec > 0.15 + 0.1 * i) { GfxEllipse(G, hx2, hy2, 22 + 12 * dec, 16 + 10 * dec, GC(22, 16, 16), 1); GfxRing(G, hx2, hy2, 22 + 12 * dec, 16 + 10 * dec, 3, th->trunk, 1); }
        }
        if (th->glow > 0.3 && U01(o->h, 2) > 0.5) GfxCircle(G, x - hx * 0.5, y + hy * 0.4, 14, th->glowc, 0.8);
        return;
    }
    /* Ruine eines römischen Hauses: Mauerreste um einen Hof */
    GfxRRect(G, x - hx, y - hy, x + hx, y + hy, 2, Mix(th->st1, th->g3, 0.5), 1);
    int cols = (int)(hx / 40), rows = (int)(hy / 40);
    for (int j = -rows; j < rows; j++) for (int i = -cols; i < cols; i++) {
        unsigned hh = GfxHash(o->h, (unsigned)((i + 40) * 100 + j + 40));
        if (hh & 1) GfxRRect(G, x + i * 40 + 2, y + j * 40 + 2, x + i * 40 + 38, y + j * 40 + 38, 1, Shade(th->st2, 0.85 + 0.2 * U01(hh, 3)), 1);
    }
    double wt = 22;
    for (int side = 0; side < 4; side++) {
        double len = (side < 2 ? hx : hy) * 2, n = len / 38;
        for (int k = 0; k < (int)n; k++) {
            unsigned hh = GfxHash(o->h, (unsigned)(side * 100 + k));
            if (U01(hh, 3) < dec * 0.55 + 0.1) continue;               /* Lücke */
            double t = (k + 0.5) / n;
            double bx, by, bh = 20 + 8 * U01(hh, 7), bw = 19;
            if (side == 0) { bx = x - hx + t * len; by = y - hy; } else if (side == 1) { bx = x - hx + t * len; by = y + hy; }
            else if (side == 2) { bx = x - hx; by = y - hy + t * len; } else { bx = x + hx; by = y - hy + t * len; }
            double hxx = side < 2 ? bw : wt * 0.5, hyy = side < 2 ? wt * 0.5 : bw;
            (void)bh;
            GfxBox(G, bx + 4, by + 5, hxx, hyy, 0, GC(0, 0, 0), 0.3);
            GfxBox(G, bx, by, hxx, hyy, 0, Shade(th->wall, 0.85 + 0.25 * U01(hh, 9)), 1);
            GfxBox(G, bx - 2, by - 2, hxx * 0.7, hyy * 0.7, 0, Shade(th->wall, 1.12), 0.8);
        }
    }
    for (int i = 0; i < 4; i++) DrawRock(p, x + (U01(o->h, 20 + i) - 0.5) * hx * 1.6, y + (U01(o->h, 24 + i) - 0.5) * hy * 1.6, 26 + 12 * U01(o->h, i), o->h + i, th->st3);
    if (th->glow > 0.3) GfxCircle(G, x, y, 12, th->glowc, 0.7);
}

static void DrawGarden(Pen *p, const Obj *o) {
    const Theme *th = &p->c->th; Gfx *G = p->G;
    double hx = o->r * 0.8, hy = o->r * 0.6, x = o->x, y = o->y;
    GfxRRect(G, x - hx - 14, y - hy - 14, x + hx + 14, y + hy + 14, 6, Shade(th->g1, 0.82), 1);
    GfxRRect(G, x - hx, y - hy, x + hx, y + hy, 4, Shade(th->g3, 0.9), 1);
    int rows = (int)(hy / 24);
    for (int j = 0; j < rows; j++) {
        double ry = y - hy + 10 + j * (2 * hy - 20) / rows;
        GfxRRect(G, x - hx + 10, ry, x + hx - 10, ry + 16, 7, Shade(th->g3, 0.7), 1);
        int crop = (int)(GfxHash(o->h, j) & 3);
        for (double cx = x - hx + 20; cx < x + hx - 14; cx += 22) {
            unsigned cc = crop == 0 ? th->leaf1 : crop == 1 ? th->leaf2 : crop == 2 ? GC(210, 90, 60) : GC(230, 210, 80);
            if (U01(GfxHash(o->h, (unsigned)(cx * 3 + j)), 2) < th->decay * 0.8) continue;
            GfxCircle(G, cx, ry + 8, 8, cc, 1);
            GfxCircle(G, cx - 2, ry + 6, 4, Shade(cc, 1.2), 1);
        }
    }
    for (double fx = x - hx - 14; fx <= x + hx + 14; fx += 40) {                      /* Zaun */
        GfxCircle(G, fx, y - hy - 14, 4, th->trunk, 1); GfxCircle(G, fx, y + hy + 14, 4, th->trunk, 1);
    }
    GfxLine(G, x - hx - 14, y - hy - 14, x + hx + 14, y - hy - 14, 3, Shade(th->trunk, 1.1));
    GfxLine(G, x - hx - 14, y + hy + 14, x + hx + 14, y + hy + 14, 3, Shade(th->trunk, 1.1));
    GfxLine(G, x - hx - 14, y - hy - 14, x - hx - 14, y + hy + 14, 3, Shade(th->trunk, 1.1));
    GfxLine(G, x + hx + 14, y - hy - 14, x + hx + 14, y + hy + 14, 3, Shade(th->trunk, 1.1));
}

static void DrawStatue(Pen *p, double x, double y, double r, unsigned h, int big) {
    const Theme *th = &p->c->th; Gfx *G = p->G;
    unsigned st = Mix(th->st2, th->st3, U01(h, 3));
    Shadow(G, x, y, r * 0.6, r * 0.6, 0.3);
    GfxRRect(G, x - r * 0.5, y - r * 0.5, x + r * 0.5, y + r * 0.5, 4, Shade(st, 0.78), 1);
    GfxRRect(G, x - r * 0.42, y - r * 0.42, x + r * 0.42, y + r * 0.42, 3, Shade(st, 1.0), 1);
    GfxRRect(G, x - r * 0.34, y - r * 0.34, x + r * 0.34, y + r * 0.34, 3, Shade(st, 1.08), 1);
    double a = U01(h, 8) * 6.283;
    RotEll(G, x, y, r * 0.30, r * 0.17, a, Shade(st, 1.2), Shade(st, 0.9));                       /* Schultern */
    GfxCapsule(G, x, y, x + cos(a + 1.2) * r * 0.30, y + sin(a + 1.2) * r * 0.30, r * 0.05, r * 0.04, Shade(st, 1.0), 1);   /* erhobener Arm */
    GfxCircle(G, x, y, r * 0.12, Shade(st, 1.25), 1);                                                  /* Kopf */
    if (th->decay > 0.3) {                                                                             /* Efeu, Bruchstellen */
        for (int i = 0; i < 6; i++) GfxCircle(G, x + (U01(h, 20 + i) - 0.5) * r * 0.9, y + (U01(h, 26 + i) - 0.5) * r * 0.9, r * 0.07, th->decay < 0.7 ? th->leaf1 : GC(60, 20, 20), 0.9);
    }
    if (th->glow > 0.3 && big) GfxCircle(G, x, y, r * 0.05, th->glowc, 1);
}

static void DrawColumn(Pen *p, double x, double y, double r, unsigned h, int stub) {
    const Theme *th = &p->c->th; Gfx *G = p->G;
    unsigned st = Mix(th->st2, th->wall, 0.4);
    Shadow(G, x, y, r * 1.0, r * 1.0, 0.32);
    GfxCircle(G, x, y, r, Shade(st, 0.78), 1);
    GfxCircle(G, x - r * 0.05, y - r * 0.05, r * 0.82, Shade(st, 1.0), 1);
    for (int i = 0; i < 12; i++) { double a = i * 0.5236; GfxLine(G, x + cos(a) * r * 0.3, y + sin(a) * r * 0.3, x + cos(a) * r * 0.78, y + sin(a) * r * 0.78, 2, Shade(st, 0.82)); }
    GfxCircle(G, x - r * 0.08, y - r * 0.08, r * 0.35, Shade(st, 1.15), 1);
    if (stub) { double pt[10]; for (int i = 0; i < 5; i++) { double a = i * 1.2 + U01(h, 3) * 6; pt[i * 2] = x + cos(a) * r * 0.8; pt[i * 2 + 1] = y + sin(a) * r * 0.8; } GfxPoly(G, pt, 5, Shade(st, 1.2), 0.85); }
}

static void DrawFallen(Pen *p, double x, double y, double r, unsigned h) {
    const Theme *th = &p->c->th; Gfx *G = p->G;
    double a = U01(h, 4) * 3.14, dx = cos(a) * r, dy = sin(a) * r;
    unsigned st = Mix(th->st2, th->wall, 0.4);
    GfxCapsule(G, x - dx + 6, y - dy + 8, x + dx + 6, y + dy + 8, 22, 22, GC(0, 0, 0), 0.3);
    for (int i = 0; i < 3; i++) {
        double t0 = -1 + i * 0.7 + (i ? 0.05 : 0), t1 = t0 + 0.62;
        GfxCapsule(G, x + dx * t0, y + dy * t0, x + dx * t1, y + dy * t1, 20, 20, Shade(st, 0.8 + 0.1 * i), 1);
        GfxCapsule(G, x + dx * t0 - 3, y + dy * t0 - 3, x + dx * t1 - 3, y + dy * t1 - 3, 11, 11, Shade(st, 1.08), 1);
    }
}

static void DrawBrazier(Pen *p, double x, double y, double r, unsigned h) {
    const Theme *th = &p->c->th; Gfx *G = p->G;
    Shadow(G, x, y, r, r, 0.3);
    GfxCircle(G, x, y, r * 1.5, th->glowc, 0.10);
    GfxCircle(G, x, y, r, Shade(th->wall, 0.6), 1);
    GfxCircle(G, x, y, r * 0.78, GC(34, 28, 28), 1);
    GfxCircle(G, x, y, r * 0.62, Mix(th->glowc, GC(255, 120, 30), 0.5), 1);
    GfxCircle(G, x - 1, y - 2, r * 0.38, Mix(th->glowc, GC(255, 255, 220), 0.6), 1);
    for (int i = 0; i < 3; i++) GfxCircle(p->O, x + (U01(h, i) - 0.5) * r * 0.8, y + (U01(h, i + 3) - 0.5) * r * 0.8, 3, th->glowc, 0.7);
    p->overlayUsed = 1;
}

static void DrawPedestal(Pen *p, double x, double y, double r, unsigned h) {
    const Theme *th = &p->c->th; Gfx *G = p->G;
    unsigned st = Mix(th->st2, th->st1, 0.5);
    Shadow(G, x, y, r * 0.9, r * 0.9, 0.3);
    GfxRRect(G, x - r * 0.9, y - r * 0.9, x + r * 0.9, y + r * 0.9, 4, Shade(st, 0.8), 1);
    GfxRRect(G, x - r * 0.75, y - r * 0.75, x + r * 0.75, y + r * 0.75, 3, Shade(st, 1.05), 1);
    GfxRRect(G, x - r * 0.62, y - r * 0.62, x + r * 0.62, y + r * 0.62, 2, Shade(th->trim, 0.9), 1);
    GfxRRect(G, x - r * 0.56, y - r * 0.56, x + r * 0.56, y + r * 0.56, 2, Shade(st, 1.1), 1);
    int kind = (int)((h >> 3) % 4);
    if (kind == 0) {                                                       /* Runentafel */
        GfxRRect(G, x - r * 0.4, y - r * 0.46, x + r * 0.4, y + r * 0.46, 3, Shade(th->wall, 0.7), 1);
        for (int i = 0; i < 4; i++) {
            double ry = y - r * 0.32 + i * r * 0.21;
            GfxLine(G, x - r * 0.24, ry, x + r * 0.24, ry, 2.4, th->glowc);
            GfxLine(G, x - r * 0.1 + (i & 1) * r * 0.15, ry - r * 0.07, x - r * 0.1 + (i & 1) * r * 0.15, ry + r * 0.07, 2, th->glowc);
        }
    } else if (kind == 1) {                                                /* Kristallkugel */
        GfxCircle(G, x, y, r * 0.42, th->glowc, 0.25);
        GfxCircle(G, x, y, r * 0.32, Shade(th->glowc, 0.7), 1);
        GfxCircle(G, x - r * 0.07, y - r * 0.08, r * 0.2, th->glowc, 1);
        GfxCircle(G, x - r * 0.1, y - r * 0.12, r * 0.07, GC(255, 255, 255), 0.9);
    } else if (kind == 2) {                                                /* Schale / Kelch */
        GfxCircle(G, x, y, r * 0.38, th->trim, 1); GfxCircle(G, x, y, r * 0.28, Shade(th->trim, 0.55), 1);
        GfxCircle(G, x, y, r * 0.17, th->glowc, 0.9);
    } else {                                                               /* aufgeschlagenes Buch */
        GfxRRect(G, x - r * 0.42, y - r * 0.3, x, y + r * 0.3, 2, GC(236, 226, 196), 1);
        GfxRRect(G, x, y - r * 0.3, x + r * 0.42, y + r * 0.3, 2, GC(226, 214, 180), 1);
        GfxLine(G, x, y - r * 0.32, x, y + r * 0.32, 3, Shade(th->trim, 0.7));
        for (int i = 0; i < 4; i++) { GfxLine(G, x - r * 0.34, y - r * 0.2 + i * r * 0.14, x - r * 0.08, y - r * 0.2 + i * r * 0.14, 1.5, th->glowc); GfxLine(G, x + r * 0.08, y - r * 0.2 + i * r * 0.14, x + r * 0.34, y - r * 0.2 + i * r * 0.14, 1.5, th->glowc); }
    }
    GfxCircle(G, x, y, r * 1.3, th->glowc, 0.07 + 0.08 * th->glow);
}

static void DrawBarrel(Pen *p, double x, double y, double r, unsigned h) {
    const Theme *th = &p->c->th; Gfx *G = p->G;
    Shadow(G, x, y, r, r, 0.3);
    unsigned wd = Shade(th->trunk, 1.1 + 0.2 * U01(h, 3));
    GfxCircle(G, x, y, r, Shade(wd, 0.6), 1);
    GfxCircle(G, x, y, r * 0.88, wd, 1);
    for (int i = -2; i <= 2; i++) GfxLine(G, x + i * r * 0.32, y - r * 0.8 * cos(i * 0.4), x + i * r * 0.32, y + r * 0.8 * cos(i * 0.4), 1.5, Shade(wd, 0.7));
    GfxRing(G, x, y, r * 0.82, r * 0.82, 2.5, GC(70, 66, 64), 1);
    GfxRing(G, x, y, r * 0.5, r * 0.5, 2, GC(70, 66, 64), 0.9);
}

static void DrawCrate(Pen *p, double x, double y, double r, unsigned h) {
    const Theme *th = &p->c->th; Gfx *G = p->G;
    double a = (U01(h, 5) - 0.5) * 0.9;
    unsigned wd = Shade(th->trunk, 1.15 + 0.2 * U01(h, 3));
    GfxBox(G, x + 5, y + 7, r * 0.9, r * 0.9, a, GC(0, 0, 0), 0.3);
    GfxBox(G, x, y, r * 0.9, r * 0.9, a, Shade(wd, 0.65), 1);
    GfxBox(G, x, y, r * 0.78, r * 0.78, a, wd, 1);
    GfxBox(G, x, y, r * 0.78, r * 0.08, a + 0.785, Shade(wd, 0.72), 1);
    GfxBox(G, x, y, r * 0.78, r * 0.08, a - 0.785, Shade(wd, 0.72), 1);
}

static void DrawCart(Pen *p, double x, double y, double r, unsigned h) {
    const Theme *th = &p->c->th; Gfx *G = p->G;
    double a = U01(h, 5) * 6.283, ca = cos(a), sa = sin(a);
    unsigned wd = Shade(th->trunk, 1.2);
    GfxBox(G, x + 6, y + 8, r * 0.9, r * 0.55, a, GC(0, 0, 0), 0.3);
    GfxLine(G, x + ca * r * 0.8, y + sa * r * 0.8, x + ca * r * 1.9, y + sa * r * 1.9, 6, Shade(wd, 0.8));           /* Deichsel */
    GfxBox(G, x, y, r * 0.95, r * 0.6, a, Shade(wd, 0.7), 1);
    GfxBox(G, x, y, r * 0.84, r * 0.48, a, wd, 1);
    for (int i = -2; i <= 2; i++) GfxBox(G, x + ca * i * r * 0.32, y + sa * i * r * 0.32, 1.5, r * 0.46, a, Shade(wd, 0.7), 1);
    for (int s = -1; s <= 1; s += 2) GfxBox(G, x - sa * s * r * 0.72, y + ca * s * r * 0.72, r * 0.32, 5, a, GC(60, 54, 50), 1);   /* Räder */
    unsigned cargo = (h >> 8) % 3 == 0 ? th->leaf2 : (h >> 8) % 3 == 1 ? GC(214, 190, 100) : th->st1;
    for (int i = 0; i < 5; i++) GfxCircle(G, x + (U01(h, 10 + i) - 0.5) * r * 1.0, y + (U01(h, 16 + i) - 0.5) * r * 0.6, 12, Shade(cargo, 0.85 + 0.3 * U01(h, i)), 1);
}

static void DrawRubble(Pen *p, double x, double y, double r, unsigned h) {
    const Theme *th = &p->c->th;
    for (int i = 0; i < 7; i++) DrawRock(p, x + (U01(h, i) - 0.5) * r * 1.2, y + (U01(h, i + 8) - 0.5) * r * 1.2, r * (0.35 + 0.35 * U01(h, i + 16)), h + i * 7, i & 1 ? th->st1 : th->st3);
    if (th->decay > 0.5) GfxCircle(p->G, x, y, r * 0.2, th->glowc, 0.3 * th->glow);
}

static void DrawDome(Pen *p, const Obj *o) {
    const Theme *th = &p->c->th; Gfx *G = p->G;
    double r = o->r * 0.85, x = o->x, y = o->y;
    Shadow(G, x, y, r, r, 0.35);
    GfxCircle(G, x, y, r, Shade(th->wall, 0.7), 1);
    GfxCircle(G, x, y, r * 0.94, th->trim, 1);
    GfxCircle(G, x, y, r * 0.90, Shade(th->roof1, 1.1), 1);
    for (int i = 0; i < 16; i++) {                                         /* Kuppelsegmente */
        double a = i * 0.3927;
        double pt[8] = { x, y, x + cos(a) * r * 0.9, y + sin(a) * r * 0.9, x + cos(a + 0.3927) * r * 0.9, y + sin(a + 0.3927) * r * 0.9, x, y };
        GfxPoly(G, pt, 3, Shade(i & 1 ? th->roof1 : th->roof2, 0.95 + 0.15 * U01(o->h, i)), 1);
        GfxLine(G, x + cos(a) * r * 0.25, y + sin(a) * r * 0.25, x + cos(a) * r * 0.9, y + sin(a) * r * 0.9, 2, Shade(th->trim, 0.9));
    }
    GfxRing(G, x, y, r * 0.55, r * 0.55, 4, th->trim, 1);
    GfxCircle(G, x, y, r * 0.22, th->trim, 1);
    GfxCircle(G, x, y, r * 0.15, th->glowc, 1);
    GfxCircle(G, x - r * 0.04, y - r * 0.04, r * 0.06, GC(255, 255, 255), 0.8);
    GfxCircle(G, x, y, r * 0.35, th->glowc, 0.12 + 0.1 * th->glow);
}

static void DrawPit(Pen *p, const Obj *o) {
    const Theme *th = &p->c->th; Gfx *G = p->G;
    double r = o->r * 0.7, x = o->x, y = o->y;
    GfxCircle(G, x, y, r * 1.25, Shade(th->wall, 0.8), 1);
    GfxCircle(G, x, y, r * 1.12, th->trim, 1);
    GfxCircle(G, x, y, r * 1.05, GC(18, 12, 16), 1);
    for (int i = 0; i < 5; i++) GfxEllipseS(G, x, y, r * (1.0 - i * 0.17), r * (1.0 - i * 0.17), Mix(GC(20, 10, 16), th->glowc, i / 5.0 * 0.8), Mix(GC(20, 10, 16), th->glowc, i / 5.0 * 0.8), 1);
    for (int i = 0; i < 8; i++) { double a = i * 0.785 + U01(o->h, 4); GfxLine(G, x + cos(a) * r * 1.2, y + sin(a) * r * 1.2, x + cos(a) * r * 1.5, y + sin(a) * r * 1.5, 6, Shade(th->st1, 0.9)); }
    for (int i = 0; i < 12; i++) { double a = i * 0.5236; GfxCircle(G, x + cos(a) * r * 1.35, y + sin(a) * r * 1.35, 4, th->glowc, 1); }
    GfxCircle(G, x, y, r * 2.0, th->glowc, 0.08);
}

static void DrawFountain(Pen *p, const Obj *o) {
    const Theme *th = &p->c->th; Gfx *G = p->G;
    double r = o->r * 0.7, x = o->x, y = o->y;
    Shadow(G, x, y, r, r, 0.3);
    GfxCircle(G, x, y, r, Shade(th->st3, 0.8), 1);
    GfxCircle(G, x, y, r * 0.92, th->st2, 1);
    GfxCircle(G, x, y, r * 0.82, th->water, 1);
    RotEll(G, x - r * 0.1, y - r * 0.1, r * 0.6, r * 0.5, 0.5, Shade(th->water, 1.12), Shade(th->water, 0.95));
    GfxRing(G, x, y, r * 0.5, r * 0.5, 2, GC(255, 255, 255), 0.5);
    GfxCircle(G, x, y, r * 0.22, th->st2, 1); GfxCircle(G, x - 2, y - 2, r * 0.13, Shade(th->st2, 1.15), 1);
    GfxCircle(G, x, y, r * 0.06, GC(240, 250, 255), 1);
}

static void DrawCrystals(Pen *p, const Obj *o) {
    const Theme *th = &p->c->th; Gfx *G = p->G;
    for (int i = 0; i < 9; i++) {
        double a = U01(o->h, i) * 6.283, d = o->r * 0.6 * U01(o->h, i + 9), l = 40 + 70 * U01(o->h, i + 18), rot = U01(o->h, i + 27) * 6.283;
        double x = o->x + cos(a) * d, y = o->y + sin(a) * d;
        unsigned c = i % 3 == 0 ? th->leaf2 : th->leaf1;
        GfxCircle(G, x, y, l * 0.7, c, 0.10);
        double pt[8] = { x + cos(rot) * l, y + sin(rot) * l, x + cos(rot + 1.7) * l * 0.28, y + sin(rot + 1.7) * l * 0.28, x - cos(rot) * l * 0.4, y - sin(rot) * l * 0.4, x + cos(rot - 1.7) * l * 0.28, y + sin(rot - 1.7) * l * 0.28 };
        GfxPoly(G, pt, 4, Shade(c, 0.8), 1);
        double q[6] = { pt[0], pt[1], pt[2], pt[3], x, y };
        GfxPoly(G, q, 3, Shade(c, 1.2), 1);
    }
}

static void DrawIvy(Pen *p, double x, double y, double r, unsigned h) {
    const Theme *th = &p->c->th;
    for (int i = 0; i < 12; i++) GfxCircle(p->G, x + (U01(h, i) - 0.5) * r * 1.8, y + (U01(h, i + 12) - 0.5) * r * 1.8, 8 + 10 * U01(h, i + 24), Mix(th->leaf1, th->leaf2, U01(h, i)), 0.9);
}

static void DrawSmall(Pen *p, const Obj *o) {
    const Theme *th = &p->c->th; Gfx *G = p->G;
    double x = o->x, y = o->y, r = o->r; unsigned h = o->h;
    switch (o->type) {
    case OS_FLOWER: { unsigned fc[4] = { GC(240, 220, 90), GC(240, 240, 250), GC(220, 90, 120), GC(150, 120, 230) };
        for (int i = 0; i < 3; i++) { double fx = x + (U01(h, i) - 0.5) * r * 2, fy = y + (U01(h, i + 3) - 0.5) * r * 2; GfxCircle(G, fx, fy, 4.5, fc[(h >> 3) & 3], 1); GfxCircle(G, fx, fy, 1.6, GC(250, 200, 60), 1); } } break;
    case OS_PEBBLES: for (int i = 0; i < 4; i++) GfxCircle(G, x + (U01(h, i) - 0.5) * r * 2, y + (U01(h, i + 4) - 0.5) * r * 2, 3 + 3 * U01(h, i + 8), Shade(th->st1, 0.7 + 0.4 * U01(h, i)), 1); break;
    case OS_TUFT: for (int i = 0; i < 6; i++) { double a = -1.57 + (i - 2.5) * 0.28; GfxLine(G, x, y, x + cos(a) * r * 1.2, y + sin(a) * r * 1.2, 2, Shade(th->leaf1, 0.9 + 0.3 * U01(h, i))); } break;
    case OS_BONES: GfxCapsule(G, x - r, y - r * 0.3, x + r, y + r * 0.3, 2.6, 2.6, GC(226, 220, 200), 1); GfxCircle(G, x - r, y - r * 0.3, 4, GC(226, 220, 200), 1); GfxCircle(G, x + r, y + r * 0.3, 4, GC(226, 220, 200), 1); break;
    case OS_SHARD: { double a = U01(h, 4) * 6.283; double pt[6] = { x + cos(a) * r * 1.3, y + sin(a) * r * 1.3, x + cos(a + 2.1) * r * 0.5, y + sin(a + 2.1) * r * 0.5, x + cos(a + 4.2) * r * 0.5, y + sin(a + 4.2) * r * 0.5 };
        GfxCircle(G, x, y, r * 1.2, th->glowc, 0.12); GfxPoly(G, pt, 3, th->glowc, 0.95); } break;
    }
}

static void DrawObject(Pen *p, const Obj *o) {
    const Theme *th = &p->c->th;
    switch (o->type) {
    case OB_HOUSE: DrawHouse(p, o, 0); break;
    case OB_RUINHOUSE: DrawHouse(p, o, 1); break;
    case OB_POND: DrawPond(p, o); break;
    case OB_GARDEN: DrawGarden(p, o); break;
    case OB_DOME: DrawDome(p, o); break;
    case OB_PIT: DrawPit(p, o); break;
    case OB_FOUNTAIN: DrawFountain(p, o); break;
    case OB_CRYSTALS: DrawCrystals(p, o); break;
    case OB_STATUE: DrawStatue(p, o->x, o->y, o->r * 0.5, o->h, 1); break;
    case OB_GROVE: {
        int n = 6 + (int)(o->h & 3);
        for (int i = 0; i < n; i++) {
            double a = U01(o->h, 2 + i) * 6.283, d = o->r * 0.75 * sqrt(U01(o->h, 12 + i));
            DrawTree(p, o->x + cos(a) * d, o->y + sin(a) * d, 70 + 40 * U01(o->h, 22 + i), GfxHash(o->h, i));
        }
    } break;
    case OM_TREE: DrawTree(p, o->x, o->y, o->r, o->h); break;
    case OM_BUSH: DrawBush(p, o->x, o->y, o->r, o->h); break;
    case OM_ROCK: DrawRock(p, o->x, o->y, o->r, o->h, th->st1); break;
    case OM_COLUMN: DrawColumn(p, o->x, o->y, o->r * 0.55, o->h, 0); break;
    case OM_FALLEN: DrawFallen(p, o->x, o->y, o->r, o->h); break;
    case OM_BRAZIER: DrawBrazier(p, o->x, o->y, o->r * 0.6, o->h); break;
    case OM_IVY: DrawIvy(p, o->x, o->y, o->r, o->h); break;
    case OM_STUMP: GfxCircle(p->G, o->x, o->y, o->r * 0.3, Shade(th->trunk, 0.7), 1); GfxCircle(p->G, o->x, o->y, o->r * 0.24, Shade(th->trunk, 1.3), 1); GfxRing(p->G, o->x, o->y, o->r * 0.14, o->r * 0.14, 1.5, Shade(th->trunk, 0.8), 1); break;
    case OD_BARREL: DrawBarrel(p, o->x, o->y, o->r, o->h); break;
    case OD_CRATE: DrawCrate(p, o->x, o->y, o->r, o->h); break;
    case OD_CART: DrawCart(p, o->x, o->y, o->r, o->h); break;
    case OD_RUBBLE: DrawRubble(p, o->x, o->y, o->r, o->h); break;
    case OD_PEDESTAL: DrawPedestal(p, o->x, o->y, o->r, o->h); break;
    case OD_BRAZIER: DrawBrazier(p, o->x, o->y, o->r * 0.8, o->h); break;
    case OD_STUB: DrawColumn(p, o->x, o->y, o->r * 0.8, o->h, 1); break;
    case OD_STATUE: DrawStatue(p, o->x, o->y, o->r * 1.6, o->h, 0); break;
    default: if (o->type >= OS_FLOWER && o->type < OD_BARREL) DrawSmall(p, o); break;
    }
}

/* ================================================================== */
/* Torbögen (Overlay)                                                 */
/* ================================================================== */

static void DrawArch(Pen *p, double x, double y, double dx, double dy, unsigned h) {
    const Theme *th = &p->c->th; Gfx *G = p->G, *O = p->O;
    double nx = -dy, ny = dx, ang = atan2(dy, dx) + 1.5708;
    double half = PATH_HALF + 38;
    unsigned st = Mix(th->st2, th->wall, 0.5);
    for (int s = -1; s <= 1; s += 2) {                           /* Pfeiler: Fuß im Boden, Kopf im Overlay */
        double px = x + nx * s * (PATH_HALF + 12), py = y + ny * s * (PATH_HALF + 12);
        GfxBox(G, px + 8, py + 10, 38, 38, ang, GC(0, 0, 0), 0.35);
        GfxBox(G, px, py, 36, 36, ang, Shade(st, 0.7), 1);
        GfxBox(O, px, py, 40, 40, ang, Shade(st, 0.85), 1);
        GfxBox(O, px - 2, py - 2, 31, 31, ang, Shade(st, 1.12), 1);
    }
    GfxBox(O, x, y, half, 24, ang, Shade(st, 0.78), 1);       /* Querbalken (Bogenkrone von oben) */
    GfxBox(O, x, y, half - 8, 17, ang, Shade(st, 1.02), 1);
    GfxBox(O, x - 1, y - 2, half - 20, 7, ang, Shade(st, 1.2), 1);
    for (int i = -3; i <= 3; i++) { double q = i * (half - 40) / 3.0; GfxLine(O, x + nx * q - dx * 15, y + ny * q - dy * 15, x + nx * q + dx * 15, y + ny * q + dy * 15, 2, Shade(st, 0.75)); }
    GfxBox(O, x, y, 22, 22, ang, th->trim, 1);                                  /* Schlussstein */
    GfxBox(O, x, y, 15, 15, ang, Shade(th->trim, 0.7), 1);
    if (th->glow > 0.3) GfxCircle(O, x, y, 8, th->glowc, 1);
    if (th->decay > 0.4) for (int i = 0; i < 4; i++) {                          /* Efeu / Risse */
        double q = (U01(h, i) - 0.5) * 2 * (half - 30);
        GfxCircle(O, x + nx * q, y + ny * q, 10 + 8 * U01(h, i + 4), th->decay < 0.8 ? th->leaf1 : GC(70, 20, 20), 0.9);
    }
    p->overlayUsed = 1;
}

/* Position und Richtung aller Torbögen entlang der Wegstücke (deterministisch) */
static int ArchAt(const Ctx *c, int seg, int k, double *x, double *y, double *dx, double *dy) {
    const MapLayout *L = c->L;
    if (L->sNode[seg] < 0) return 0;
    double ax = L->sax[seg], ay = L->say[seg], bx = L->sbx[seg], by = L->sby[seg];
    double len = hypot(bx - ax, by - ay);
    int n = (int)(len / 1800);
    if (k >= n) return 0;
    unsigned h = GfxHash(GfxHash(seg, k), c->seed + 4242);
    if ((h & 1023) / 1023.0 > c->th.arches * 0.5) return 0;
    double t = (k + 0.5) / n;
    if (t * len < 600 || (1 - t) * len < 600) return 0;
    *x = ax + (bx - ax) * t; *y = ay + (by - ay) * t;
    *dx = (bx - ax) / len; *dy = (by - ay) / len;
    return 1;
}

/* ================================================================== */
/* Chunk berechnen                                                    */
/* ================================================================== */

typedef struct { Obj *a; int n, cap; } ObjList;
static void ObjPush(ObjList *l, const Obj *o) {
    if (l->n == l->cap) { l->cap = l->cap ? l->cap * 2 : 64; l->a = (Obj *)realloc(l->a, (size_t)l->cap * sizeof(Obj)); }
    l->a[l->n++] = *o;
}

typedef int (*ObjFn)(const Ctx *, int, int, Obj *);
static void Gather(const Ctx *c, ObjList *out, ObjFn fn, double cell, double margin, double x0, double y0, double x1, double y1) {
    int i0 = (int)floor((x0 - margin) / cell), i1 = (int)floor((x1 + margin) / cell);
    int j0 = (int)floor((y0 - margin) / cell), j1 = (int)floor((y1 + margin) / cell);
    for (int j = j0; j <= j1; j++) for (int i = i0; i <= i1; i++) { Obj o; if (fn(c, i, j, &o)) ObjPush(out, &o); }
}

static void FillCircle(unsigned char *coll, int S, double cx, double cy, double r) {
    int x0 = (int)floor(cx - r), x1 = (int)ceil(cx + r), y0 = (int)floor(cy - r), y1 = (int)ceil(cy + r);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= S) x1 = S - 1;
    if (y1 >= S) y1 = S - 1;
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) { double dx = x + 0.5 - cx, dy = y + 0.5 - cy; if (dx * dx + dy * dy <= r * r) coll[(size_t)y * S + x] = 1; }
}

static void RenderCore(const Ctx *c, int cx, int cy, int S, unsigned char *coll, unsigned *ground, unsigned *overlay, int *hasOverlay) {
    const MapLayout *L = c->L;
    double wx0 = (double)cx * S, wy0 = (double)cy * S;
    double lx0 = wx0 - c->wox, ly0 = wy0 - c->woy;
    ObjList decor = { 0 };
    Gather(c, &decor, DecorObjAt, DECORCELL, 60, lx0, ly0, lx0 + S, ly0 + S);
    if (coll) {
        for (int y = 0; y < S; y += 2) for (int x = 0; x < S; x += 2) {
            unsigned char b = PathField(L, lx0 + x + 1, ly0 + y + 1, NULL, NULL) >= 0 ? 1 : 0;
            coll[(size_t)y * S + x] = b; coll[(size_t)y * S + x + 1] = b; coll[(size_t)(y + 1) * S + x] = b; coll[(size_t)(y + 1) * S + x + 1] = b;
        }
        for (int i = 0; i < decor.n; i++) FillCircle(coll, S, decor.a[i].x - lx0, decor.a[i].y - ly0, decor.a[i].r + 3);
    }
    if (ground) {
        Gfx G = { S, S, lx0, ly0, ground }, O = { S, S, lx0, ly0, overlay };
        memset(overlay, 0, (size_t)S * S * 4);
        for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) {
            double lx = lx0 + x + 0.5, ly = ly0 + y + 0.5;
            int seg; double t;
            if (lx < 0 || ly < 0 || lx >= L->conf.width || ly >= L->conf.height) { ground[(size_t)y * S + x] = GC(10, 8, 12) | 0xFF000000u; continue; }
            double v = PathField(L, lx, ly, &seg, &t);
            ground[(size_t)y * S + x] = GroundPixel(c, lx, ly, v, seg, t) | 0xFF000000u;
        }
        Pen pen = { &G, &O, c, 0 };
        ObjList sm = { 0 }, bg = { 0 }, md = { 0 };
        Gather(c, &sm, SmallObjAt, SMALLCELL, 40, lx0, ly0, lx0 + S, ly0 + S);
        Gather(c, &bg, BigObjAt, BIGCELL, 420, lx0, ly0, lx0 + S, ly0 + S);
        Gather(c, &md, MedObjAt, MEDCELL, 170, lx0, ly0, lx0 + S, ly0 + S);
        for (int i = 0; i < sm.n; i++) DrawObject(&pen, &sm.a[i]);
        for (int i = 0; i < bg.n; i++) DrawObject(&pen, &bg.a[i]);
        for (int i = 0; i < decor.n; i++) DrawObject(&pen, &decor.a[i]);
        for (int i = 0; i < md.n; i++) DrawObject(&pen, &md.a[i]);
        /* Torbögen: Wegstücke nahe am Chunk */
        int gx0 = (int)floor((lx0 - 400) / CELL), gx1 = (int)floor((lx0 + S + 400) / CELL), gy0 = (int)floor((ly0 - 400) / CELL), gy1 = (int)floor((ly0 + S + 400) / CELL);
        if (gx0 < 0) gx0 = 0;
        if (gy0 < 0) gy0 = 0;
        if (gx1 >= L->gw) gx1 = L->gw - 1;
        if (gy1 >= L->gh) gy1 = L->gh - 1;
        for (int gy = gy0; gy <= gy1; gy++) for (int gx = gx0; gx <= gx1; gx++) {
            int ci = gy * L->gw + gx;
            for (int k = L->cellStart[ci]; k < L->cellStart[ci + 1]; k++) {
                int s = L->cellList[k];
                if (L->sNode[s] < 0) continue;
                int na = (int)(hypot(L->sbx[s] - L->sax[s], L->sby[s] - L->say[s]) / 1800);
                for (int a = 0; a < na; a++) {
                    double x, y, dx, dy;
                    if (!ArchAt(c, s, a, &x, &y, &dx, &dy)) continue;
                    if (x < lx0 - 420 || x > lx0 + S + 420 || y < ly0 - 420 || y > ly0 + S + 420) continue;
                    if ((int)floor(x / CELL) != gx || (int)floor(y / CELL) != gy) continue;      /* je Torbogen nur einmal */
                    DrawArch(&pen, x, y, dx, dy, GfxHash(s, a));
                }
            }
        }
        int any = pen.overlayUsed;
        *hasOverlay = any;
        free(sm.a); free(bg.a); free(md.a);
    }
    free(decor.a);
}

/* ================================================================== */
/* Verwaltung: Layout-Tabelle, Chunks, Threads                        */
/* ================================================================== */

typedef struct { MapLayout *L; int style, variants; } RegLayout;
static RegLayout gReg[MAPGEN_MAX_LAYOUTS];
static int gNumReg;

void MapgenRegister(int idx, MapLayout *l, int style, int variants) {
    if (idx < 0 || idx >= MAPGEN_MAX_LAYOUTS) return;
    gReg[idx].L = l; gReg[idx].style = style; gReg[idx].variants = variants;
    if (idx >= gNumReg) gNumReg = idx + 1;
}

void MapgenRenderChunk(int layoutIdx, int variant, int cx, int cy, int S, unsigned char *coll, unsigned *ground, unsigned *overlay, int *hasOverlay) {
    Ctx c;
    if (layoutIdx < 0 || layoutIdx >= gNumReg || !gReg[layoutIdx].L) return;
    CtxInit(&c, gReg[layoutIdx].L, layoutIdx, variant);
    int ho = 0;
    RenderCore(&c, cx, cy, S, coll, ground, overlay, &ho);
    if (hasOverlay) *hasOverlay = ho;
}


const LayoutConf *MapgenLayoutConfOf(int idx) {
    if (idx < 0 || idx >= gNumReg || !gReg[idx].L) return NULL;
    return &gReg[idx].L->conf;
}

/* Marker (nur engine-intern, für Werkzeuge): Wegmitten, Wegpunkte, Monster-Spawns, Torbögen, Start, Kartenrand.
 * rgba: S*S Pixel, wird transparent gefüllt und dann bemalt. */
void MapgenRenderMarkers(int layoutIdx, int variant, int cx, int cy, int S, unsigned *rgba) {
    memset(rgba, 0, (size_t)S * S * 4);
    if (layoutIdx < 0 || layoutIdx >= gNumReg || !gReg[layoutIdx].L) return;
    Ctx c; CtxInit(&c, gReg[layoutIdx].L, layoutIdx, variant);
    const MapLayout *L = c.L;
    double lx0 = (double)cx * S - c.wox, ly0 = (double)cy * S - c.woy, lx1 = lx0 + S, ly1 = ly0 + S;
    Gfx G = { S, S, lx0, ly0, rgba };
    const unsigned white = GC(255, 255, 255);
    /* Kartenrand */
    double W = L->conf.width, H = L->conf.height;
    if (lx0 <= 12 && lx1 >= -12) GfxLine(&G, 0, -20, 0, H + 20, 10, GC(255, 60, 60));
    if (lx0 <= W + 12 && lx1 >= W - 12) GfxLine(&G, W, -20, W, H + 20, 10, GC(255, 60, 60));
    if (ly0 <= 12 && ly1 >= -12) GfxLine(&G, -20, 0, W + 20, 0, 10, GC(255, 60, 60));
    if (ly0 <= H + 12 && ly1 >= H - 12) GfxLine(&G, -20, H, W + 20, H, 10, GC(255, 60, 60));
    /* Wegstücke: Mittellinien, Plätze als Ringe */
    for (int s = 0; s < L->nSeg; s++) {
        double r = L->sr[s] + 20;
        double minx = fmin(L->sax[s], L->sbx[s]) - r, maxx = fmax(L->sax[s], L->sbx[s]) + r, miny = fmin(L->say[s], L->sby[s]) - r, maxy = fmax(L->say[s], L->sby[s]) + r;
        if (maxx < lx0 || minx > lx1 || maxy < ly0 || miny > ly1) continue;
        if (L->sNode[s] < 0) GfxRing(&G, L->sax[s], L->say[s], L->sr[s], L->sr[s], 6, GC(255, 255, 255), 0.7);
        else {
            GfxLine(&G, L->sax[s], L->say[s], L->sbx[s], L->sby[s], 8, L->kind[L->sNode[s]] ? GC(0, 170, 220) : GC(240, 200, 0));
            double dx = L->sbx[s] - L->sax[s], dy = L->sby[s] - L->say[s], len = hypot(dx, dy);       /* Torbögen */
            int n = (int)(len / 1800);
            for (int k = 0; k < n; k++) {
                double x, y, ddx, ddy;
                if (!ArchAt(&c, s, k, &x, &y, &ddx, &ddy)) continue;
                if (x < lx0 - 300 || x > lx1 + 300 || y < ly0 - 300 || y > ly1 + 300) continue;
                GfxBox(&G, x, y, PATH_HALF + 40, 14, atan2(ddy, ddx) + 1.5708, GC(190, 90, 255), 0.9);
            }
        }
    }
    /* Wegpunkte */
    for (int i = 0; i < L->nNode; i++) {
        double x = L->nx[i], y = L->ny[i];
        if (x < lx0 - 80 || x > lx1 + 80 || y < ly0 - 80 || y > ly1 + 80) continue;
        unsigned col = i == 0 ? GC(60, 230, 90) : i == L->boss ? GC(255, 40, 40) : L->kind[i] ? GC(0, 210, 255) : GC(255, 235, 40);
        GfxCircle(&G, x, y, 58, white, 1);
        GfxCircle(&G, x, y, 46, col, 1);
    }
    /* Monster-Spawns */
    for (int i = 0; i < L->nSpawn; i++) {
        double x = L->spawn[i].x, y = L->spawn[i].y;
        if (x < lx0 - 60 || x > lx1 + 60 || y < ly0 - 60 || y > ly1 + 60) continue;
        int role = L->spawn[i].role;
        unsigned col = role == SPAWN_BOSS ? GC(255, 0, 0) : role == SPAWN_MINIBOSS ? GC(255, 0, 255) : GC(255, 140, 0);
        double r = role == SPAWN_BOSS ? 60 : role == SPAWN_MINIBOSS ? 40 : 22;
        GfxCircle(&G, x, y, r + 6, GC(0, 0, 0), 0.8);
        GfxCircle(&G, x, y, r, col, 1);
    }
    /* Start mit Blickrichtung */
    if (L->startX > lx0 - 400 && L->startX < lx1 + 400 && L->startY > ly0 - 400 && L->startY < ly1 + 400) {
        GfxLine(&G, L->startX, L->startY, L->startX + L->startDx * 320, L->startY + L->startDy * 320, 14, GC(60, 230, 90));
        GfxCircle(&G, L->startX + L->startDx * 320, L->startY + L->startDy * 320, 30, GC(60, 230, 90), 1);
    }
}

/* Übersicht (Werkzeuge/Tests): 1 = Weg, je step Pixel ein Wert */
void MapgenOverview(int layoutIdx, int step, unsigned char *out, int w, int h) {
    if (layoutIdx < 0 || layoutIdx >= gNumReg || !gReg[layoutIdx].L) return;
    const MapLayout *L = gReg[layoutIdx].L;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) out[(size_t)y * w + x] = PathField(L, x * step + step / 2, y * step + step / 2, NULL, NULL) < 0 ? 1 : 0;
}

/* ------------------------------------------------------------------ */
/* Chunk-Tabelle (nur Hauptthread)                                    */
/* ------------------------------------------------------------------ */

#define HBUCKETS 65536          /* viele Chunks (God-View): kurze Ketten */
static MapChunk *gTab[HBUCKETS];
static MapgenSettings gSet;
static MapgenHooks gHooks;
static int gS, gShift, gRunning, gSync;
static unsigned char *gDummyColl;
static atomic_long gMem;
static atomic_int gPending;
static double gNow, gLastSweep;
static MapChunk *gCache;

static SDL_mutex *gMu;
static SDL_cond *gCond;
static SDL_Thread *gThreads[64], *gPreGen;
static int gNThreads, gQuit;
static MapChunk *gReqHead, *gReqTail, *gCollHead, *gCollTail, *gGfxHead, *gGfxTail;
/* Fertige, noch nicht hochgeladene Grafiken: Worker (und der Hauptthread bei erneutem Bedarf) hängen unter gMu an gDoneHead an;
 * der Hauptthread übernimmt die Liste je Bild in das Feld gUpl und wählt nur daraus (statt die ganze Chunk-Tabelle zu durchsuchen).
 * Ein Chunk darin hat inUpl = 1 und wird nicht freigegeben. */
static MapChunk *gDoneHead;
static MapChunk **gUpl; static int gUplN, gUplCap;
/* Veraltet = im letzten vollständigen Bild nicht angefordert/gezeichnet (useStamp < gStaleBefore, das ist der Zeitpunkt des vorletzten
 * MapgenFrame-Aufrufs). So fallen die Aufträge einer verlassenen Ansicht (z. B. God-View -> Vollbild) schon im nächsten Bild heraus. */
static atomic_int gStaleBefore;
static int gPrevCallMs;
static int IsStale(const MapChunk *c) { return atomic_load(&c->useStamp) - atomic_load(&gStaleBefore) < 0; }

static unsigned HashKey(int cx, int cy) { return (GfxHash((unsigned)cx, (unsigned)cy) & (HBUCKETS - 1)); }

static MapChunk *Lookup(int cx, int cy) {
    if (gCache && gCache->cx == cx && gCache->cy == cy) return gCache;
    for (MapChunk *c = gTab[HashKey(cx, cy)]; c; c = c->hnext) if (c->cx == cx && c->cy == cy) { gCache = c; return c; }
    return NULL;
}

/* Warteschlangen: jede hat ihr eigenes Verkettungsfeld (ein Chunk kann in mehreren zugleich stehen):
 * mode 0 = Kollision (qnext), 1 = Anfragen (rnext), 2 = Grafik (gnext) */
static MapChunk **QNext(MapChunk *c, int mode) { return mode == 1 ? &c->rnext : mode == 2 ? &c->gnext : &c->qnext; }
static void Push(MapChunk **head, MapChunk **tail, MapChunk *c, int mode) {
    *QNext(c, mode) = NULL;
    if (*tail) *QNext(*tail, mode) = c; else *head = c;
    *tail = c;
}
static MapChunk *Pop(MapChunk **head, MapChunk **tail, int mode) {
    MapChunk *c = *head;
    if (!c) return NULL;
    *head = *QNext(c, mode);
    if (!*head) *tail = NULL;
    return c;
}

/* Interessenspunkte (Mitten der Ansichten): Hauptthread sammelt je Bild, MapgenFrame übergibt sie unter dem Mutex an die Worker */
#define MAX_INTEREST 16
static double gIntBuild[MAX_INTEREST][2], gInt[MAX_INTEREST][2];
static int gIntBuildN = 0, gIntN = 0;
void MapgenInterestAdd(double wx, double wy) {
    if (gIntBuildN < MAX_INTEREST) { gIntBuild[gIntBuildN][0] = wx; gIntBuild[gIntBuildN][1] = wy; gIntBuildN++; }
}
/* Abstand (zum Quadrat) der Chunk-Mitte zum nächsten Interessenspunkt; ohne Punkte 0 */
static double ChunkScore(const MapChunk *c) {
    if (gIntN == 0) return 0;
    double px = ((double)c->cx + 0.5) * gS, py = ((double)c->cy + 0.5) * gS, best = 1e300;
    for (int i = 0; i < gIntN; i++) { double dx = px - gInt[i][0], dy = py - gInt[i][1], d = dx * dx + dy * dy; if (d < best) best = d; }
    return best;
}
/* wie Pop, aber nimmt den Auftrag mit dem kleinsten Abstand (Aufruf unter gMu; durchsucht höchstens 512 Einträge) */
static MapChunk *PopBest(MapChunk **head, MapChunk **tail, int mode) {
    if (!*head) return NULL;
    if (gIntN == 0) return Pop(head, tail, mode);
    MapChunk *best = *head, *bestPrev = NULL, *prev = *head;
    double bs = ChunkScore(best);
    int n = 1;
    for (MapChunk *c = *QNext(*head, mode); c && n < 512; prev = c, c = *QNext(c, mode), n++) {
        double s = ChunkScore(c);
        if (s < bs) { bs = s; best = c; bestPrev = prev; }
    }
    if (bestPrev) *QNext(bestPrev, mode) = *QNext(best, mode); else *head = *QNext(best, mode);
    if (*tail == best) *tail = bestPrev;
    *QNext(best, mode) = NULL;
    return best;
}

static int StampNow(void) { return (int)(gHooks.now() * 1000.0); }

/* ------------------------------------------------------------------ */
/* Aufträge                                                           */
/* ------------------------------------------------------------------ */

static void MemAdd(long b) { atomic_fetch_add(&gMem, b); }

/* Kollision erzeugen (genau einmal je Chunk; claim) - wartet, falls ein anderer Thread es gerade tut, wenn wait=1 */
static void GenCollision(MapChunk *c, int wait) {
    if (atomic_load(&c->state) >= 1 || !c->valid) return;
    int expect = 0;
    if (atomic_compare_exchange_strong(&c->claim, &expect, 1)) {
        long sz = (long)gS * gS;
        unsigned char *buf = c->collBuf;
        if (!buf) { buf = (unsigned char *)malloc((size_t)sz); MemAdd(sz); c->collBuf = buf; }
        Ctx cx; CtxInit(&cx, gReg[c->layout].L, c->layout, c->variant);
        RenderCore(&cx, c->cx, c->cy, gS, buf, NULL, NULL, NULL);
        c->coll = buf;
        atomic_store(&c->state, 1);
    } else if (wait) {
        while (atomic_load(&c->state) < 1) SDL_Delay(1);
    }
}

static void GenGraphics(MapChunk *c) {
    if (atomic_load(&c->state) >= 2 || !c->valid) return;
    GenCollision(c, 0);
    long sz = (long)gS * gS * 4;
    unsigned *g = (unsigned *)malloc((size_t)sz), *o = (unsigned *)malloc((size_t)sz);
    int ho = 0;
    Ctx cx; CtxInit(&cx, gReg[c->layout].L, c->layout, c->variant);
    RenderCore(&cx, c->cx, c->cy, gS, NULL, g, o, &ho);
    c->hasOverlay = ho;
    if (!ho) { free(o); o = NULL; }
    MemAdd(sz * (ho ? 2 : 1));
    c->ground = g; c->overlay = o;
    atomic_store(&c->state, 2);
}

/* fertige Grafik zum Hochladen vormerken (von Workern und vom Hauptthread aufrufbar; nicht unter gMu aufrufen) */
static void MarkReady(MapChunk *c) {
    SDL_LockMutex(gMu);
    if (!atomic_load(&c->inUpl)) { atomic_store(&c->inUpl, 1); c->dnext = gDoneHead; gDoneHead = c; }
    SDL_UnlockMutex(gMu);
}

static void DoJob(MapChunk *c, int gfx) {
    if (!gfx) { GenCollision(c, 0); return; }
    if (IsStale(c)) {       /* nicht mehr im Blickfeld: später neu anfordern */
        SDL_LockMutex(gMu); c->wantGfx = 0; SDL_UnlockMutex(gMu);
        return;
    }
    GenGraphics(c);
    if (atomic_load(&c->state) >= 2) MarkReady(c);
}

static int WorkerMain(void *arg) {
    (void)arg;
    for (;;) {
        MapChunk *c = NULL; int gfx = 0;
        SDL_LockMutex(gMu);
        while (!gQuit) {
            if ((c = PopBest(&gCollHead, &gCollTail, 0))) { gfx = 0; break; }
            if ((c = PopBest(&gGfxHead, &gGfxTail, 2))) { gfx = 1; break; }
            SDL_CondWait(gCond, gMu);
        }
        SDL_UnlockMutex(gMu);
        if (!c) break;
        DoJob(c, gfx);
        atomic_fetch_sub(&c->jobs, 1);
        atomic_fetch_sub(&gPending, 1);
    }
    return 0;
}

/* Vorbereitungs-Thread: nimmt Anfragen entgegen, legt Puffer an und verteilt die Aufträge an die Worker */
static int PreGenMain(void *arg) {
    (void)arg;
    for (;;) {
        MapChunk *c;
        SDL_LockMutex(gMu);
        while (!gQuit && !(c = Pop(&gReqHead, &gReqTail, 1))) SDL_CondWait(gCond, gMu);
        if (gQuit) { SDL_UnlockMutex(gMu); break; }
        c->inReq = 0;
        int needColl = atomic_load(&c->state) < 1 && c->valid && c->wantColl, needGfx = c->wantGfx && atomic_load(&c->state) < 2 && c->valid;
        if (needGfx && IsStale(c)) { c->wantGfx = 0; needGfx = 0; }   /* schon wieder aus dem Bild */
        SDL_UnlockMutex(gMu);
        SDL_LockMutex(gMu);
        if (needColl && atomic_load(&c->claim) == 0) { atomic_fetch_add(&c->jobs, 1); atomic_fetch_add(&gPending, 1); Push(&gCollHead, &gCollTail, c, 0); SDL_CondBroadcast(gCond); }
        if (needGfx) { atomic_fetch_add(&c->jobs, 1); atomic_fetch_add(&gPending, 1); Push(&gGfxHead, &gGfxTail, c, 2); SDL_CondBroadcast(gCond); }
        SDL_UnlockMutex(gMu);
        atomic_fetch_sub(&c->jobs, 1);                         /* Anfrage erledigt */
        atomic_fetch_sub(&gPending, 1);
    }
    return 0;
}

/* Hauptthread: Anfrage in die Liste stellen */
static void Enqueue(MapChunk *c, int gfx) {
    if (!c->valid) return;
    int st = atomic_load(&c->state);
    if (st >= 2 || (!gfx && st >= 1)) return;
    if (gfx ? c->wantGfx : c->wantColl) return;                 /* schon angefragt */
    SDL_LockMutex(gMu);
    if (gfx) c->wantGfx = 1; else c->wantColl = 1;
    if (!c->inReq) {
        c->inReq = 1;
        atomic_fetch_add(&c->jobs, 1); atomic_fetch_add(&gPending, 1);
        Push(&gReqHead, &gReqTail, c, 1);
        SDL_CondBroadcast(gCond);
    }
    SDL_UnlockMutex(gMu);
}

/* ------------------------------------------------------------------ */
/* Öffentliche Schnittstelle                                          */
/* ------------------------------------------------------------------ */

static MapChunk *NewChunk(int cx, int cy) {
    MapChunk *c = (MapChunk *)calloc(1, sizeof *c);
    c->cx = cx; c->cy = cy; c->coll = gDummyColl;
    long wx = (long)cx * gS, wy = (long)cy * gS;
    c->layout = (int)(wx / MAP_GRID); c->variant = (int)(wy / MAP_GRID);
    c->valid = wx >= 0 && wy >= 0 && c->layout < gNumReg && gReg[c->layout].L && c->variant < gReg[c->layout].variants;
    if (c->valid) {
        const LayoutConf *lc = &gReg[c->layout].L->conf;
        long lx = wx - (long)c->layout * MAP_GRID, ly = wy - (long)c->variant * MAP_GRID;
        if (lx >= lc->width || ly >= lc->height) c->valid = 0;
    }
    c->lastUse = gNow; atomic_store(&c->useStamp, StampNow());
    unsigned k = HashKey(cx, cy);
    c->hnext = gTab[k]; gTab[k] = c;
    return c;
}

MapChunk *MapgenGetChunk(int cx, int cy, int create) {
    MapChunk *c = Lookup(cx, cy);
    if (!c) { if (!create) return NULL; c = NewChunk(cx, cy); }
    c->lastUse = gNow; atomic_store(&c->useStamp, StampNow());
    if (create) Enqueue(c, create == 1);
    if (create == 1 && atomic_load(&c->state) >= 2 && !c->uploaded && c->ground && !atomic_load(&c->inUpl)) MarkReady(c);   /* wieder gebraucht, war aus der Liste gefallen */
    return c;
}

int MapgenChunkSize(void) { return gS; }
void MapgenSetSync(int on) { gSync = on; }

int MapgenCollision(int wx, int wy) {
    int cx = wx >> gShift, cy = wy >> gShift;
    MapChunk *c = Lookup(cx, cy);
    if (!c) c = NewChunk(cx, cy);
    c->lastUse = gNow;
    if (atomic_load(&c->state) < 1) {
        if (!c->valid) return 1;
        GenCollision(c, 1);      /* Kollision wird bei Bedarf sofort erzeugt (Worker haben sie meist schon vorbereitet) */
    }
    return c->coll[(size_t)(wy & (gS - 1)) * gS + (wx & (gS - 1))];
}

void MapgenEnsureCollision(int wx, int wy) {
    MapChunk *c = MapgenGetChunk(wx >> gShift, wy >> gShift, 0);
    if (!c) c = NewChunk(wx >> gShift, wy >> gShift);
    c->lastUse = gNow;
    if (c->valid) GenCollision(c, 1);
}

long MapgenMemoryUsed(void) { return (long)atomic_load(&gMem); }
int MapgenPending(void) { return atomic_load(&gPending); }
void MapgenStats(int *chunks, int *full) {
    int n = 0, f = 0;
    for (int i = 0; i < HBUCKETS; i++) for (MapChunk *c = gTab[i]; c; c = c->hnext) { n++; if (atomic_load(&c->state) >= 2) f++; }
    if (chunks) *chunks = n;
    if (full) *full = f;
}

static void FreeChunk(MapChunk *c) {
    if (c->uploaded || c->texGround || c->texOverlay) { if (gHooks.release) gHooks.release(c); }
    long b = 0;
    if (c->collBuf) b += (long)gS * gS;
    if (c->ground || c->uploaded) b += (long)gS * gS * 4 * (c->hasOverlay ? 2 : 1);
    MemAdd(-b);
    free(c->collBuf); free(c->ground); free(c->overlay);
    unsigned k = HashKey(c->cx, c->cy);
    for (MapChunk **pp = &gTab[k]; *pp; pp = &(*pp)->hnext) if (*pp == c) { *pp = c->hnext; break; }
    if (gCache == c) gCache = NULL;
    free(c);
}

void MapgenFrame(void) {
    if (!gRunning) return;
    gNow = gHooks.now();
    atomic_store(&gStaleBefore, gPrevCallMs); gPrevCallMs = StampNow();
    /* fertige Grafiken in Texturen laden (begrenzt je Bild) */
    /* Interessenspunkte an die Worker übergeben */
    SDL_LockMutex(gMu);
    memcpy(gInt, gIntBuild, sizeof gInt); gIntN = gIntBuildN;
    MapChunk *done = gDoneHead; gDoneHead = NULL;                 /* fertige Grafiken der Worker übernehmen */
    SDL_UnlockMutex(gMu);
    gIntBuildN = 0;
    for (MapChunk *c = done, *nx; c; c = nx) {
        nx = c->dnext;
        if (gUplN == gUplCap) { gUplCap = gUplCap ? gUplCap * 2 : 256; gUpl = (MapChunk **)realloc(gUpl, (size_t)gUplCap * sizeof *gUpl); }
        gUpl[gUplN++] = c;
    }
    /* Liste aufräumen: nicht mehr gebrauchte fertige Grafiken fallen heraus (kommen bei erneutem Bedarf über MapgenGetChunk zurück) */
    for (int i = 0; i < gUplN; ) {
        MapChunk *c = gUpl[i];
        if (c->uploaded || atomic_load(&c->state) < 2 || !c->ground || gNow - c->lastUse > 3.0) { atomic_store(&c->inUpl, 0); gUpl[i] = gUpl[--gUplN]; }
        else i++;
    }
    /* die (höchstens 3) am dringendsten gebrauchten fertigen Grafiken laden: nächste zur Ansicht zuerst */
    for (int budget = 3; budget > 0 && gUplN > 0; budget--) {
        int bi = 0; double bs = 1e300;
        for (int i = 0; i < gUplN; i++) { double sc = ChunkScore(gUpl[i]); if (sc < bs) { bs = sc; bi = i; } }
        MapChunk *best = gUpl[bi];
        gUpl[bi] = gUpl[--gUplN];
        gHooks.upload(best);
        best->uploaded = 1;
        atomic_store(&best->inUpl, 0);
        /* Pixelpuffer sind jetzt frei, Texturspeicher gleich groß */
        free(best->ground); best->ground = NULL; free(best->overlay); best->overlay = NULL;
    }
    /* veraltete Grafik-Aufträge aus der Warteschlange streichen (Ansicht gewechselt / weit herausgezoomt und wieder hinein) */
    {
        SDL_LockMutex(gMu);
        MapChunk *prev = NULL, *c = gGfxHead;
        while (c) {
            MapChunk *nx = c->gnext;
            if (IsStale(c)) {
                if (prev) prev->gnext = nx; else gGfxHead = nx;
                if (gGfxTail == c) gGfxTail = prev;
                c->gnext = NULL; c->wantGfx = 0;
                atomic_fetch_sub(&c->jobs, 1); atomic_fetch_sub(&gPending, 1);
            } else prev = c;
            c = nx;
        }
        SDL_UnlockMutex(gMu);
    }
    if (gS && gSet.workers <= 0) {                                     /* ohne Threads: je Bild ein Auftrag im Hauptthread */
        MapChunk *c;
        SDL_LockMutex(gMu);
        while ((c = Pop(&gReqHead, &gReqTail, 1))) {
            c->inReq = 0;
            if (c->valid && c->wantColl && atomic_load(&c->state) < 1) { atomic_fetch_add(&c->jobs, 1); Push(&gCollHead, &gCollTail, c, 0); }
            if (c->valid && c->wantGfx && atomic_load(&c->state) < 2) { atomic_fetch_add(&c->jobs, 1); Push(&gGfxHead, &gGfxTail, c, 2); }
            atomic_fetch_sub(&c->jobs, 1); atomic_fetch_sub(&gPending, 1);
        }
        c = Pop(&gCollHead, &gCollTail, 0);
        int gfx = 0;
        if (!c) { c = Pop(&gGfxHead, &gGfxTail, 2); gfx = 1; }
        SDL_UnlockMutex(gMu);
        if (c) {
            if (!gfx) { GenCollision(c, 0); } else { GenGraphics(c); if (atomic_load(&c->state) >= 2) MarkReady(c); }
            atomic_fetch_sub(&c->jobs, 1);
        }
    }
    /* Speicher begrenzen: zuletzt benutzte zuerst verwerfen; Zeitüberschreitung */
    double limit = gSet.memoryMB * 1048576.0;
    int over = (double)atomic_load(&gMem) > limit;
    if (over || gNow - gLastSweep > 2.0) {
        gLastSweep = gNow;
        /* ein Durchgang über die Tabelle: die (höchstens 64) am längsten ungenutzten freigebbaren Chunks sammeln */
        enum { NCAND = 64 };
        MapChunk *cand[NCAND]; int nc = 0;
        for (int i = 0; i < HBUCKETS; i++) for (MapChunk *c = gTab[i]; c; c = c->hnext) {
            if (atomic_load(&c->jobs) > 0 || atomic_load(&c->inUpl) || gNow - c->lastUse < 1.0) continue;
            int timedOut = gSet.timeoutSec > 0 && gNow - c->lastUse > gSet.timeoutSec;
            int idle0 = atomic_load(&c->state) == 0 && gNow - c->lastUse > 10.0;          /* nie erzeugter Platzhalter */
            if (!timedOut && !over && !idle0) continue;
            int k = nc < NCAND ? nc++ : (c->lastUse < cand[NCAND - 1]->lastUse ? NCAND - 1 : -1);
            if (k < 0) continue;
            while (k > 0 && cand[k - 1]->lastUse > c->lastUse) { cand[k] = cand[k - 1]; k--; }
            cand[k] = c;
        }
        for (int i = 0; i < nc; i++) {
            MapChunk *c = cand[i];
            int timedOut = gSet.timeoutSec > 0 && gNow - c->lastUse > gSet.timeoutSec;
            int idle0 = atomic_load(&c->state) == 0 && gNow - c->lastUse > 10.0;
            if (!timedOut && !over && !idle0) continue;
            FreeChunk(c);
            over = (double)atomic_load(&gMem) > limit * 0.92;
        }
    }
}

void MapgenStart(const MapgenSettings *s, const MapgenHooks *hooks) {
    gSet = *s; gHooks = *hooks;
    int S = gSet.chunkSize;
    if (S < 128 || S > 4096 || (S & (S - 1))) S = 512;
    gSet.chunkSize = gS = S;
    gShift = 0; while ((1 << gShift) < S) gShift++;
    if (gSet.memoryMB < 32) gSet.memoryMB = 32;
    gDummyColl = (unsigned char *)malloc((size_t)S * S); memset(gDummyColl, 1, (size_t)S * S);
    gMu = SDL_CreateMutex(); gCond = SDL_CreateCond();
    gQuit = 0; gRunning = 1; gNow = gHooks.now(); gLastSweep = gNow;
    atomic_store(&gMem, 0); atomic_store(&gPending, 0);
    gNThreads = gSet.workers > 64 ? 64 : gSet.workers < 0 ? 0 : gSet.workers;
    if (gNThreads > 0) {
        gPreGen = SDL_CreateThread(PreGenMain, "mapgen-pre", NULL);
        for (int i = 0; i < gNThreads; i++) gThreads[i] = SDL_CreateThread(WorkerMain, "mapgen-worker", NULL);
    }
}

void MapgenStop(void) {
    if (!gRunning) return;
    SDL_LockMutex(gMu); gQuit = 1; SDL_CondBroadcast(gCond); SDL_UnlockMutex(gMu);
    if (gNThreads > 0) {
        SDL_WaitThread(gPreGen, NULL);
        for (int i = 0; i < gNThreads; i++) SDL_WaitThread(gThreads[i], NULL);
    }
    gRunning = 0;
    for (int i = 0; i < HBUCKETS; i++) while (gTab[i]) { MapChunk *c = gTab[i]; atomic_store(&c->jobs, 0); FreeChunk(c); }
    gReqHead = gReqTail = gCollHead = gCollTail = gGfxHead = gGfxTail = NULL;
    gDoneHead = NULL; gUplN = 0; free(gUpl); gUpl = NULL; gUplCap = 0;
    free(gDummyColl); gDummyColl = NULL;
    SDL_DestroyCond(gCond); SDL_DestroyMutex(gMu);
    gCache = NULL;
}

/* Abstand zum Wegnetz an einer Weltposition (negativ = auf dem Weg), ohne Chunks. 1000 = weit weg/außerhalb. */
double MapgenPathValue(double wx, double wy) {
    int li = (int)floor(wx / MAP_GRID), vi = (int)floor(wy / MAP_GRID);
    if (li < 0 || li >= gNumReg || !gReg[li].L || vi < 0 || vi >= gReg[li].variants) return 1000.0;
    return PathField(gReg[li].L, wx - (double)li * MAP_GRID, wy - (double)vi * MAP_GRID, NULL, NULL);
}

/* freier Arbeitsspeicher in MB (0 = unbekannt) */
double MapgenFreeRamMB(void) {
#ifdef PANOPTYCUS_UEFI
    extern size_t efi_mem_free(void);
    return (double)efi_mem_free() / 1048576.0;
#elif defined(_WIN32)
    MEMORYSTATUSEX m; m.dwLength = sizeof m;
    if (GlobalMemoryStatusEx(&m)) return (double)m.ullAvailPhys / 1048576.0;
    return 0;
#else
    FILE *f = fopen("/proc/meminfo", "r");
    if (!f) return 0;
    char line[160]; double kb = 0;
    while (fgets(line, sizeof line, f)) if (sscanf(line, "MemAvailable: %lf kB", &kb) == 1) break;
    fclose(f);
    return kb / 1024.0;
#endif
}

/* Wegstück, auf dem eine Weltposition liegt: Endpunkte in Kartenkoordinaten (Plätze: beide = Mittelpunkt). 0 = nicht auf dem Weg. */
int MapgenSegmentAt(double wx, double wy, double *ax, double *ay, double *bx, double *by) {
    int li = (int)floor(wx / MAP_GRID), vi = (int)floor(wy / MAP_GRID);
    if (li < 0 || li >= gNumReg || !gReg[li].L || vi < 0 || vi >= gReg[li].variants) return 0;
    const MapLayout *L = gReg[li].L;
    int seg;
    double v = PathField(L, wx - (double)li * MAP_GRID, wy - (double)vi * MAP_GRID, &seg, NULL);
    if (seg < 0 || v > 20) return 0;
    *ax = L->sax[seg]; *ay = L->say[seg]; *bx = L->sbx[seg]; *by = L->sby[seg];
    return 1;
}

int MapgenSegmentNodes(double wx, double wy, int *child, int *parent) {
    int li = (int)floor(wx / MAP_GRID), vi = (int)floor(wy / MAP_GRID);
    if (li < 0 || li >= gNumReg || !gReg[li].L || vi < 0 || vi >= gReg[li].variants) return 0;
    const MapLayout *L = gReg[li].L;
    int seg;
    double v = PathField(L, wx - (double)li * MAP_GRID, wy - (double)vi * MAP_GRID, &seg, NULL);
    if (seg < 0 || v > 20) return 0;
    int sn = L->sNode[seg];
    if (sn < 0) { *child = *parent = -1 - sn; }
    else { *child = sn; *parent = L->parent[sn]; }
    return 1;
}

void MapgenLayoutTree(const MapLayout *l, int *nNode, const double **x, const double **y, const int **parent, const int **kind, int *tourBranches) {
    *nNode = l->nNode; *x = l->nx; *y = l->ny; *parent = l->parent; *kind = l->kind; *tourBranches = l->conf.tourBranches;
}

/* 1, wenn die Position auf einem Wegstück liegt, dessen Endpunkt (tx, ty) (Kartenkoordinaten) ist: dann ist der Weg dorthin frei */
int MapgenTargetOnSegment(double wx, double wy, double tx, double ty) {
    int li = (int)floor(wx / MAP_GRID), vi = (int)floor(wy / MAP_GRID);
    if (li < 0 || li >= gNumReg || !gReg[li].L || vi < 0 || vi >= gReg[li].variants) return 0;
    const MapLayout *L = gReg[li].L;
    double x = wx - (double)li * MAP_GRID, y = wy - (double)vi * MAP_GRID;
    if (x < 0 || y < 0 || x >= L->conf.width || y >= L->conf.height) return 0;
    int ci = ((int)y / CELL) * L->gw + (int)x / CELL;
    for (int k = L->cellStart[ci]; k < L->cellStart[ci + 1]; k++) {
        int s = L->cellList[k]; double tt;
        if (SegDist(x, y, L->sax[s], L->say[s], L->sbx[s], L->sby[s], &tt) - L->sr[s] > -20) continue;
        if ((fabs(L->sax[s] - tx) < 3 && fabs(L->say[s] - ty) < 3) || (fabs(L->sbx[s] - tx) < 3 && fabs(L->sby[s] - ty) < 3)) return 1;
    }
    return 0;
}
