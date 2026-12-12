/* Ersatz fuer sdl_wrapper.c unter UEFI: die oeffentliche API (sdl_wrapper.h) laeuft komplett ueber den Software-Renderer
 * (sdl_wrapper_sw.c); Ausgabe ueber GOP/efifb, Eingabe ueber UEFI-Protokolle. */
#include "sdl_wrapper.h"
#include "sdl_wrapper_sw.h"
#include "efi_platform.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int quitFlag, frameLimit, firstKey, wheelDelta, f1Toggle;
static int btnDown[3], btnPressed[3], btnReleased[3];
static int mouseX = -1, mouseY = -1, pointerPresent;
static double lastFrame;

/* ---------------- Init / Ende ---------------- */
void SDL_Wrapper_SetSoftwareThreads(int n) { SW_SetThreads(n); }

int SDL_Wrapper_Init(int width, int height, const char *title, int software)
{
    (void)software;
    if (efi_gfx_init(1920, 1080) != 0) { fprintf(stderr, "Fehler: kein UEFI-GOP-Framebuffer gefunden.\n"); return 1; }
    fprintf(stderr, "%s (Fenstervorgabe %dx%d wird ignoriert)\n", efi_gfx_describe(), width, height);
    if (SW_Init(NULL, efi_gfx_width(), efi_gfx_height(), title) != 0) { fprintf(stderr, "Fehler: Software-Renderer startet nicht.\n"); return 1; }
    fprintf(stderr, "Renderer-Threads: %d, logische CPUs: %d\n", SW_Threads(), efi_cpu_count());
    lastFrame = 0;
    return 0;
}
void SDL_Wrapper_Quit(void) { SW_Quit(); efi_gfx_shutdown(); }

/* ---------------- Mauszeiger (Software, mit Save-Under) ---------------- */
static const char *curShape[19] = {
    "X           ", "XX          ", "X.X         ", "X..X        ", "X...X       ", "X....X      ", "X.....X     ", "X......X    ", "X.......X   ", "X........X  ",
    "X.....XXXXX ", "X..X..X     ", "X.X X..X    ", "XX  X..X    ", "X    X..X   ", "     X..X   ", "      X..X  ", "      X..X  ", "       XX   " };
static uint32_t curSave[12 * 19]; static int curX, curY, curOn;

#ifdef EFI_DEBUG
extern long long efi_dbg[16];
static void dbg_text(uint32_t *px, int w, int h, int x0, int y0, const char *t)
{
    static const unsigned short f[11] = { 0x7B6F, 0x2C97, 0x73E7, 0x73CF, 0x5BC9, 0x79CF, 0x79EF, 0x7249, 0x7BEF, 0x7BCF, 0x01C0 }; /* 0-9, '-' (3x5) */
    for (; *t; t++, x0 += 16) {
        int g = *t == '-' ? 10 : (*t >= '0' && *t <= '9') ? *t - '0' : -1;
        for (int j = 0; j < 5; j++) for (int i = 0; i < 3; i++) {
            int on = g >= 0 && ((f[g] >> (14 - (j * 3 + i))) & 1);
            for (int b = 0; b < 4; b++) for (int a = 0; a < 4; a++) {
                int x = x0 + i * 4 + a, y = y0 + j * 4 + b;
                if (x < w && y < h) px[(size_t)y * w + x] = on ? 0xFFFFFFFFu : 0xFF000000u;
            }
        }
    }
}
static void dbg_num(uint32_t *px, int w, int h, int line, long long a, long long b)
{
    char t[48]; int n = 0; long long v[2] = { a, b };
    for (int k = 0; k < 2; k++) {
        char d[24]; int m = 0; unsigned long long u = v[k] < 0 ? (unsigned long long)(-v[k]) : (unsigned long long)v[k];
        if (v[k] < 0) t[n++] = '-';
        do { d[m++] = (char)('0' + u % 10); u /= 10; } while (u && m < 20);
        while (m) t[n++] = d[--m];
        t[n++] = k ? 0 : ' ';
        if (k == 0) t[n - 1] = ' ';
    }
    t[n] = 0; dbg_text(px, w, h, 8, 8 + line * 28, t);
}
#endif
void efi_cursor_overlay(uint32_t *px, int w, int h)
{
#ifdef EFI_DEBUG
    dbg_num(px, w, h, 0, efi_dbg[0], efi_dbg[1]);    /* Anzahl Maus-Geraete, Absolute-Geraete */
    dbg_num(px, w, h, 1, efi_dbg[2], efi_dbg[3]);    /* Aufloesung X Y */
    dbg_num(px, w, h, 2, efi_dbg[4], efi_dbg[5]);    /* letzte Bewegung X Y (roh) */
    dbg_num(px, w, h, 3, efi_dbg[6], efi_dbg[9]);    /* Anzahl Bewegungen, letzter Fehlercode */
    dbg_num(px, w, h, 4, efi_dbg[10], efi_dbg[11]);  /* Absolute X Y */
    dbg_num(px, w, h, 5, efi_dbg[12], efi_dbg[13]);  /* Absolute Max X Y */
    {   static double t0; static int fr; static long long fps10, ms10;
        double t = efi_now(); fr++;
        if (t - t0 >= 1.0) { fps10 = (long long)(fr * 10.0 / (t - t0) + 0.5); ms10 = fps10 ? 10000 / fps10 : 0; fr = 0; t0 = t; }
        dbg_num(px, w, h, 6, efi_cpu_count(), efi_ap_free());   /* CPUs gesamt, davon noch frei (Rest = Renderer/Mapgen) */
        dbg_num(px, w, h, 7, fps10, ms10);                      /* fps x10, Frame-Zeit in ms x1 (gerundet) */
    }
#endif
    curOn = 0;
    if (!pointerPresent || mouseX < 0) return;
    curX = mouseX; curY = mouseY; curOn = 1;
    for (int j = 0; j < 19; j++) for (int i = 0; i < 12; i++) {
        int x = curX + i, y = curY + j;
        if (x >= w || y >= h) { curSave[j * 12 + i] = 0; continue; }
        uint32_t *p = &px[(size_t)y * w + x]; curSave[j * 12 + i] = *p;
        char c = curShape[j][i];
        if (c == 'X') *p = 0xFF000000u; else if (c == '.') *p = 0xFFFFFFFFu;
    }
}
void efi_cursor_restore(uint32_t *px, int w, int h)
{
    if (!curOn) return;
    for (int j = 0; j < 19; j++) for (int i = 0; i < 12; i++) {
        int x = curX + i, y = curY + j;
        if (x < w && y < h && curShape[j][i] != ' ') px[(size_t)y * w + x] = curSave[j * 12 + i];
    }
    curOn = 0;
}

