/* Grafik: GOP/efifb. 1920x1080 versuchen, sonst Firmware-Modus. Shadow-Buffer (im Spiel) -> Framebuffer in EINEM Durchgang
 * (SSE2/AVX, Non-Temporal-Stores, optional Write-Combining ueber DXE-Services). */
#include "efi_platform.h"
#include <string.h>
#include <stdio.h>
#include <immintrin.h>

static EFI_GRAPHICS_OUTPUT_PROTOCOL *gop;
static uint8_t *fb; static size_t fbPitch;      /* Bytes pro Zeile */
static int gw, gh, fmt, useBlt, useAvx, wcOk;
static uint32_t mR, mG, mB;                     /* Bitmasken (PixelBitMask) */
static int sR, sG, sB, bR, bG, bB;
static char desc[160];

static int mask_shift(uint32_t m, int *bits) { if (!m) { *bits = 0; return 0; } int s = __builtin_ctz(m); *bits = __builtin_popcount(m); return s; }

static void try_write_combining(void)
{
    static const EFI_GUID g = EFI_GUID_DXE_TABLE;
    EFI_DXE_SERVICES *dxe = NULL;
    for (UINTN i = 0; i < gST->NumberOfTableEntries; i++) {
        const EFI_GUID *x = &gST->ConfigurationTable[i].VendorGuid;
        if (!memcmp(x, &g, sizeof g)) { dxe = (EFI_DXE_SERVICES *)gST->ConfigurationTable[i].VendorTable; break; }
    }
    if (!dxe || !dxe->GetMemorySpaceDescriptor || !dxe->SetMemorySpaceAttributes) return;
    uint64_t base = (uint64_t)(uintptr_t)fb & ~0xFFFull, end = ((uint64_t)(uintptr_t)fb + gop->Mode->FrameBufferSize + 0xFFF) & ~0xFFFull;
    EFI_GCD_MEMORY_SPACE_DESCRIPTOR d;
    if (dxe->GetMemorySpaceDescriptor(base, &d) != EFI_SUCCESS) return;
    if (!(d.Capabilities & EFI_MEMORY_WC)) return;
    if ((d.Attributes & (EFI_MEMORY_WC | EFI_MEMORY_WT | EFI_MEMORY_WB)) == EFI_MEMORY_WC) { wcOk = 1; return; }
    uint64_t attr = (d.Attributes & ~(EFI_MEMORY_UC | EFI_MEMORY_WC | EFI_MEMORY_WT | EFI_MEMORY_WB)) | EFI_MEMORY_WC;
    if (dxe->SetMemorySpaceAttributes(base, end - base, attr) == EFI_SUCCESS) wcOk = 1;
}

