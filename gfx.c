/* Prozedural erzeugte Grafiken (keine Bilddateien mehr).
 * Ein kleiner Software-Rasterizer mit Kantenglättung zeichnet in RGBA-Puffer,
 * aus denen Texturen entstehen. (wird von game.c eingebunden) */

typedef struct { int w, h; unsigned int *px; } Gfx;        /* Pixel als RGBA-Bytes: R | G<<8 | B<<16 | A<<24 */

#define GC(r, g, b)      ((unsigned int)(((r) & 255) | (((g) & 255) << 8) | (((b) & 255) << 16)))
#define GFX_R(c) ((int)((c) & 255))
#define GFX_G(c) ((int)(((c) >> 8) & 255))
#define GFX_B(c) ((int)(((c) >> 16) & 255))

static Gfx GfxNew(int w, int h) {
    Gfx g; g.w = w; g.h = h; g.px = (unsigned int *)calloc((size_t)w * h, 4);
    return g;
}
static void GfxFree(Gfx *g) { free(g->px); g->px = NULL; }
/* Entwicklungshilfe: PANOPTYCUS_GFXDUMP=<Ordner> schreibt jede erzeugte Grafik als .ppm (auf grauem Grund) */
static void GfxDump(const Gfx *g) {
    static int n = 0;
    const char *dir = getenv("PANOPTYCUS_GFXDUMP");
    if (!dir) return;
    char path[512]; snprintf(path, sizeof path, "%s/g%02d.ppm", dir, n++);
    FILE *f = fopen(path, "wb"); if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", g->w, g->h);
    for (int i = 0; i < g->w * g->h; i++) {
        unsigned int p = g->px[i]; double a = ((p >> 24) & 255) / 255.0;
        unsigned char rgb[3] = { (unsigned char)(GFX_R(p) * a + 110 * (1 - a)), (unsigned char)(GFX_G(p) * a + 140 * (1 - a)), (unsigned char)(GFX_B(p) * a + 110 * (1 - a)) };
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}
static int GfxToImage(Gfx *g) { GfxDump(g); int id = CreateImageFromPixels(g->w, g->h, g->px); GfxFree(g); return id; }

/* Farbe c (nur RGB) mit Deckkraft a (0..1) über den Pixel legen */
static void GfxBlend(Gfx *g, int x, int y, unsigned int c, double a) {
    if (x < 0 || y < 0 || x >= g->w || y >= g->h || a <= 0) return;
    if (a > 1) a = 1;
    unsigned int d = g->px[y * g->w + x];
    double da = ((d >> 24) & 255) / 255.0;
    double oa = a + da * (1 - a);
    if (oa <= 0) return;
    double r = (GFX_R(c) * a + GFX_R(d) * da * (1 - a)) / oa;
    double gg = (GFX_G(c) * a + GFX_G(d) * da * (1 - a)) / oa;
    double b = (GFX_B(c) * a + GFX_B(d) * da * (1 - a)) / oa;
    g->px[y * g->w + x] = GC((int)(r + 0.5), (int)(gg + 0.5), (int)(b + 0.5)) | ((unsigned int)(oa * 255 + 0.5) << 24);
}
static double GfxCov(double d) { double a = 0.5 - d; return a < 0 ? 0 : a > 1 ? 1 : a; }   /* Kantenabdeckung aus Abstand (Pixel) */

static void GfxFill(Gfx *g, unsigned int c, int a) {
    for (int i = 0; i < g->w * g->h; i++) g->px[i] = c | ((unsigned int)a << 24);
}

/* Farbverlauf-Hilfe: t = 0..1 zwischen zwei Farben */
static unsigned int GfxMix(unsigned int a, unsigned int b, double t) {
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    return GC((int)(GFX_R(a) + (GFX_R(b) - GFX_R(a)) * t), (int)(GFX_G(a) + (GFX_G(b) - GFX_G(a)) * t), (int)(GFX_B(a) + (GFX_B(b) - GFX_B(a)) * t));
}

/* Ellipse; shade > 0: Verlauf von hell (oben links) nach dunkel */
static void GfxEllipseS(Gfx *g, double cx, double cy, double rx, double ry, unsigned int c, unsigned int c2, double alpha) {
    int x0 = (int)(cx - rx - 2), x1 = (int)(cx + rx + 2), y0 = (int)(cy - ry - 2), y1 = (int)(cy + ry + 2);
    double rm = rx < ry ? rx : ry;
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
        double dx = (x + 0.5 - cx) / rx, dy = (y + 0.5 - cy) / ry;
        double d = (sqrt(dx * dx + dy * dy) - 1.0) * rm;
        double cv = GfxCov(d);
        if (cv <= 0) continue;
        double t = (dx * 0.5 + dy * 0.8 + 1.0) / 2.0;
        GfxBlend(g, x, y, c == c2 ? c : GfxMix(c, c2, t), cv * alpha);
    }
}
static void GfxEllipse(Gfx *g, double cx, double cy, double rx, double ry, unsigned int c, double alpha) { GfxEllipseS(g, cx, cy, rx, ry, c, c, alpha); }
static void GfxCircle(Gfx *g, double cx, double cy, double r, unsigned int c, double alpha) { GfxEllipseS(g, cx, cy, r, r, c, c, alpha); }
/* Ellipse mit schwarzem Rand (Strichstärke o) */
static void GfxEllipseO(Gfx *g, double cx, double cy, double rx, double ry, double o, unsigned int c, unsigned int c2) {
    GfxEllipse(g, cx, cy, rx + o, ry + o, 0, 1);
    GfxEllipseS(g, cx, cy, rx, ry, c, c2, 1);
}
static void GfxRing(Gfx *g, double cx, double cy, double rx, double ry, double th, unsigned int c, double alpha) {
    int x0 = (int)(cx - rx - th - 2), x1 = (int)(cx + rx + th + 2), y0 = (int)(cy - ry - th - 2), y1 = (int)(cy + ry + th + 2);
    double rm = rx < ry ? rx : ry;
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
        double dx = (x + 0.5 - cx) / rx, dy = (y + 0.5 - cy) / ry;
        double d = fabs(sqrt(dx * dx + dy * dy) - 1.0) * rm - th / 2;
        GfxBlend(g, x, y, c, GfxCov(d) * alpha);
    }
}
/* Strecke mit runden Enden, Radius r0 -> r1 */
static void GfxCapsule(Gfx *g, double x0, double y0, double x1, double y1, double r0, double r1, unsigned int c, double alpha) {
    double rm = r0 > r1 ? r0 : r1;
    int ax = (int)(fmin(x0, x1) - rm - 2), bx = (int)(fmax(x0, x1) + rm + 2), ay = (int)(fmin(y0, y1) - rm - 2), by = (int)(fmax(y0, y1) + rm + 2);
    double vx = x1 - x0, vy = y1 - y0, l2 = vx * vx + vy * vy;
    for (int y = ay; y <= by; y++) for (int x = ax; x <= bx; x++) {
        double px = x + 0.5 - x0, py = y + 0.5 - y0;
        double t = l2 > 0 ? (px * vx + py * vy) / l2 : 0; if (t < 0) t = 0; if (t > 1) t = 1;
        double dx = px - vx * t, dy = py - vy * t;
        double d = sqrt(dx * dx + dy * dy) - (r0 + (r1 - r0) * t);
        GfxBlend(g, x, y, c, GfxCov(d) * alpha);
    }
}
static void GfxLine(Gfx *g, double x0, double y0, double x1, double y1, double w, unsigned int c) { GfxCapsule(g, x0, y0, x1, y1, w / 2, w / 2, c, 1); }

