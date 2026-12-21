/* Speicher: grosse Arena aus der UEFI-Speicherkarte + threadsicherer Allocator (Boundary Tags, getrennte Listen). */
#include "efi_platform.h"
#include <stdlib.h>
#include <string.h>

typedef struct blk { size_t prev; size_t size; struct blk *fnext, *fprev; } blk;
#define HDR 16
#define MINBLK 32
#define F_INUSE 1
#define F_PINUSE 2
#define SZ(b) ((b)->size & ~(size_t)15)
#define NBINS 200

static blk *bins[NBINS];
static volatile int lk;
static size_t totalBytes, freeBytes;
static struct { uint64_t base, pages; } segs[512]; static int nSegs; static uint64_t topAddr;

static inline void lock(void) { while (__atomic_exchange_n(&lk, 1, __ATOMIC_ACQUIRE)) { while (__atomic_load_n(&lk, __ATOMIC_RELAXED)) __asm__ volatile("pause"); } }
static inline void unlock(void) { __atomic_store_n(&lk, 0, __ATOMIC_RELEASE); }

static int bin_of(size_t sz)
{
    if (sz < 1024) return (int)(sz >> 4);                       /* 2..63 */
    int lg = 63 - __builtin_clzll(sz);                          /* >= 10 */
    int sub = (int)((sz >> (lg - 2)) & 3);
    int i = 64 + (lg - 10) * 4 + sub;
    return i < NBINS ? i : NBINS - 1;
}
static void bin_insert(blk *b) { int i = bin_of(SZ(b)); b->fprev = NULL; b->fnext = bins[i]; if (bins[i]) bins[i]->fprev = b; bins[i] = b; }
static void bin_remove(blk *b)
{
    int i = bin_of(SZ(b));
    if (b->fprev) b->fprev->fnext = b->fnext; else bins[i] = b->fnext;
    if (b->fnext) b->fnext->fprev = b->fprev;
}

static void seg_add(void *base, size_t len)
{
    uintptr_t a = ((uintptr_t)base + 15) & ~(uintptr_t)15;
    len -= a - (uintptr_t)base; len &= ~(size_t)15;
    if (len < 4 * HDR) return;
    blk *b = (blk *)a; size_t bsz = len - HDR;
    b->prev = 0; b->size = bsz | F_PINUSE;
    blk *s = (blk *)((char *)b + bsz); s->prev = bsz; s->size = F_INUSE;
    bin_insert(b);
    totalBytes += bsz; freeBytes += bsz;
}

void *malloc(size_t n)
{
    if (n == 0) n = 1;
    if (n > ((size_t)1 << 46)) return NULL;
    size_t sz = (n + HDR + 15) & ~(size_t)15; if (sz < MINBLK) sz = MINBLK;
    lock();
    blk *f = NULL;
    for (int i = bin_of(sz); i < NBINS && !f; i++) {
        for (blk *b = bins[i]; b; b = b->fnext) if (SZ(b) >= sz) { f = b; break; }
    }
    if (!f) { unlock(); return NULL; }
    bin_remove(f);
    size_t fs = SZ(f);
    if (fs - sz >= MINBLK) {
        blk *r = (blk *)((char *)f + sz);
        r->prev = sz; r->size = (fs - sz) | F_PINUSE;
        blk *nn = (blk *)((char *)r + (fs - sz)); nn->prev = fs - sz;       /* nn bleibt "Vorgaenger frei" */
        f->size = sz | (f->size & F_PINUSE) | F_INUSE;
        bin_insert(r);
        freeBytes -= sz;
    } else {
        blk *nn = (blk *)((char *)f + fs); nn->size |= F_PINUSE;
        f->size |= F_INUSE;
        freeBytes -= fs;
    }
    unlock();
    return (char *)f + HDR;
}

void free(void *p)
{
    if (!p) return;
    lock();
    blk *b = (blk *)((char *)p - HDR);
    size_t sz = SZ(b);
    freeBytes += sz;
    blk *nb = (blk *)((char *)b + sz);
    if (!(b->size & F_PINUSE)) {
        blk *pb = (blk *)((char *)b - b->prev);
        bin_remove(pb); sz += SZ(pb); b = pb;
    }
    if (!(nb->size & F_INUSE)) { bin_remove(nb); sz += SZ(nb); }
    b->size = sz | F_PINUSE;
    nb = (blk *)((char *)b + sz);
    nb->prev = sz; nb->size &= ~(size_t)F_PINUSE;
    bin_insert(b);
    unlock();
}