static int detect_avx(void)
{
    uint32_t a, b, c, d;
    __asm__ volatile("cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d) : "a"(1), "c"(0));
    if (!(c & (1u << 27)) || !(c & (1u << 28))) return 0;            /* OSXSAVE + AVX */
    uint32_t lo, hi; __asm__ volatile("xgetbv" : "=a"(lo), "=d"(hi) : "c"(0));
    return (lo & 6) == 6;                                             /* YMM-Zustand vom System freigegeben */
}

int efi_gfx_init(int want_w, int want_h)
{
    static const EFI_GUID g = EFI_GUID_GOP;
    if (gBS->LocateProtocol(&g, NULL, (void **)&gop) != EFI_SUCCESS || !gop) return 1;
    uint32_t cur = gop->Mode->Mode, pick = cur; int found = 0;
    for (uint32_t i = 0; i < gop->Mode->MaxMode; i++) {
        EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *info = NULL; UINTN sz = 0;
        if (gop->QueryMode(gop, i, &sz, &info) != EFI_SUCCESS || !info) continue;
        int ok = (int)info->HorizontalResolution == want_w && (int)info->VerticalResolution == want_h && info->PixelFormat != PixelBltOnly;
        gBS->FreePool(info);
        if (ok) { pick = i; found = 1; break; }
    }
    if (found && pick != cur) {
        if (gop->SetMode(gop, pick) != EFI_SUCCESS) { gop->SetMode(gop, cur); }
    }
    EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *in = gop->Mode->Info;
    gw = (int)in->HorizontalResolution; gh = (int)in->VerticalResolution; fmt = (int)in->PixelFormat;
    fb = (uint8_t *)(uintptr_t)gop->Mode->FrameBufferBase; fbPitch = (size_t)in->PixelsPerScanLine * 4;
    useBlt = (fmt == PixelBltOnly) || !fb || gop->Mode->FrameBufferSize < fbPitch * (size_t)gh;
    if (fmt == PixelBitMask) {
        mR = in->PixelInformation.RedMask; mG = in->PixelInformation.GreenMask; mB = in->PixelInformation.BlueMask;
        sR = mask_shift(mR, &bR); sG = mask_shift(mG, &bG); sB = mask_shift(mB, &bB);
    }
    if (!useBlt) try_write_combining();
    useAvx = detect_avx();
    snprintf(desc, sizeof desc, "GOP %dx%d, %s, %s%s", gw, gh,
             useBlt ? "Blt (kein Framebuffer)" : fmt == PixelBlueGreenRedReserved8BitPerColor ? "BGRX Direktkopie" : fmt == PixelRedGreenBlueReserved8BitPerColor ? "RGBX + Kanaltausch" : "Bitmaske",
             useBlt ? "" : useAvx ? "AVX-Streaming" : "SSE2-Streaming", wcOk ? ", WC" : "");
    efi_con_set_active(0);
    if (gST->ConOut) gST->ConOut->EnableCursor(gST->ConOut, 0);
    return 0;
}

int efi_gfx_width(void) { return gw; }
int efi_gfx_height(void) { return gh; }
const char *efi_gfx_describe(void) { return desc; }

/* ---- Kopierroutinen: eine Zeile ---- */
__attribute__((target("avx")))
static void row_avx(uint8_t *d, const uint32_t *s, int w)
{
    int x = 0;
    if (((uintptr_t)d & 31) == 0) {
        for (; x + 16 <= w; x += 16) {
            __m256i a = _mm256_loadu_si256((const __m256i *)(s + x)), b = _mm256_loadu_si256((const __m256i *)(s + x + 8));
            _mm256_stream_si256((__m256i *)(d + x * 4), a); _mm256_stream_si256((__m256i *)(d + x * 4 + 32), b);
        }
    }
    for (; x < w; x++) ((uint32_t *)d)[x] = s[x];
}
static void row_sse(uint8_t *d, const uint32_t *s, int w)
{
    int x = 0;
    if (((uintptr_t)d & 15) == 0) {
        for (; x + 16 <= w; x += 16) {
            __m128i a = _mm_loadu_si128((const __m128i *)(s + x)), b = _mm_loadu_si128((const __m128i *)(s + x + 4)),
                    c = _mm_loadu_si128((const __m128i *)(s + x + 8)), e = _mm_loadu_si128((const __m128i *)(s + x + 12));
            _mm_stream_si128((__m128i *)(d + x * 4), a); _mm_stream_si128((__m128i *)(d + x * 4 + 16), b);
            _mm_stream_si128((__m128i *)(d + x * 4 + 32), c); _mm_stream_si128((__m128i *)(d + x * 4 + 48), e);
        }
    }
    for (; x < w; x++) ((uint32_t *)d)[x] = s[x];
}
static void row_rgb(uint8_t *d, const uint32_t *s, int w)      /* 0x00RRGGBB -> Speicher R,G,B,X = 0x00BBGGRR */
{
    int x = 0; const __m128i m = _mm_set1_epi32(0x00FF00FF);
    if (((uintptr_t)d & 15) == 0) {
        for (; x + 4 <= w; x += 4) {
            __m128i v = _mm_loadu_si128((const __m128i *)(s + x));
            __m128i rb = _mm_and_si128(v, m), g = _mm_andnot_si128(m, v);
            __m128i sw = _mm_or_si128(_mm_srli_epi32(rb, 16), _mm_slli_epi32(rb, 16));
            _mm_stream_si128((__m128i *)(d + x * 4), _mm_or_si128(_mm_and_si128(sw, m), _mm_and_si128(g, _mm_set1_epi32(0x0000FF00))));
        }
    }
    for (; x < w; x++) { uint32_t p = s[x]; ((uint32_t *)d)[x] = (p & 0xFF00) | ((p >> 16) & 0xFF) | ((p & 0xFF) << 16); }
}
static void row_mask(uint8_t *d, const uint32_t *s, int w)
{
    for (int x = 0; x < w; x++) {
        uint32_t p = s[x], r = (p >> 16) & 255, g = (p >> 8) & 255, b = p & 255;
        ((uint32_t *)d)[x] = ((r >> (8 - bR)) << sR) | ((g >> (8 - bG)) << sG) | ((b >> (8 - bB)) << sB);
    }
}

void efi_gfx_present(const uint32_t *src, int w, int h)
{
    if (w > gw) w = gw; if (h > gh) h = gh;
    if (useBlt) {
        gop->Blt(gop, (EFI_GRAPHICS_OUTPUT_BLT_PIXEL *)(void *)src, EfiBltBufferToVideo, 0, 0, 0, 0, (UINTN)w, (UINTN)h, (UINTN)w * 4);
        return;
    }
    void (*row)(uint8_t *, const uint32_t *, int) = fmt == PixelBlueGreenRedReserved8BitPerColor ? (useAvx ? row_avx : row_sse)
                                                   : fmt == PixelRedGreenBlueReserved8BitPerColor ? row_rgb : row_mask;
    for (int y = 0; y < h; y++) row(fb + (size_t)y * fbPitch, src + (size_t)y * w, w);
    _mm_sfence();
}

void efi_gfx_shutdown(void)
{
    if (!gop) return;
    efi_con_set_active(1);
    gop = NULL;
}