/* ---------------- Bilder / Zeichnen ---------------- */
int LoadImage(const char *file) { return SW_LoadImage(file); }
int LoadImageGpu(const char *file) { return SW_LoadImageGpu(file); }
unsigned char *LoadImageGreen(const char *file, int *w, int *h) { (void)file; (void)w; (void)h; return NULL; }
int CreateImage(int w, int h) { return SW_CreateImage(w, h); }
int CreateImageFromPixels(int w, int h, const void *rgba) { return SW_CreateImageFromPixels(w, h, rgba); }
int CreateStreamingImage(int w, int h) { return SW_CreateStreamingImage(w, h); }
void UpdateImagePixels(int id, const void *rgba) { SW_UpdateImagePixels(id, rgba); }
void DestroyImage(int id) { SW_DestroyImage(id); }
void DrawOutput(int id) { SW_DrawOutput(id); }
void DrawImage(int id, int x, int y, int w, int h) { SW_DrawImage(id, x, y, w, h); }
void DrawImageRotated(int id, int x, int y, double a, double s) { SW_DrawImageRotatedTint(id, x, y, a, s, (int)0xFFFFFFFFu); }
void DrawImageRotatedOffset(int id, int x, int y, int x2, int y2, double a, double s)
{
    double rad = a * M_PI / 180.0, c = cos(rad), sn = sin(rad);
    DrawImageRotated(id, x + (int)lround((double)x2 * c - (double)y2 * sn), y + (int)lround((double)x2 * sn + (double)y2 * c), a, s);
}
void DrawImageScreen(int id, double cx, double cy, double w, double h, double a, int c) { SW_DrawImageScreen(id, cx, cy, w, h, a, c); }
void DrawImageTint(int id, int x, int y, int w, int h, int c) { SW_DrawImageTint(id, x, y, w, h, c); }
void DrawImagePartTint(int id, int sx, int sy, int sw, int sh, int dx, int dy, int dw, int dh, int c) { SW_DrawImagePartTint(id, sx, sy, sw, sh, dx, dy, dw, dh, c); }
void DrawImageRotatedTint(int id, int x, int y, double a, double s, int c) { SW_DrawImageRotatedTint(id, x, y, a, s, c); }
void FillRect(int x, int y, int w, int h, int c) { SW_FillRect(x, y, w, h, c); }
void DrawLine(int x1, int y1, int x2, int y2, int c) { SW_DrawLine(x1, y1, x2, y2, c); }
void Plot(int x, int y, int c) { SW_Plot(x, y, c); }
int Point(int x, int y) { return SW_Point(x, y); }
void SetClipRect(int x, int y, int w, int h) { SW_SetClipRect(x, y, w < 0 ? 0 : w, h < 0 ? 0 : h); }
void ClearClipRect(void) { SW_ClearClipRect(); }
int *GetImagePixels(int id, int *w, int *h) { return SW_GetImagePixels(id, w, h); }
unsigned char *GetImageGreenChannel(int id, int *w, int *h) { return SW_GetImageGreenChannel(id, w, h); }
int SaveScreenshot(const char *file) { return SW_SaveScreenshot(file); }