void *calloc(size_t a, size_t b)
{
    size_t n; if (__builtin_mul_overflow(a, b, &n)) return NULL;
    void *p = malloc(n); if (p) memset(p, 0, n);
    return p;
}

void *realloc(void *p, size_t n)
{
    if (!p) return malloc(n);
    if (n == 0) { free(p); return NULL; }
    blk *b = (blk *)((char *)p - HDR);
    size_t have = SZ(b) - HDR;
    if (n <= have) return p;
    void *q = malloc(n);
    if (!q) return NULL;
    memcpy(q, p, have);
    free(p);
    return q;
}

void *efi_alloc_aligned(size_t n, size_t align)
{
    char *p = (char *)malloc(n + align);
    if (!p) return NULL;
    return (void *)(((uintptr_t)p + align - 1) & ~(uintptr_t)(align - 1));
}

size_t efi_mem_total(void) { return totalBytes; }
uint64_t efi_mem_top(void) { return topAddr; }
void efi_mem_release(void)
{
    for (int i = 0; i < nSegs; i++) gBS->FreePages(segs[i].base, segs[i].pages);
    nSegs = 0; totalBytes = freeBytes = 0;
    for (int i = 0; i < NBINS; i++) bins[i] = NULL;
}
size_t efi_mem_free(void) { return freeBytes; }

void efi_mem_init(void)
{
    UINTN mapSize = 0, key, dsz; uint32_t dver;
    gBS->GetMemoryMap(&mapSize, NULL, &key, &dsz, &dver);
    mapSize += 16 * dsz;
    void *map = NULL;
    if (gBS->AllocatePool(EfiLoaderData, mapSize, &map) != EFI_SUCCESS) { efi_fatal("GetMemoryMap: kein Speicher"); }
    if (gBS->GetMemoryMap(&mapSize, (EFI_MEMORY_DESCRIPTOR *)map, &key, &dsz, &dver) != EFI_SUCCESS) { efi_fatal("GetMemoryMap fehlgeschlagen"); }

    typedef struct { uint64_t base, pages; } reg;
    static reg r[512]; int n = 0; uint64_t convPages = 0;
    for (UINTN off = 0; off + sizeof(EFI_MEMORY_DESCRIPTOR) <= mapSize && n < 512; off += dsz) {
        EFI_MEMORY_DESCRIPTOR *d = (EFI_MEMORY_DESCRIPTOR *)((char *)map + off);
        if (d->Type != 11 && d->Type != 12 && d->Type != 13 && d->Type != 0) {            /* alles echte RAM (nicht MMIO/Port/Pal/Reserved) */
            uint64_t e = d->PhysicalStart + d->NumberOfPages * 4096; if (e > topAddr) topAddr = e; }
        if (d->Type != EfiConventionalMemory || d->NumberOfPages < 64 || d->PhysicalStart < 0x100000) continue;
        r[n].base = d->PhysicalStart; r[n].pages = d->NumberOfPages; n++; convPages += d->NumberOfPages;
    }
    gBS->FreePool(map);
    for (int i = 1; i < n; i++) { reg t = r[i]; int j = i - 1; while (j >= 0 && r[j].base < t.base) { r[j + 1] = r[j]; j--; } r[j + 1] = t; }   /* hohe Adressen zuerst: unterer Speicher bleibt fuer Treiber (DMA) frei */

    uint64_t reserve = convPages / 6; if (reserve < (48ull << 20) / 4096) reserve = (48ull << 20) / 4096; if (reserve > convPages / 2) reserve = convPages / 2;
    uint64_t want = convPages - reserve, got = 0;
#ifdef EFI_ARENA_MAX_MB            /* Launcher: nur ein kleiner Teil des RAMs, der Rest bleibt fuer das gestartete Spiel frei */
    if (want > (uint64_t)EFI_ARENA_MAX_MB * 256) want = (uint64_t)EFI_ARENA_MAX_MB * 256;
#endif
    for (int i = 0; i < n && got < want; i++) {
        uint64_t pg = r[i].pages; if (pg > want - got) pg = want - got;
        EFI_PHYSICAL_ADDRESS addr = r[i].base + (r[i].pages - pg) * 4096;      /* vom Ende der Region nehmen */
        if (nSegs < 512 && gBS->AllocatePages(AllocateAddress, EfiLoaderData, pg, &addr) == EFI_SUCCESS) { segs[nSegs].base = addr; segs[nSegs].pages = pg; nSegs++; seg_add((void *)addr, pg * 4096); got += pg; }
    }
    if (totalBytes < (16u << 20)) efi_fatal("Zu wenig freier Speicher (mindestens 64 MB noetig, besser 1 GB: qemu -m 2G)");
}
