/* Eingabe: Tastatur (Simple Text Input Ex), Maus (Simple Pointer, relativ) und Tablet/Touch (Absolute Pointer). */
#include "efi_platform.h"

static EFI_SIMPLE_TEXT_INPUT_EX_PROTOCOL *ex;
static EFI_SIMPLE_POINTER_PROTOCOL *sp[8]; static int nsp;
static EFI_ABSOLUTE_POINTER_PROTOCOL *abp[8]; static int nabp;
long long efi_dbg[16];   /* Diagnose-Werte fuer die Bildschirmanzeige (nur DEBUG) */
static double px, py; static int pl, pr, pinit;

void efi_input_init(void)
{
    static const EFI_GUID gex = EFI_GUID_TEXT_EX, gsp = EFI_GUID_SIMPLE_PTR, gabs = EFI_GUID_ABS_PTR;
    if (gBS->HandleProtocol(gST->ConsoleInHandle, &gex, (void **)&ex) != EFI_SUCCESS) ex = NULL;
    if (ex) ex->Reset(ex, 0); else gST->ConIn->Reset(gST->ConIn, 0);
    UINTN n = 0; EFI_HANDLE *h = NULL;
    if (gBS->LocateHandleBuffer(ByProtocol, &gsp, NULL, &n, &h) == EFI_SUCCESS) {
        for (UINTN i = 0; i < n && nsp < 8; i++) { EFI_SIMPLE_POINTER_PROTOCOL *p; if (gBS->HandleProtocol(h[i], &gsp, (void **)&p) == EFI_SUCCESS && p) { p->Reset(p, 1); sp[nsp++] = p; } }
    }
    h = NULL; n = 0;
    if (gBS->LocateHandleBuffer(ByProtocol, &gabs, NULL, &n, &h) == EFI_SUCCESS) {
        for (UINTN i = 0; i < n && nabp < 8; i++) { EFI_ABSOLUTE_POINTER_PROTOCOL *p; if (gBS->HandleProtocol(h[i], &gabs, (void **)&p) == EFI_SUCCESS && p) { p->Reset(p, 1); abp[nabp++] = p; } }
    }
}

int efi_input_key(uint16_t *scan, uint16_t *uni, int *shift)
{
    if (ex) {
        EFI_KEY_DATA kd;
        if (ex->ReadKeyStrokeEx(ex, &kd) != EFI_SUCCESS) return 0;
        *scan = kd.Key.ScanCode; *uni = kd.Key.UnicodeChar;
        *shift = (kd.KeyState.KeyShiftState & EFI_SHIFT_STATE_VALID) && (kd.KeyState.KeyShiftState & (EFI_LEFT_SHIFT_PRESSED | EFI_RIGHT_SHIFT_PRESSED));
        return 1;
    }
    EFI_INPUT_KEY k;
    if (gST->ConIn->ReadKeyStroke(gST->ConIn, &k) != EFI_SUCCESS) return 0;
    *scan = k.ScanCode; *uni = k.UnicodeChar; *shift = 0;
    return 1;
}

void efi_input_pointer(int sw, int sh, int *x, int *y, int *left, int *right, int *wheel, int *present)
{
    if (!pinit) { px = sw / 2.0; py = sh / 2.0; pinit = 1; }
    double speed = sh / 720.0; if (speed < 1.0) speed = 1.0;
    int wz = 0;
    for (int i = 0; i < nsp; i++) {
        EFI_SIMPLE_POINTER_STATE st;
        EFI_STATUS gs = sp[i]->GetState(sp[i], &st);
        if (i == 0) { efi_dbg[0] = nsp; efi_dbg[1] = nabp; efi_dbg[2] = (long long)sp[0]->Mode->ResolutionX; efi_dbg[3] = (long long)sp[0]->Mode->ResolutionY; }
        if (gs != EFI_SUCCESS) { efi_dbg[9] = (long long)(gs & 0xFFFF); continue; }
        if (st.RelativeMovementX || st.RelativeMovementY) { efi_dbg[4] = st.RelativeMovementX; efi_dbg[5] = st.RelativeMovementY; efi_dbg[6]++; }
        /* Spezifikation: Bewegung in Zaehlern, ResolutionX/Y = Zaehler pro mm. Manche Firmware meldet
           65535 Zaehler/mm -> in mm umrechnen (~10 px/mm bei 1080p). Kleine Aufloesung = rohe Zaehler. */
        double rx = (double)sp[i]->Mode->ResolutionX, ry = (double)sp[i]->Mode->ResolutionY;
        double fx = rx >= 1024.0 ? 10.0 * (sh / 1080.0) / rx : speed;
        double fy = ry >= 1024.0 ? 10.0 * (sh / 1080.0) / ry : speed;
        double dx = st.RelativeMovementX * fx, dy = st.RelativeMovementY * fy;
        if (dx > 300) dx = 300; if (dx < -300) dx = -300;
        if (dy > 300) dy = 300; if (dy < -300) dy = -300;
        px += dx; py += dy;
        pl = st.LeftButton; pr = st.RightButton;
        if (st.RelativeMovementZ) wz += st.RelativeMovementZ > 0 ? -1 : 1;          /* Z>0 = nach unten gescrollt */
    }
    for (int i = 0; i < nabp; i++) {
        EFI_ABSOLUTE_POINTER_STATE st;
        if (abp[i]->GetState(abp[i], &st) != EFI_SUCCESS) continue;
        EFI_ABSOLUTE_POINTER_MODE *m = abp[i]->Mode;
        if (i == 0) { efi_dbg[10] = (long long)st.CurrentX; efi_dbg[11] = (long long)st.CurrentY; efi_dbg[12] = (long long)m->AbsoluteMaxX; efi_dbg[13] = (long long)m->AbsoluteMaxY; }
        double rx = (double)(m->AbsoluteMaxX - m->AbsoluteMinX), ry = (double)(m->AbsoluteMaxY - m->AbsoluteMinY);
        /* Nur echte Tablets/Touch: plausibler Wertebereich und nur bei tatsaechlicher Aenderung,
           damit ein mitgemeldeter "Absolute"-Zeiger die relative Maus nicht dauernd ueberschreibt. */
        if (rx < 256 || ry < 256) continue;
        if (st.CurrentX < m->AbsoluteMinX || st.CurrentX > m->AbsoluteMaxX || st.CurrentY < m->AbsoluteMinY || st.CurrentY > m->AbsoluteMaxY) continue;
        static uint64_t lx[8], ly[8]; static uint32_t lb[8];
        if (st.CurrentX == lx[i] && st.CurrentY == ly[i] && st.ActiveButtons == lb[i]) continue;
        lx[i] = st.CurrentX; ly[i] = st.CurrentY; lb[i] = st.ActiveButtons;
        px = (double)(st.CurrentX - m->AbsoluteMinX) * (sw - 1) / rx;
        py = (double)(st.CurrentY - m->AbsoluteMinY) * (sh - 1) / ry;
        pl = (st.ActiveButtons & 1) != 0; pr = (st.ActiveButtons & 2) != 0;
    }
    if (px < 0) px = 0; if (py < 0) py = 0; if (px > sw - 1) px = sw - 1; if (py > sh - 1) py = sh - 1;
    *x = (int)px; *y = (int)py; *left = pl; *right = pr; *wheel = wz; *present = (nsp + nabp) > 0;
}