static void GfxRRect(Gfx *g, double x0, double y0, double x1, double y1, double r, unsigned int c, double alpha) {
    double cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, hx = (x1 - x0) / 2 - r, hy = (y1 - y0) / 2 - r;
    for (int y = (int)y0 - 2; y <= (int)y1 + 2; y++) for (int x = (int)x0 - 2; x <= (int)x1 + 2; x++) {
        double qx = fabs(x + 0.5 - cx) - hx, qy = fabs(y + 0.5 - cy) - hy;
        double ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
        double d = sqrt(ox * ox + oy * oy) + fmin(fmax(qx, qy), 0) - r;
        GfxBlend(g, x, y, c, GfxCov(d) * alpha);
    }
}

/* Polygon (gerade-ungerade-Regel) mit 3x3-Überabtastung */
static void GfxPoly(Gfx *g, const double *pt, int n, unsigned int c, double alpha) {
    double minx = 1e9, maxx = -1e9, miny = 1e9, maxy = -1e9;
    for (int i = 0; i < n; i++) { minx = fmin(minx, pt[2 * i]); maxx = fmax(maxx, pt[2 * i]); miny = fmin(miny, pt[2 * i + 1]); maxy = fmax(maxy, pt[2 * i + 1]); }
    for (int y = (int)miny - 1; y <= (int)maxy + 1; y++) for (int x = (int)minx - 1; x <= (int)maxx + 1; x++) {
        int hit = 0;
        for (int sy = 0; sy < 3; sy++) for (int sx = 0; sx < 3; sx++) {
            double px = x + (sx + 0.5) / 3, py = y + (sy + 0.5) / 3; int in = 0;
            for (int i = 0, j = n - 1; i < n; j = i++) {
                double xi = pt[2 * i], yi = pt[2 * i + 1], xj = pt[2 * j], yj = pt[2 * j + 1];
                if (((yi > py) != (yj > py)) && (px < (xj - xi) * (py - yi) / (yj - yi) + xi)) in = !in;
            }
            hit += in;
        }
        if (hit) GfxBlend(g, x, y, c, alpha * hit / 9.0);
    }
}

