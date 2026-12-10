/* Effekt-Texturen (Screen-Blending) und Skill-Icons - alles zur Laufzeit erzeugt (wird von game.c eingebunden).
 *
 * Effekt-Texturen sind Helligkeitskarten: schwarz = keine Wirkung, weiß = volle Farbe. Sie werden mit
 * DrawImageScreen() gezeichnet (aus = neu + alt * (1 - neu)), Überlagerungen mehrerer Effekte bleiben dadurch hübsch. */

static int Fx_glow, Fx_ring, Fx_circle, Fx_slash, Fx_star, Fx_bolt, Fx_cloud, Fx_pillar, Fx_cross, Fx_aura, Fx_streak, Fx_ember;
static int Tex_skillIcon[CLASS_COUNT * SKILLS_PER_CLASS];

typedef double (*FxFn)(double u, double v);

static int FxMake(int w, int h, FxFn fn) {
    unsigned *px = (unsigned *)malloc((size_t)w * h * 4);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        double u = ((x + 0.5) / w) * 2 - 1, v = ((y + 0.5) / h) * 2 - 1;
        double a = fn(u, v);
        if (a < 0) a = 0;
        if (a > 1) a = 1;
        unsigned c = (unsigned)(a * 255 + 0.5);
        px[y * w + x] = 0xFF000000u | c | (c << 8) | (c << 16);
    }
    int id = CreateImageFromPixels(w, h, px);
    free(px);
    return id;
}