int RGB(int r, int g, int b) { return RGBA(r, g, b, 255); }
int RGBA(int r, int g, int b, int a) { return ((r & 0xFF) << 24) | ((g & 0xFF) << 16) | ((b & 0xFF) << 8) | (a & 0xFF); }
int Red(int c) { return (c >> 24) & 0xFF; }
int Green(int c) { return (c >> 16) & 0xFF; }
int Blue(int c) { return (c >> 8) & 0xFF; }

/* ---------------- Anzeige ---------------- */
double GetTimeSeconds(void) { return efi_now(); }
void SetVSync(int on) { (void)on; }               /* GOP kennt kein VSync */
void SetFullscreen(int on) { (void)on; }
void SetFrameLimit(int fps) { frameLimit = fps > 0 ? fps : 0; }
int WindowWidth(void) { int w, h; SW_WindowSize(&w, &h); return w; }
int WindowHeight(void) { int w, h; SW_WindowSize(&w, &h); return h; }
int ShouldQuit(void) { return quitFlag; }
void SetTextInput(int on) { (void)on; }
void SetPauseCallback(void (*cb)(void)) { (void)cb; }
int GetPinchGesture(double *r, double *a, double *b, double *c, double *d) { (void)r; (void)a; (void)b; (void)c; (void)d; return 0; }

/* ---------------- Eingabe ---------------- */
static void poll_keys(void)
{
    uint16_t sc, u; int sh;
    while (firstKey == 0 && efi_input_key(&sc, &u, &sh)) {
        int k = 0;
        if (sc == 0x0B) { f1Toggle ^= 1; continue; }            /* F1: Umschalten (UEFI kennt kein "Taste losgelassen") */
        f1Toggle = 0;
        if (sc == 0x17) k = 27;
        else if (sc == 1) k = KEY_UP; else if (sc == 2) k = KEY_DOWN; else if (sc == 3) k = KEY_RIGHT; else if (sc == 4) k = KEY_LEFT;
        else if (sc == 9) { wheelDelta += 1; continue; }        /* Bild hoch = Mausrad hoch */
        else if (sc == 10) { wheelDelta -= 1; continue; }
        else if (u == 0x0D) k = 10;
        else if (u == 0x08) k = 8;
        else if (u == 0x09) k = sh ? KEY_BACKTAB : KEY_TAB;
        else if (u >= 32 && u < 127) k = u;
        if (k) firstKey = k;
    }
}

static void poll_mouse(void)
{
    int w, h, x, y, l, r, wz, pres;
    SW_WindowSize(&w, &h);
    efi_input_pointer(w, h, &x, &y, &l, &r, &wz, &pres);
    pointerPresent = pres; mouseX = pres ? x : -1; mouseY = pres ? y : -1;
    int now[3] = { l, r, 0 };
    for (int i = 0; i < 3; i++) {
        if (now[i] && !btnDown[i]) btnPressed[i] = 1;
        if (!now[i] && btnDown[i]) btnReleased[i] = 1;
        btnDown[i] = now[i];
    }
    wheelDelta += wz;
}

void FlipBuffers(void)
{
    SW_Present();
    if (frameLimit > 0) {
        double target = 1.0 / frameLimit, now = efi_now();
        if (lastFrame > 0 && now - lastFrame < target) {
            double rest = target - (now - lastFrame);
            if (rest > 0.002) gBS->Stall((UINTN)((rest - 0.001) * 1e6));
            while (efi_now() - lastFrame < target) __asm__ volatile("pause");
        }
        lastFrame = efi_now();
    } else lastFrame = 0;
    for (int i = 0; i < 3; i++) { btnPressed[i] = 0; btnReleased[i] = 0; }
    firstKey = 0; wheelDelta = 0;
    poll_keys();
    poll_mouse();
}

int GetMouseX(void) { return mouseX; }
int GetMouseY(void) { return mouseY; }
int GetMousePressed(int b) { return b == 0 ? (btnPressed[0] || btnPressed[1] || btnPressed[2]) : (b >= 1 && b <= 3) ? btnPressed[b - 1] : 0; }
int GetMouseReleased(int b) { return b == 0 ? (btnReleased[0] || btnReleased[1] || btnReleased[2]) : (b >= 1 && b <= 3) ? btnReleased[b - 1] : 0; }
int GetMouseIsPressed(int b) { return b == 0 ? (btnDown[0] || btnDown[1] || btnDown[2]) : (b >= 1 && b <= 3) ? btnDown[b - 1] : 0; }
int GetMouseWheel(void) { return wheelDelta; }
int GetKey(void) { return firstKey; }
void ClearKey(void) { firstKey = 0; }
int KeyHeldF1(void) { return f1Toggle; }

/* Fuer SWI_* aus sdl_wrapper_sw.c (nur X11-Teil, hier ungenutzt) */
void SWI_Button(int i, int d) { (void)i; (void)d; }
void SWI_Key(int k) { (void)k; }
void SWI_Wheel(int d) { (void)d; }
void SWI_Quit(void) { quitFlag = 1; }
