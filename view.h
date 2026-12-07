#ifndef VIEW_H
#define VIEW_H

/* Zoom/Verschiebung der Gesamtansicht (letzter Render-Schritt: Canvas -> Fenster).
 *
 * - Man kann nur hineinzoomen (zoom >= 1). Bei zoom == 1 ist die Ansicht exakt
 *   das normale Vollbild (Canvas eingepasst, mittig).
 * - Die Ränder des Canvas wandern nie in den Bildschirm hinein: ist das gezoomte
 *   Bild in einer Achse größer als das Fenster, wird es so begrenzt, dass es das
 *   Fenster in dieser Achse immer ganz ausfüllt; ist es kleiner, bleibt es mittig.
 * - Zustand: zoom und (u0,v0) = der Punkt des Canvas (0..1), der in der
 *   Fenstermitte liegt. Dadurch bleibt der Zustand auch bei Drehung des Geräts
 *   (anderes Seitenverhältnis) sinnvoll.
 *
 * Reine Rechenfunktionen ohne SDL (damit sie getrennt getestet werden können). */

#define VIEW_MAX_ZOOM 6.0

typedef struct { double zoom, u0, v0; } View;

/* Ziel-Rechteck des Canvas im Fenster. (rw,rh) = Größe des eingepassten Canvas bei zoom 1 */
typedef struct { double x, y, w, h; } ViewRect;

static void ViewReset(View *v) { v->zoom = 1.0; v->u0 = 0.5; v->v0 = 0.5; }

static double ViewClampAxis(double c, double win, double dst) {
    if (dst <= win + 1e-9) return 0.5;                 /* kleiner als das Fenster: mittig */
    double lo = win / 2.0 / dst, hi = 1.0 - lo;        /* Rand darf nicht ins Bild wandern */
    return c < lo ? lo : (c > hi ? hi : c);
}

static void ViewClamp(View *v, int ww, int wh, double rw, double rh) {
    if (v->zoom < 1.0) v->zoom = 1.0;
    if (v->zoom > VIEW_MAX_ZOOM) v->zoom = VIEW_MAX_ZOOM;
    v->u0 = ViewClampAxis(v->u0, ww, rw * v->zoom);
    v->v0 = ViewClampAxis(v->v0, wh, rh * v->zoom);
    if (v->zoom <= 1.0 + 1e-9) ViewReset(v);
}

static ViewRect ViewGetRect(const View *v, int ww, int wh, double rw, double rh) {
    ViewRect r;
    r.w = rw * v->zoom; r.h = rh * v->zoom;
    r.x = r.w <= ww + 1e-9 ? (ww - r.w) / 2.0 : ww / 2.0 - ViewClampAxis(v->u0, ww, r.w) * r.w;
    r.y = r.h <= wh + 1e-9 ? (wh - r.h) / 2.0 : wh / 2.0 - ViewClampAxis(v->v0, wh, r.h) * r.h;
    return r;
}

/* Zwei-Finger-Geste: Mittelpunkt c0 -> c1 (Verschieben), Fingerabstand um 'ratio' (>1 = auseinander).
 * Der Canvas-Punkt unter c0 wandert dabei unter c1. */
static void ViewApplyGesture(View *v, int ww, int wh, double rw, double rh,
                             double ratio, double c0x, double c0y, double c1x, double c1y) {
    ViewRect r = ViewGetRect(v, ww, wh, rw, rh);
    double u = (c0x - r.x) / r.w, w = (c0y - r.y) / r.h;
    u = u < 0 ? 0 : (u > 1 ? 1 : u);
    w = w < 0 ? 0 : (w > 1 ? 1 : w);
    double z = v->zoom * ratio;
    if (z < 1.0) z = 1.0;
    if (z > VIEW_MAX_ZOOM) z = VIEW_MAX_ZOOM;
    double dw = rw * z, dh = rh * z;
    double dx = c1x - u * dw, dy = c1y - w * dh;       /* gewünschte linke obere Ecke */
    v->zoom = z;
    v->u0 = (ww / 2.0 - dx) / dw;
    v->v0 = (wh / 2.0 - dy) / dh;
    ViewClamp(v, ww, wh, rw, rh);
}

#endif /* VIEW_H */