static double FxBand(double d, double c, double w) { double t = (d - c) / w; return exp(-t * t); }
static double FxSegDist(double px, double py, double ax, double ay, double bx, double by) {
    double dx = bx - ax, dy = by - ay, t = ((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy);
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    return hypot(px - (ax + dx * t), py - (ay + dy * t));
}

static double FxGlowF(double u, double v) { double d = hypot(u, v), t = 1 - d; if (t <= 0) return 0; return fmin(1.0, t * t * (0.45 + 1.1 * t)); }
static double FxRingF(double u, double v) {
    double d = hypot(u, v);
    double r = FxBand(d, 0.80, 0.055) + 0.35 * FxBand(d, 0.72, 0.10);
    if (d < 0.8) r += 0.18 * (d / 0.8) * (d / 0.8);
    if (d > 0.9) r *= fmax(0, 1 - (d - 0.9) * 10);
    return r;
}
static double FxCircleF(double u, double v) {
    double d = hypot(u, v), a = atan2(v, u), r = 0;
    r += 1.0 * FxBand(d, 0.95, 0.012) + 0.7 * FxBand(d, 0.90, 0.008) + 0.9 * FxBand(d, 0.62, 0.012) + 0.5 * FxBand(d, 0.30, 0.010);
    /* Rune: Striche zwischen den äußeren Ringen */
    double ta = fmod(a + 3.14159265, 6.2831853 / 36.0) / (6.2831853 / 36.0);
    if (d > 0.905 && d < 0.945 && ta > 0.35 && ta < 0.65) r += 0.85;
    double ta2 = fmod(a + 3.14159265, 6.2831853 / 12.0) / (6.2831853 / 12.0);
    if (d > 0.64 && d < 0.88 && ta2 > 0.46 && ta2 < 0.54) r += 0.35;
    /* Hexagramm: zwei Dreiecke */
    for (int t = 0; t < 2; t++) for (int k = 0; k < 3; k++) {
        double a0 = t * 3.14159265 / 3 - 3.14159265 / 2 + k * 2.0943951, a1 = a0 + 2.0943951;
        double dd = FxSegDist(u, v, cos(a0) * 0.62, sin(a0) * 0.62, cos(a1) * 0.62, sin(a1) * 0.62);
        r += 0.8 * exp(-(dd / 0.011) * (dd / 0.011));
    }
    for (int k = 0; k < 6; k++) { double a0 = k * 1.0471976 - 1.5707963; r += 0.9 * exp(-(hypot(u - cos(a0) * 0.62, v - sin(a0) * 0.62) / 0.035) * (hypot(u - cos(a0) * 0.62, v - sin(a0) * 0.62) / 0.035)); }
    r += 0.16 * (1 - d) * (d < 1);                     /* schwacher Schimmer in der Fläche */
    r += 0.35 * exp(-d * d / 0.012);                   /* Zentrum */
    return r;
}
static double FxSlashF(double u, double v) {           /* Halbmond-Hieb, Mitte oben; Hero im Mittelpunkt */
    double d = hypot(u, v), th = atan2(u, -v);         /* 0 = oben */
    double half = 1.05;                                /* ca. 60 Grad je Seite */
    if (fabs(th) > half) return 0;
    double k = cos(th / half * 1.5707963);
    double band = FxBand(d, 0.84, 0.05 + 0.10 * k) * k;
    double haze = (d < 0.84 && d > 0.3) ? 0.30 * k * (d - 0.3) / 0.54 : 0;
    return band * 1.2 + haze;
}
static double FxStarF(double u, double v) {
    double d = hypot(u, v), ax = fabs(u), ay = fabs(v);
    double r = 0.9 * exp(-d * d / 0.015);
    r += 0.9 * exp(-(ay / 0.025) * (ay / 0.025)) * fmax(0, 1 - ax) * fmax(0, 1 - ax);
    r += 0.9 * exp(-(ax / 0.025) * (ax / 0.025)) * fmax(0, 1 - ay) * fmax(0, 1 - ay);
    double dx = fabs(u + v) * 0.7071, dy = fabs(u - v) * 0.7071;
    r += 0.4 * exp(-(dx / 0.02) * (dx / 0.02)) * fmax(0, 1 - d) + 0.4 * exp(-(dy / 0.02) * (dy / 0.02)) * fmax(0, 1 - d);
    return r;
}
static double FxBoltF(double u, double v) {            /* waagerechtes Blitzsegment */
    double ax = fabs(u), ay = fabs(v);
    double e = ax > 0.85 ? fmax(0, 1 - (ax - 0.85) / 0.15) : 1;
    return e * (exp(-(ay / 0.10) * (ay / 0.10)) * 0.55 + exp(-(ay / 0.035) * (ay / 0.035)) * 0.9);
}
static double FxCloudF(double u, double v) {
    double d = hypot(u, v), r = 0;
    static const double bx[9] = { 0, 0.35, -0.38, 0.1, -0.15, 0.5, -0.55, 0.3, -0.25 }, by[9] = { 0, 0.1, 0.05, 0.42, -0.4, -0.3, -0.2, -0.5, 0.5 }, br[9] = { 0.5, 0.34, 0.36, 0.3, 0.3, 0.25, 0.25, 0.22, 0.24 };
    for (int i = 0; i < 9; i++) { double dd = hypot(u - bx[i], v - by[i]) / br[i]; if (dd < 1) r += (1 - dd) * (1 - dd) * 0.55; }
    return r * fmax(0, 1 - d * d * 0.9);
}
static double FxPillarF(double u, double v) {          /* senkrechter Lichtstrahl */
    double ax = fabs(u), e = fmax(0, 1 - fabs(v) * fabs(v));
    return e * (exp(-(ax / 0.12) * (ax / 0.12)) * 0.6 + exp(-(ax / 0.04) * (ax / 0.04)) * 0.9);
}
static double FxCrossF(double u, double v) {
    double ax = fabs(u), ay = fabs(v), r = 0;
    double bar1 = (ax < 0.16 && ay < 0.62) ? 1 : 0, bar2 = (ay < 0.16 && ax < 0.62) ? 1 : 0;
    r = (bar1 || bar2) ? 0.95 : 0;
    double d = hypot(u, v);
    r += 0.35 * exp(-d * d / 0.18);
    return r;
}
static double FxAuraF(double u, double v) {
    double d = hypot(u, v);
    double r = 0.75 * FxBand(d, 0.86, 0.045) + 0.3 * FxBand(d, 0.80, 0.12);
    if (d < 0.86) r += 0.22 * pow(d / 0.86, 3);
    if (d > 0.93) r *= fmax(0, 1 - (d - 0.93) * 14);
    return r;
}
static double FxStreakF(double u, double v) {          /* Spur nach links, Spitze rechts */
    double t = (1 - u) / 2, w = 0.12 + 0.55 * (1 - t), ay = fabs(v);
    double e = fmax(0, 1 - ay / w);
    return e * e * (1 - t) * (u > 0.85 ? fmax(0, 1 - (u - 0.85) / 0.15) : 1) * 1.1;
}
static double FxEmberF(double u, double v) { double d = hypot(u, v); return exp(-d * d / 0.06) * (d < 1); }

/* ---------------------------------------------------------------- */
/* Skill-Icons (128x128, farbig, mit dunkler Kontur)                  */
/* ---------------------------------------------------------------- */

#define IK GC(30, 22, 18)
static void IcLn(Gfx *g, double x0, double y0, double x1, double y1, double w, unsigned c) { GfxLine(g, x0, y0, x1, y1, w + 5, IK); GfxLine(g, x0, y0, x1, y1, w, c); }
static void IcOrb(Gfx *g, double x, double y, double r, unsigned c) {
    GfxCircle(g, x, y, r + 2.5, IK, 1); GfxCircle(g, x, y, r, c, 1);
    GfxCircle(g, x - r * 0.3, y - r * 0.3, r * 0.45, GfxMix(c, GC(255, 255, 255), 0.6), 0.9);
}
static void IcPoly(Gfx *g, const double *p, int n, unsigned c) {
    for (int i = 0; i < n; i++) { int j = (i + 1) % n; GfxLine(g, p[i * 2], p[i * 2 + 1], p[j * 2], p[j * 2 + 1], 5, IK); }
    GfxPoly(g, p, n, c, 1);
}
static void IcArrow(Gfx *g, double x, double y, double ang, double len, unsigned c) {   /* Pfeil von (x,y) in Richtung ang (Grad, 0 = oben) */
    double r = ang * 3.14159265 / 180, dx = sin(r), dy = -cos(r), nx = -dy, ny = dx;
    double tx = x + dx * len, ty = y + dy * len;
    IcLn(g, x, y, tx, ty, 3.5, GC(150, 110, 70));
    double hp[6] = { tx + dx * 9, ty + dy * 9, tx - dx * 5 + nx * 7, ty - dy * 5 + ny * 7, tx - dx * 5 - nx * 7, ty - dy * 5 - ny * 7 };
    IcPoly(g, hp, 3, c);
    double fp[6] = { x, y, x - dx * 9 + nx * 6, y - dy * 9 + ny * 6, x - dx * 9 - nx * 6, y - dy * 9 - ny * 6 };
    GfxPoly(g, fp, 3, GC(230, 230, 230), 1);
}
static void IcDagger(Gfx *g, double x, double y, double ang, double len, unsigned blade) {
    double r = ang * 3.14159265 / 180, dx = sin(r), dy = -cos(r);
    IcLn(g, x - dx * 8, y - dy * 8, x + dx * len, y + dy * len, 5, blade);
    IcLn(g, x - dx * 8 - dy * 7, y - dy * 8 + dx * 7, x - dx * 8 + dy * 7, y - dy * 8 - dx * 7, 4, GC(160, 110, 40));
    IcLn(g, x - dx * 8, y - dy * 8, x - dx * 18, y - dy * 18, 5, GC(90, 50, 30));
}
static void IcBolt(Gfx *g, double x0, double y0, double x1, double y1, double w, unsigned c) {
    double mx = (x0 + x1) / 2, my = (y0 + y1) / 2, nx = -(y1 - y0), ny = x1 - x0, l = hypot(nx, ny); nx /= l; ny /= l;
    double p[5][2] = { { x0, y0 }, { mx + nx * 12 - (x1 - x0) * 0.12, my + ny * 12 - (y1 - y0) * 0.12 }, { mx - nx * 6 + (x1 - x0) * 0.04, my - ny * 6 + (y1 - y0) * 0.04 }, { mx - nx * 12 + (x1 - x0) * 0.16, my - ny * 12 + (y1 - y0) * 0.16 }, { x1, y1 } };
    for (int i = 0; i < 4; i++) GfxLine(g, p[i][0], p[i][1], p[i + 1][0], p[i + 1][1], w + 5, IK);
    for (int i = 0; i < 4; i++) GfxLine(g, p[i][0], p[i][1], p[i + 1][0], p[i + 1][1], w, c);
    for (int i = 0; i < 4; i++) GfxLine(g, p[i][0], p[i][1], p[i + 1][0], p[i + 1][1], w * 0.35, GC(255, 255, 255));
}
static void IcCloud(Gfx *g, double x, double y, double s, unsigned c) {
    static const double ox[5] = { -0.9, -0.35, 0.3, 0.9, 0 }, oy[5] = { 0.2, -0.3, -0.2, 0.25, 0.3 }, rr[5] = { 0.55, 0.7, 0.65, 0.5, 0.75 };
    for (int i = 0; i < 5; i++) GfxCircle(g, x + ox[i] * s, y + oy[i] * s, rr[i] * s + 2.5, IK, 1);
    for (int i = 0; i < 5; i++) GfxCircle(g, x + ox[i] * s, y + oy[i] * s, rr[i] * s, c, 1);
    GfxCircle(g, x - 0.3 * s, y - 0.4 * s, 0.35 * s, GfxMix(c, GC(255, 255, 255), 0.45), 0.8);
}
static void IcCross(Gfx *g, double x, double y, double s, unsigned c) {
    double p[24] = { -0.3, -1, 0.3, -1, 0.3, -0.3, 1, -0.3, 1, 0.3, 0.3, 0.3, 0.3, 1, -0.3, 1, -0.3, 0.3, -1, 0.3, -1, -0.3, -0.3, -0.3 };
    for (int i = 0; i < 12; i++) { p[i * 2] = x + p[i * 2] * s; p[i * 2 + 1] = y + p[i * 2 + 1] * s; }
    IcPoly(g, p, 12, c);
}
static void IcStar(Gfx *g, double x, double y, double r1, double r2, int n, unsigned c) {
    double p[64];
    for (int i = 0; i < n * 2; i++) { double a = i * 3.14159265 / n - 1.5707963, r = i & 1 ? r2 : r1; p[i * 2] = x + cos(a) * r; p[i * 2 + 1] = y + sin(a) * r; }
    IcPoly(g, p, n * 2, c);
}
static void IcDrop(Gfx *g, double x, double y, double s, unsigned c) {
    GfxCircle(g, x, y + s * 0.3, s * 0.75 + 2.5, IK, 1);
    double t[6] = { x, y - s * 1.3, x - s * 0.7, y + s * 0.1, x + s * 0.7, y + s * 0.1 };
    GfxPoly(g, t, 3, IK, 1); GfxCircle(g, x, y + s * 0.3, s * 0.75, c, 1);
    double t2[6] = { x, y - s * 1.15, x - s * 0.62, y + s * 0.15, x + s * 0.62, y + s * 0.15 }; GfxPoly(g, t2, 3, c, 1);
    GfxCircle(g, x - s * 0.25, y + s * 0.2, s * 0.2, GC(255, 255, 255), 0.6);
}
static void IcShield(Gfx *g, double x, double y, double s, unsigned c, unsigned c2) {
    double q[10] = { x - s, y - s * 0.9, x + s, y - s * 0.9, x + s, y, x, y + s * 1.1, x - s, y };
    IcPoly(g, q, 5, c);
    double in[10] = { x - s * 0.7, y - s * 0.62, x + s * 0.7, y - s * 0.62, x + s * 0.7, y - s * 0.05, x, y + s * 0.78, x - s * 0.7, y - s * 0.05 };
    GfxPoly(g, in, 5, c2, 1);
    double sh[6] = { x - s * 0.7, y - s * 0.62, x - s * 0.05, y - s * 0.62, x - s * 0.7, y + s * 0.02 };
    GfxPoly(g, sh, 3, GfxMix(c2, GC(255, 255, 255), 0.5), 0.8);
}
static void IcRingArrows(Gfx *g, double cx, double cy, double r, int n, unsigned c, int dag) {
    for (int i = 0; i < n; i++) {
        double a = i * 360.0 / n, rr = a * 3.14159265 / 180;
        double x = cx + sin(rr) * r * 0.45, y = cy - cos(rr) * r * 0.45;
        if (dag) IcOrb(g, cx + sin(rr) * r, cy - cos(rr) * r, 6, c); else IcArrow(g, x, y, a, r * 0.65, c);
    }
}

static int GenSkillIcon(int id) {
    Gfx g = GfxNew(128, 128);
    int cls = id / SKILLS_PER_CLASS, i = id % SKILLS_PER_CLASS;
    const unsigned K_STEEL = GC(190, 200, 215), K_GOLD = GC(240, 190, 50), K_RED = GC(210, 50, 40), K_GRN = GC(90, 190, 60), K_PUR = GC(160, 90, 230), K_BLU = GC(80, 160, 240), K_WOOD = GC(150, 100, 60);
    switch (cls * 10 + i) {
    /* ---- Ritter ---- */
    case 0: IcShield(&g, 56, 70, 36, K_STEEL, GC(70, 110, 190)); GfxRing(&g, 70, 56, 52, 52, 8, GC(255, 255, 255), 0.0);
            IcLn(&g, 78, 18, 110, 52, 7, GC(255, 255, 255)); IcLn(&g, 88, 14, 118, 44, 4, GC(255, 220, 140)); break;
    case 1: for (int k = 0; k < 3; k++) { double a0 = k * 2.0944 + 0.3; for (int s = 0; s < 14; s++) { double a = a0 + s * 0.08; GfxCircle(&g, 64 + cos(a) * 44, 64 + sin(a) * 44, 4.5 - s * 0.1, IK, 1); } for (int s = 0; s < 14; s++) { double a = a0 + s * 0.08; GfxCircle(&g, 64 + cos(a) * 44, 64 + sin(a) * 44, 3.3 - s * 0.08, K_STEEL, 1); } }
            IcLn(&g, 64, 94, 64, 30, 9, K_STEEL); IcLn(&g, 46, 82, 82, 82, 6, K_GOLD); IcLn(&g, 64, 94, 64, 110, 7, K_WOOD); break;
    case 2: { double p[14] = { 20, 52, 72, 52, 72, 34, 112, 64, 72, 94, 72, 76, 20, 76 }; IcPoly(&g, p, 7, K_RED); IcLn(&g, 10, 40, 40, 40, 4, GC(255, 255, 255)); IcLn(&g, 4, 64, 30, 64, 4, GC(255, 255, 255)); IcLn(&g, 10, 88, 40, 88, 4, GC(255, 255, 255)); } break;
    case 3: IcShield(&g, 64, 62, 44, GC(110, 120, 135), GC(180, 190, 205)); IcStar(&g, 64, 56, 22, 10, 4, GC(255, 255, 255)); break;
    case 4: { double h[8] = { 22, 76, 36, 50, 78, 36, 96, 52 }; IcPoly(&g, h, 4, K_GOLD); GfxCircle(&g, 98, 36, 20, IK, 1); GfxCircle(&g, 98, 36, 16, GC(255, 230, 120), 1);
            for (int k = 1; k <= 3; k++) GfxRing(&g, 30, 84, 10 + k * 10, 10 + k * 10, 3.5, GC(255, 255, 255), 0.85); } break;
    case 5: IcLn(&g, 10, 70, 40, 62, 6, GC(80, 60, 45)); IcLn(&g, 40, 62, 62, 82, 6, GC(80, 60, 45)); IcLn(&g, 62, 82, 84, 56, 6, GC(80, 60, 45)); IcLn(&g, 84, 56, 118, 70, 6, GC(80, 60, 45));
            for (int k = 0; k < 5; k++) { double p[8] = { 20 + k * 20, 40 - (k % 2) * 14, 28 + k * 20, 30 - (k % 2) * 14, 36 + k * 20, 40 - (k % 2) * 14, 28 + k * 20, 48 - (k % 2) * 14 }; IcPoly(&g, p, 4, GC(150, 130, 110)); }
            GfxRRect(&g, 6, 96, 122, 106, 4, GC(120, 90, 60), 1); break;
    /* ---- Magier ---- */
    case 10: for (int k = 0; k < 5; k++) { double a = (-40 + k * 20) * 3.14159 / 180; IcLn(&g, 64, 108, 64 + sin(a) * 40, 108 - cos(a) * 40, 3, GC(200, 150, 255)); IcOrb(&g, 64 + sin(a) * 62, 108 - cos(a) * 62, 9, K_PUR); } break;
    case 11: for (int k = 0; k < 12; k++) { double a = k * 3.14159 / 6; IcOrb(&g, 64 + cos(a) * 46, 64 + sin(a) * 46, 9, k % 2 ? K_PUR : GC(200, 130, 255)); } IcOrb(&g, 64, 64, 14, GC(230, 190, 255)); break;
    case 12: for (int k = 0; k < 12; k++) { double t = k / 11.0; IcOrb(&g, 16 + t * 94 + ((k * 37) % 9) - 4, 100 - t * 70 + (((k * 53) % 17) - 8) * t * 1.6, 4 + t * 7, k % 2 ? K_PUR : GC(200, 130, 255)); } break;
    case 13: for (int k = 0; k < 9; k++) { double a = (-70 + k * 17.5) * 3.14159 / 180; IcOrb(&g, 64 + sin(a) * 52, 108 - cos(a) * 80, 6.5, K_PUR); IcOrb(&g, 64 + sin(a) * 30, 108 - cos(a) * 46, 4.5, GC(210, 150, 255)); } IcOrb(&g, 64, 110, 10, GC(120, 60, 200)); break;
    case 14: IcBolt(&g, 22, 16, 56, 62, 8, GC(120, 200, 255)); IcBolt(&g, 56, 62, 108, 40, 8, GC(120, 200, 255)); IcBolt(&g, 56, 62, 80, 112, 8, GC(120, 200, 255)); IcOrb(&g, 22, 16, 9, K_BLU); IcOrb(&g, 108, 40, 9, K_BLU); IcOrb(&g, 80, 112, 9, K_BLU); break;
    case 15: for (int k = 0; k < 3; k++) { double x = 30 + k * 34, y = 24 + (k % 2) * 22; IcLn(&g, x - 18, y - 18, x, y, 8, GC(255, 170, 60)); IcOrb(&g, x, y, 13, GC(230, 80, 30)); GfxCircle(&g, x + 2, y + 2, 6, GC(255, 210, 90), 1); } GfxRRect(&g, 8, 108, 120, 116, 3, GC(100, 70, 50), 1); break;
    /* ---- Bogenschütze ---- */
    case 20: for (int k = 0; k < 5; k++) IcArrow(&g, 64 + (k - 2) * 4, 112, -40 + k * 20, 78, K_STEEL); break;
    case 21: IcRingArrows(&g, 64, 64, 58, 8, K_STEEL, 0); IcOrb(&g, 64, 64, 8, K_GOLD); break;
    case 22: for (int k = 0; k < 5; k++) IcArrow(&g, 18 + k * 6, 104 - k * 12, 62 + ((k * 7) % 5) * 5 - 10, 54 + k * 3, K_STEEL); break;
    case 23: for (int k = 0; k < 7; k++) IcArrow(&g, 64 + (k - 3) * 3, 112, -66 + k * 22, 64, K_STEEL); break;
    case 24: for (int k = 0; k < 3; k++) IcArrow(&g, 34 + k * 30, 112, -12 + k * 12, 76, K_GRN); IcDrop(&g, 20, 30, 10, K_GRN); IcDrop(&g, 100, 40, 9, K_GRN); IcDrop(&g, 64, 16, 8, K_GRN); break;
    case 25: GfxRing(&g, 64, 106, 44, 14, 5, GC(90, 70, 50), 0.9); for (int k = 0; k < 5; k++) IcArrow(&g, 24 + k * 20, 12 + (k % 2) * 12, 180, 44, K_STEEL); break;
    /* ---- Krieger ---- */
    case 30: IcLn(&g, 36, 112, 82, 24, 8, K_WOOD); { double bl[10] = { 76, 14, 112, 24, 112, 62, 90, 64, 80, 36 }; IcPoly(&g, bl, 5, K_STEEL); } GfxLine(&g, 88, 26, 104, 34, 3, GC(255, 255, 255)); break;
    case 31: for (int k = 0; k < 10; k++) { double a = k * 0.6283; double p[6] = { 64 + cos(a) * 54, 64 + sin(a) * 54, 64 + cos(a + 0.28) * 40, 64 + sin(a + 0.28) * 40, 64 + cos(a - 0.1) * 40, 64 + sin(a - 0.1) * 40 }; IcPoly(&g, p, 3, K_STEEL); }
            IcOrb(&g, 64, 64, 34, GC(150, 160, 175)); IcOrb(&g, 64, 64, 12, GC(60, 60, 70)); break;
    case 32: IcLn(&g, 58, 112, 76, 40, 7, K_WOOD); { double bl[10] = { 56, 40, 70, 12, 108, 24, 100, 58, 76, 52 }; IcPoly(&g, bl, 5, K_STEEL); } IcLn(&g, 14, 84, 38, 84, 3.5, GC(255, 255, 255)); IcLn(&g, 8, 100, 34, 100, 3.5, GC(255, 255, 255)); break;
    case 33: GfxCircle(&g, 64, 70, 40, IK, 1); GfxCircle(&g, 64, 70, 36, GC(230, 80, 50), 1); IcLn(&g, 42, 56, 58, 62, 6, GC(255, 255, 255)); IcLn(&g, 86, 56, 70, 62, 6, GC(255, 255, 255));
            { double f[10] = { 30, 54, 36, 16, 54, 40, 64, 8, 74, 40 }; IcPoly(&g, f, 5, GC(255, 170, 40)); { double f2[10] = { 92, 54, 98, 16, 116, 40, 104, 6, 84, 40 }; (void)f2; } } IcLn(&g, 46, 92, 82, 92, 6, GC(255, 255, 255)); break;
    case 34: { double b[8] = { 36, 40, 80, 40, 90, 80, 30, 80 }; IcPoly(&g, b, 4, GC(120, 90, 70)); } GfxRRect(&g, 26, 80, 96, 92, 3, GC(60, 50, 45), 1);
            for (int k = 1; k <= 3; k++) { GfxRing(&g, 62, 104, 14 + k * 14, 4 + k * 3, 3.5, GC(255, 220, 160), 0.9); } break;
    case 35: IcDrop(&g, 44, 50, 18, K_RED); IcDrop(&g, 84, 64, 14, GC(170, 20, 30)); IcDrop(&g, 64, 98, 10, K_RED); for (int s = 0; s < 18; s++) { double a = s * 0.4; GfxCircle(&g, 64 + cos(a) * (14 + s * 2.4), 64 + sin(a) * (14 + s * 2.4), 3, GC(255, 120, 100), 0.7); } break;
    /* ---- Assassine ---- */
    case 40: for (int k = 0; k < 5; k++) { double a = -36 + k * 18; IcDagger(&g, 64 + sin(a * 0.0175) * 10, 106, a, 66, K_STEEL); } break;
    case 41: { double sil[24] = { 64, 18, 78, 26, 78, 44, 88, 70, 76, 70, 74, 110, 54, 110, 52, 70, 40, 70, 50, 44, 50, 26, 58, 18 }; IcPoly(&g, sil, 12, GC(55, 40, 80)); IcLn(&g, 14, 40, 40, 40, 4, GC(180, 140, 255)); IcLn(&g, 8, 70, 36, 70, 4, GC(180, 140, 255)); IcLn(&g, 14, 98, 42, 98, 4, GC(180, 140, 255)); } break;
    case 42: IcCloud(&g, 64, 56, 30, GC(110, 190, 70)); IcCloud(&g, 46, 84, 18, GC(140, 210, 90)); IcOrb(&g, 94, 94, 8, GC(170, 230, 110)); IcOrb(&g, 30, 36, 6, GC(170, 230, 110)); break;
    case 43: IcLn(&g, 24, 24, 104, 104, 8, K_STEEL); IcLn(&g, 104, 24, 24, 104, 8, K_STEEL); IcLn(&g, 18, 18, 36, 36, 9, K_WOOD); IcLn(&g, 110, 18, 92, 36, 9, K_WOOD); GfxRing(&g, 64, 64, 50, 50, 5, GC(210, 220, 235), 0.9); break;
    case 44: IcCloud(&g, 38, 40, 22, GC(120, 120, 130)); IcCloud(&g, 92, 40, 20, GC(150, 150, 160)); GfxCircle(&g, 64, 86, 28, IK, 1); GfxCircle(&g, 64, 86, 25, GC(50, 50, 60), 1); IcLn(&g, 74, 62, 84, 50, 4, GC(200, 160, 80)); IcOrb(&g, 86, 48, 4, GC(255, 180, 60)); break;
    case 45: IcDagger(&g, 64, 70, 0, 56, K_STEEL); IcDrop(&g, 64, 104, 9, K_RED); { double sk[2] = { 0, 0 }; (void)sk; } GfxCircle(&g, 96, 28, 14, IK, 1); GfxCircle(&g, 96, 28, 11, GC(240, 235, 220), 1); GfxCircle(&g, 91, 26, 3, IK, 1); GfxCircle(&g, 101, 26, 3, IK, 1); GfxRRect(&g, 92, 34, 100, 40, 1, IK, 1); break;
    /* ---- Schamane ---- */
    case 50: IcBolt(&g, 74, 8, 50, 118, 12, GC(255, 235, 90)); IcBolt(&g, 74, 8, 64, 40, 4, GC(255, 255, 200)); break;
    case 51: IcCloud(&g, 64, 62, 34, GC(120, 200, 80)); for (int k = 0; k < 4; k++) IcOrb(&g, 30 + k * 22, 104 - (k % 2) * 8, 6, GC(170, 235, 110)); break;
    case 52: IcCloud(&g, 64, 36, 34, GC(90, 95, 120)); IcBolt(&g, 36, 58, 28, 112, 8, GC(255, 235, 90)); IcBolt(&g, 70, 58, 62, 112, 8, GC(255, 235, 90)); IcBolt(&g, 98, 58, 94, 106, 7, GC(255, 235, 90)); break;
    case 53: { double gh[18] = { 64, 14, 90, 28, 94, 70, 100, 110, 84, 98, 70, 112, 56, 98, 40, 110, 32, 70 }; (void)gh; double gp[20] = { 64, 14, 92, 30, 96, 80, 100, 112, 84, 100, 70, 114, 56, 100, 40, 114, 30, 80, 36, 30 }; IcPoly(&g, gp, 10, GC(220, 240, 235)); }
            GfxCircle(&g, 52, 46, 6, IK, 1); GfxCircle(&g, 76, 46, 6, IK, 1); IcCross(&g, 64, 80, 11, K_GRN); break;
    case 54: for (int s = 0; s < 40; s++) { double a = s * 0.3, r = 6 + s * 1.4; GfxCircle(&g, 64 + cos(a) * r, 64 + sin(a) * r, 4.5 - s * 0.06, IK, 1); }
            for (int s = 0; s < 40; s++) { double a = s * 0.3, r = 6 + s * 1.4; GfxCircle(&g, 64 + cos(a) * r, 64 + sin(a) * r, 3.2 - s * 0.045, GC(150, 220, 255), 1); } break;
    case 55: IcCloud(&g, 64, 30, 38, GC(60, 62, 85)); IcBolt(&g, 24, 52, 20, 112, 7, GC(255, 235, 90)); IcBolt(&g, 48, 52, 56, 112, 7, GC(255, 235, 90)); IcBolt(&g, 74, 52, 70, 112, 7, GC(255, 235, 90)); IcBolt(&g, 102, 52, 106, 110, 7, GC(255, 235, 90)); break;
    /* ---- Priester ---- */
    case 60: IcCross(&g, 64, 104, 12, K_GOLD); for (int k = 0; k < 3; k++) { double a = (-26 + k * 26) * 3.14159 / 180; IcLn(&g, 64, 96, 64 + sin(a) * 86, 96 - cos(a) * 86, 7, GC(255, 245, 170)); IcLn(&g, 64, 96, 64 + sin(a) * 86, 96 - cos(a) * 86, 2.5, GC(255, 255, 255)); } break;
    case 61: IcCross(&g, 64, 64, 40, GC(255, 255, 255)); IcCross(&g, 64, 64, 30, K_GRN); IcOrb(&g, 100, 24, 6, GC(200, 255, 200)); IcOrb(&g, 24, 98, 5, GC(200, 255, 200)); break;
    case 62: for (int k = 0; k < 12; k++) { double a = k * 0.5236; IcLn(&g, 64 + cos(a) * 34, 64 + sin(a) * 34, 64 + cos(a) * 58, 64 + sin(a) * 58, 6, GC(255, 235, 140)); } IcOrb(&g, 64, 64, 28, K_GOLD); GfxRing(&g, 64, 64, 18, 18, 4, GC(255, 255, 255), 0.9); break;
    case 63: IcShield(&g, 64, 76, 34, K_GOLD, GC(255, 235, 150)); GfxRing(&g, 64, 22, 26, 8, 5, IK, 1); GfxRing(&g, 64, 22, 26, 8, 3, GC(255, 245, 170), 1); IcCross(&g, 64, 72, 13, GC(255, 255, 255)); break;
    case 64: IcCloud(&g, 64, 24, 28, GC(230, 235, 245)); for (int k = 0; k < 4; k++) { double x = 26 + k * 25; IcLn(&g, x, 44, x, 112, 12, GC(255, 245, 170)); IcLn(&g, x, 44, x, 112, 4, GC(255, 255, 255)); } break;
    default: IcStar(&g, 64, 64, 60, 26, 10, GC(255, 170, 40)); IcStar(&g, 64, 64, 42, 18, 10, GC(255, 225, 90)); IcOrb(&g, 64, 64, 16, GC(255, 255, 230)); break;
    }
    return GfxToImage(&g);
}

static void InitFxTextures(void) {
    Fx_glow = FxMake(128, 128, FxGlowF); Fx_ring = FxMake(256, 256, FxRingF); Fx_circle = FxMake(512, 512, FxCircleF);
    Fx_slash = FxMake(256, 256, FxSlashF); Fx_star = FxMake(128, 128, FxStarF); Fx_bolt = FxMake(128, 32, FxBoltF);
    Fx_cloud = FxMake(256, 256, FxCloudF); Fx_pillar = FxMake(64, 256, FxPillarF); Fx_cross = FxMake(128, 128, FxCrossF);
    Fx_aura = FxMake(256, 256, FxAuraF); Fx_streak = FxMake(256, 64, FxStreakF); Fx_ember = FxMake(32, 32, FxEmberF);
    for (int i = 0; i < CLASS_COUNT * SKILLS_PER_CLASS; i++) Tex_skillIcon[i] = GenSkillIcon(i);
}
