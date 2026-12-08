/* Software-Rasterizer mit Kantenglättung (RGBA-Puffer). Koordinaten sind Weltkoordinaten:
 * (ox, oy) ist die Welt-Position des Pixels (0,0) - so lassen sich Kartenabschnitte (Chunks)
 * mit denselben Befehlen zeichnen. Threadsicher, solange jeder Thread seinen eigenen Puffer nutzt. */
#ifndef RASTER_H
#define RASTER_H

typedef struct { int w, h; double ox, oy; unsigned int *px; } Gfx;    /* Pixel als RGBA-Bytes: R | G<<8 | B<<16 | A<<24 */

#define GC(r, g, b)      ((unsigned int)(((r) & 255) | (((g) & 255) << 8) | (((b) & 255) << 16)))
#define GFX_R(c) ((int)((c) & 255))
#define GFX_G(c) ((int)(((c) >> 8) & 255))
#define GFX_B(c) ((int)(((c) >> 16) & 255))

Gfx  GfxNew(int w, int h);
void GfxFree(Gfx *g);
void GfxBlend(Gfx *g, int x, int y, unsigned int c, double a);
void GfxFill(Gfx *g, unsigned int c, int a);
unsigned int GfxMix(unsigned int a, unsigned int b, double t);
void GfxEllipseS(Gfx *g, double cx, double cy, double rx, double ry, unsigned int c, unsigned int c2, double alpha);
void GfxEllipse(Gfx *g, double cx, double cy, double rx, double ry, unsigned int c, double alpha);
void GfxCircle(Gfx *g, double cx, double cy, double r, unsigned int c, double alpha);
void GfxEllipseO(Gfx *g, double cx, double cy, double rx, double ry, double o, unsigned int c, unsigned int c2);
void GfxRing(Gfx *g, double cx, double cy, double rx, double ry, double th, unsigned int c, double alpha);
void GfxCapsule(Gfx *g, double x0, double y0, double x1, double y1, double r0, double r1, unsigned int c, double alpha);
void GfxLine(Gfx *g, double x0, double y0, double x1, double y1, double w, unsigned int c);
void GfxRRect(Gfx *g, double x0, double y0, double x1, double y1, double r, unsigned int c, double alpha);
void GfxPoly(Gfx *g, const double *pt, int n, unsigned int c, double alpha);
void GfxLeaf(Gfx *g, double x0, double y0, double x1, double y1, double w, unsigned int c, unsigned int edge);
/* gedrehtes Rechteck (Mittelpunkt, Halbmaße, Winkel in Radiant) */
void GfxBox(Gfx *g, double cx, double cy, double hx, double hy, double rot, unsigned int c, double alpha);
unsigned int GfxHash(unsigned int a, unsigned int b);
double GfxRnd(unsigned int a, unsigned int b);

#endif