/* Blatt/Feder von (x0,y0) nach (x1,y1): spitz zulaufend, Breite w; mit Rand */
static void GfxLeaf(Gfx *g, double x0, double y0, double x1, double y1, double w, unsigned int c, unsigned int edge) {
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

/* einfaches, wiederholbares Hash-Rauschen (für Texturen) */
static unsigned int GfxHash(unsigned int a, unsigned int b) {
    unsigned int h = a * 374761393u + b * 668265263u; h = (h ^ (h >> 13)) * 1274126177u; return h ^ (h >> 16);
}
static double GfxRnd(unsigned int a, unsigned int b) { return (GfxHash(a, b) & 0xFFFFFF) / 16777216.0; }

/* ================================================================== */
/* Heldenköpfe (Draufsicht, 256x256; die Nase liegt im Mittelpunkt,    */
/* der Kopf darunter; Blick nach oben)                                 */
/* ================================================================== */

#define SKIN1 GC(255, 226, 196)
#define SKIN2 GC(222, 178, 140)

static void HeadBase(Gfx *g, int eyes) {
    GfxEllipseO(g, 62, 192, 6, 12, 2.5, SKIN1, SKIN2);       /* Ohren */
    GfxEllipseO(g, 194, 192, 6, 12, 2.5, SKIN1, SKIN2);
    GfxEllipseO(g, 128, 192, 64, 58, 4, SKIN1, SKIN2);       /* Kopf */
    if (eyes) for (int s = -1; s <= 1; s += 2) {
        GfxEllipseO(g, 128 + s * 25, 154, 11, 7, 2.5, GC(255, 255, 255), GC(235, 235, 235));
        GfxCircle(g, 128 + s * 25 + s * 1.5, 155, 4.5, GC(20, 20, 30), 1);
    }
}

static void HeadClass(Gfx *g, int cls) {
    switch (cls) {
    case CLASS_Knight:
        HeadBase(g, 0);
        GfxLine(g, 128, 176, 128, 250, 22, 0); GfxLine(g, 128, 176, 128, 250, 15, GC(200, 36, 36));         /* Helmbusch */
        GfxEllipseO(g, 128, 196, 62, 56, 4, GC(176, 182, 194), GC(92, 98, 112));
        GfxRRect(g, 84, 148, 172, 162, 6, GC(14, 14, 20), 1);                                               /* Visierschlitz */
        for (int s = -1; s <= 1; s += 2) GfxCircle(g, 128 + s * 25, 155, 3.5, GC(255, 244, 200), 1);
        GfxLine(g, 128, 168, 128, 244, 4, GC(60, 66, 80)); GfxLine(g, 96, 188, 96, 240, 2, GC(230, 235, 245));
        GfxLine(g, 128, 168, 128, 244, 11, GC(204, 44, 44)); GfxLine(g, 128, 170, 128, 242, 3, GC(255, 120, 110));
        break;
    case CLASS_Mage:
        HeadBase(g, 1);
        GfxEllipseO(g, 128, 208, 70, 46, 4, GC(88, 72, 190), GC(36, 28, 110));                              /* Hutkrempe */
        GfxEllipseO(g, 128, 208, 36, 28, 3, GC(126, 104, 226), GC(58, 44, 150));                            /* Spitze von oben */
        GfxRing(g, 128, 208, 36, 28, 7, GC(240, 200, 70), 1);                                               /* Band */
        GfxCircle(g, 128, 208, 6, GC(250, 230, 120), 1);
        for (int k = 0; k < 5; k++) { double a = k * 1.2566 - 1.5708; GfxLine(g, 128, 208, 128 + cos(a) * 14, 208 + sin(a) * 14, 3, GC(250, 230, 120)); }
        break;
    case CLASS_Archer:
        HeadBase(g, 1);
        GfxEllipseO(g, 128, 218, 66, 42, 4, GC(94, 156, 74), GC(46, 90, 44));                               /* Kapuze */
        GfxLine(g, 128, 190, 128, 258, 3, GC(34, 70, 34));
        GfxCapsule(g, 176, 196, 212, 244, 5, 2, 0, 1); GfxCapsule(g, 176, 196, 212, 244, 3.5, 1.2, GC(220, 60, 50), 1);   /* Feder */
        for (int k = 0; k < 4; k++) GfxLine(g, 180 + k * 8, 202 + k * 11, 192 + k * 8, 200 + k * 11, 2, GC(255, 255, 255));
        break;
    case CLASS_Warrior:
        HeadBase(g, 1);
        for (int s = -1; s <= 1; s += 2) {                                                                  /* Hörner */
            double h[16] = { 128 + s * 62, 196, 128 + s * 98, 190, 128 + s * 112, 160, 128 + s * 104, 138,
                             128 + s * 88, 172, 128 + s * 70, 176, 128 + s * 60, 180, 128 + s * 62, 196 };
            GfxPoly(g, h, 8, 0, 1);
            double h2[16]; for (int i = 0; i < 8; i++) { h2[2 * i] = 128 + (h[2 * i] - 128) * 0.96; h2[2 * i + 1] = h[2 * i + 1] + (i > 2 && i < 6 ? 1.5 : 0); }
            GfxPoly(g, h2, 8, GC(238, 230, 205), 1);
        }
        GfxEllipseO(g, 128, 210, 58, 44, 4, GC(212, 150, 66), GC(120, 78, 30));                             /* Helmkappe */
        GfxLine(g, 70, 178, 186, 178, 12, 0); GfxLine(g, 72, 178, 184, 178, 7, GC(200, 50, 40));            /* Stirnband */
        GfxLine(g, 128, 186, 128, 252, 3, GC(90, 56, 20));
        break;
    case CLASS_Assassin:
        HeadBase(g, 0);
        GfxEllipseO(g, 128, 202, 64, 54, 4, GC(58, 58, 74), GC(20, 20, 30));                                /* Kapuze */
        GfxRRect(g, 80, 144, 176, 168, 10, GC(238, 200, 166), 1);                                           /* Augenschlitz */
        for (int s = -1; s <= 1; s += 2) { GfxEllipseO(g, 128 + s * 25, 156, 11, 5.5, 2, GC(255, 255, 255), GC(240, 240, 240)); GfxCircle(g, 128 + s * 25, 156, 4, GC(200, 20, 30), 1); }
        GfxLine(g, 128, 170, 128, 252, 3, GC(10, 10, 16));
        GfxCapsule(g, 150, 214, 190, 250, 7, 3, GC(150, 30, 40), 1);                                        /* Schalende */
        break;
    case CLASS_Shaman:
        HeadBase(g, 1);
        for (int s = -1; s <= 1; s += 2) { GfxLine(g, 128 + s * 36, 164, 128 + s * 22, 176, 4, GC(250, 250, 250)); GfxLine(g, 128 + s * 40, 172, 128 + s * 26, 184, 4, GC(250, 250, 250)); }
        for (int k = 0; k < 9; k++) {                                                                       /* Federschmuck auf dem Hinterkopf */
            double a = 3.14159 * (0.10 + 0.80 * k / 8.0), l = 54 + (k % 2) * 4;
            unsigned int col[3] = { GC(40, 190, 170), GC(235, 90, 60), GC(250, 210, 70) };
            GfxLeaf(g, 128, 190, 128 + cos(a) * l * 1.15, 190 + sin(a) * l, 22, col[k % 3], GC(20, 40, 40));
        }
        GfxEllipseO(g, 128, 196, 22, 12, 3, GC(240, 232, 210), GC(190, 180, 150));                          /* Knochenband */
        break;
    case CLASS_Priest:
    default:
        GfxRing(g, 128, 192, 74, 66, 9, GC(255, 214, 80), 0.55);                                            /* Heiligenschein */
        GfxRing(g, 128, 192, 74, 66, 4, GC(255, 238, 150), 1);
        HeadBase(g, 1);
        GfxEllipseO(g, 128, 212, 56, 42, 4, GC(255, 252, 240), GC(214, 208, 190));                          /* Kappe */
        GfxRRect(g, 120, 190, 136, 244, 3, GC(240, 190, 60), 1); GfxRRect(g, 100, 208, 156, 222, 3, GC(240, 190, 60), 1);
        break;
    }
}

/* ================================================================== */
/* weitere Sprites                                                     */
/* ================================================================== */

static int GenHand(int mirror) {
    Gfx g = GfxNew(64, 64);
    double cx = mirror ? 33 : 32, s = mirror ? -1 : 1;
    GfxEllipseO(&g, cx, 33, 15, 13, 3, GC(255, 255, 255), GC(236, 230, 226));
    for (int k = 0; k < 4; k++) {                                                                           /* Finger */
        double fx = cx + s * (-12 + k * 7.5);
        GfxCapsule(&g, fx, 22, fx + s * (k - 1.5) * 0.8, 16 + (k == 0 || k == 3 ? 2 : 0), 3.9, 3.9, 0, 1);
        GfxCapsule(&g, fx, 22, fx + s * (k - 1.5) * 0.8, 16 + (k == 0 || k == 3 ? 2 : 0), 2.4, 2.4, GC(255, 255, 255), 1);
    }
    GfxEllipse(&g, cx, 33, 13, 11, GC(255, 255, 255), 1);
    GfxLine(&g, cx - 10, 26, cx + 10, 26, 1.6, GC(120, 110, 105));
    return GfxToImage(&g);
}

static int GenWing(int right) {
    Gfx g = GfxNew(512, 512);
    unsigned int edge = GC(70, 70, 80), w1 = GC(255, 255, 255), w2 = GC(226, 228, 238);
    double bx = 236, by = 292;
    for (int row = 0; row < 2; row++)
        for (int i = 0; i < 7; i++) {
            double a = (108 + i * 10.7) * 3.14159265 / 180.0, l = row == 0 ? 205 + (i % 2) * 14 : 120 + (i % 3) * 6;
            if (row == 1) a = (100 + i * 11.5) * 3.14159265 / 180.0;
            GfxLeaf(&g, bx, by, bx + cos(a) * l, by + sin(a) * l, row == 0 ? 54 : 40, row == 0 ? w2 : w1, edge);
            GfxLine(&g, bx, by, bx + cos(a) * l * 0.92, by + sin(a) * l * 0.92, 2.2, GC(190, 192, 205));
        }
    GfxCircle(&g, bx, by, 14, GC(255, 255, 255), 1);
    if (right) for (int y = 0; y < 512; y++) for (int x = 0; x < 256; x++) { unsigned int t = g.px[y * 512 + x]; g.px[y * 512 + x] = g.px[y * 512 + 511 - x]; g.px[y * 512 + 511 - x] = t; }
    return GfxToImage(&g);
}

static int GenArrow(void) {
    Gfx g = GfxNew(512, 512);
    GfxLine(&g, 255, 258, 255, 378, 3.2, GC(40, 40, 46));
    double tip[6] = { 255, 246, 249, 262, 261, 262 };
    GfxPoly(&g, tip, 3, GC(120, 124, 132), 1);
    for (int k = 0; k < 3; k++) { double y = 354 + k * 9; GfxLine(&g, 255, y, 248, y - 9, 2.2, GC(30, 30, 36)); GfxLine(&g, 255, y, 262, y - 9, 2.2, GC(30, 30, 36)); }
    return GfxToImage(&g);
}
static int GenArcArrow(void) {
    Gfx g = GfxNew(512, 512);
    GfxCapsule(&g, 256, 255, 256, 278, 4, 1.5, GC(0, 255, 255), 1);
    GfxCapsule(&g, 256, 255, 256, 278, 2, 0.7, GC(210, 255, 255), 1);
    return GfxToImage(&g);
}
static int GenTarget(void) {
    Gfx g = GfxNew(32, 32);
    GfxRing(&g, 16, 16, 14, 14, 2.4, GC(255, 0, 0), 1);
    return GfxToImage(&g);
}

static void Chevrons(Gfx *g, unsigned int c) {
    for (int k = 0; k < 2; k++) {
        double ox = 28 + k * 100;
        double p[12] = { ox, 28, ox + 36, 28, ox + 100, 128, ox + 36, 228, ox, 228, ox + 64, 128 };
        GfxPoly(g, p, 6, c, 1);
    }
}
static int GenAutopilot(int on) {
    Gfx g = GfxNew(256, 256);
    GfxFill(&g, on ? GC(255, 128, 0) : GC(94, 47, 0), 255);
    Chevrons(&g, on ? GC(192, 192, 192) : GC(60, 60, 60));
    return GfxToImage(&g);
}
static int GenTiled(int full) {
    Gfx g = GfxNew(256, 256);
    GfxFill(&g, GC(255, 185, 152), 255);
    unsigned int c = GC(192, 192, 192);
    if (!full) { GfxRRect(&g, 14, 14, 122, 122, 2, c, 1); GfxRRect(&g, 134, 14, 242, 122, 2, c, 1); GfxRRect(&g, 14, 134, 122, 242, 2, c, 1); GfxRRect(&g, 134, 134, 242, 242, 2, c, 1); }
    else for (int sx = 0; sx < 2; sx++) for (int sy = 0; sy < 2; sy++) {
        double x = sx ? 242 : 14, y = sy ? 242 : 14, dx = sx ? -1 : 1, dy = sy ? -1 : 1;
        GfxLine(&g, x, y, x + dx * 80, y, 14, c); GfxLine(&g, x, y, x, y + dy * 80, 14, c);
    }
    return GfxToImage(&g);
}

/* Fertigkeiten-Symbole: weißer Grund, schwarze Zeichnung */
static int GenSkill(int kind) {
    Gfx g = GfxNew(256, 256);
    switch (kind) {
    case 0: /* Fächer (5) */
        GfxFill(&g, GC(255, 255, 255), 255);
        for (int k = 0; k < 5; k++) { double a = -2.0 + k * 0.5 + 0.0; GfxCapsule(&g, 128, 200, 128 + sin(a * 0.9 + 0.1) * 100, 200 - cos(a * 0.9 + 0.1) * 160, 6, 4, GC(0, 0, 0), 1); }
        GfxCircle(&g, 128, 200, 26, GC(0, 0, 0), 1);
        break;
    case 1: /* Kreis */
        GfxFill(&g, GC(255, 255, 255), 255);
        GfxRing(&g, 128, 128, 90, 92, 14, GC(0, 0, 0), 1);
        break;
    case 2: /* Spray: Punktewolke */
        GfxFill(&g, GC(255, 255, 255), 255);
        for (int y = 0; y < 256; y++) for (int x = 0; x < 256; x++) {
            double d = hypot(x - 100, y - 128) / 110.0; if (d > 1) continue;
            if (GfxRnd(x, y) < pow(1 - d, 1.6) * 0.9) g.px[y * 256 + x] = GC(0, 0, 0) | 0xFF000000u;
        }
        break;
    default: /* Schrotflinte */
        GfxFill(&g, GC(255, 255, 255), 255);
        GfxRRect(&g, 24, 94, 160, 104, 2, GC(0, 0, 0), 1); GfxRRect(&g, 26, 96, 158, 102, 1, GC(255, 255, 255), 1);
        GfxRRect(&g, 24, 106, 160, 116, 2, GC(0, 0, 0), 1); GfxRRect(&g, 26, 108, 158, 114, 1, GC(255, 255, 255), 1);
        double st[14] = { 158, 94, 190, 96, 224, 118, 238, 140, 222, 142, 190, 124, 158, 120 };
        GfxPoly(&g, st, 7, GC(0, 0, 0), 1);
        break;
    }
    return GfxToImage(&g);
}

/* Teufelsgesicht des Standard-Monsters */
static int GenHumanMonster(void) {
    Gfx g = GfxNew(128, 128);
    for (int s = -1; s <= 1; s += 2) {
        double h[6] = { 64 + s * 40, 30, 64 + s * 62, 4, 64 + s * 52, 44 };
        GfxPoly(&g, h, 3, 0, 1);
        double h2[6] = { 64 + s * 41, 32, 64 + s * 58, 11, 64 + s * 51, 42 };
        GfxPoly(&g, h2, 3, GC(255, 255, 255), 1);
    }
    GfxEllipseO(&g, 64, 66, 54, 52, 4, GC(255, 255, 255), GC(238, 238, 244));
    for (int s = -1; s <= 1; s += 2) { GfxEllipseO(&g, 64 + s * 27, 54, 14, 7, 2, GC(255, 0, 0), GC(200, 0, 0)); }
    GfxLine(&g, 30, 96, 98, 96, 4, 0); GfxLine(&g, 40, 96, 42, 112, 4, 0); GfxLine(&g, 88, 96, 86, 112, 4, 0);
    GfxLine(&g, 41, 98, 41, 108, 2, GC(255, 255, 255)); GfxLine(&g, 87, 98, 87, 108, 2, GC(255, 255, 255));
    return GfxToImage(&g);
}

/* Dunkle Vignette für die Heldenansicht (1920x1080, in halber Auflösung erzeugt und gestreckt) */
static int GenHeroBG(void) {
    Gfx g = GfxNew(480, 270);
    for (int y = 0; y < 270; y++) for (int x = 0; x < 480; x++) {
        double dx = (x - 240) / 240.0, dy = (y - 135) / 135.0, d = sqrt(dx * dx + dy * dy) / 1.2; if (d > 1) d = 1;
        double t = d * d;
        g.px[y * 480 + x] = GC((int)(4 + 47 * t), (int)(3 + 35 * t), (int)(1 + 26 * t)) | 0xFF000000u;
    }
    return GfxToImage(&g);
}

/* Glimmer-Textur (weiche Scheibe), bisher in render.c */

/* Schrift-Atlas entpacken */
static int GenFontAtlas(void) {
    #include "font_atlas.inc"
    Gfx g = GfxNew(UIFONT_ATLAS_W, UIFONT_ATLAS_H);
    size_t total = (size_t)UIFONT_ATLAS_W * UIFONT_ATLAS_H, pos = 0;
    for (size_t i = 0; i + 1 < sizeof UiFontAtlasRle && pos < total; i += 2)
        for (int k = 0; k < UiFontAtlasRle[i + 1] && pos < total; k++) g.px[pos++] = 0x00FFFFFFu | ((unsigned int)UiFontAtlasRle[i] << 24);
    return GfxToImage(&g);
}
