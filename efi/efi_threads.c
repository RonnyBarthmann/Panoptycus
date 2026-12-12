/* SDL-Threads/Mutex/Cond auf UEFI: jeder Thread laeuft dauerhaft auf einem Hilfsprozessor (AP, EFI_MP_SERVICES).
 * APs duerfen keine Firmware-Dienste aufrufen - Spiel-Worker rechnen nur und benutzen malloc/free (eigener Allocator). */
#include "efi_platform.h"
#include <SDL.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define MAX_APS 255
#define AP_STACK (2u << 20)

typedef struct { UINTN index; int state; /* 0 frei, 1 belegt, 2 defekt */ } Ap;
static EFI_MP_SERVICES_PROTOCOL *mp;
static Ap aps[MAX_APS]; static int nAps;
static int cpuCount = 1;
static volatile int shuttingDown;

struct SDL_Thread {
    SDL_ThreadFunction fn; void *data;
    volatile int done; int ret;
    int ap; EFI_EVENT ev; char *stack;
};

void efi_mp_init(void)
{
    static const EFI_GUID g = EFI_GUID_MP;
    UINTN total = 0, enabled = 0, me = 0;
    EFI_STATUS st = gBS->LocateProtocol(&g, NULL, (void **)&mp);
    if (st != EFI_SUCCESS || !mp) { fprintf(stderr, "MP-Services: nicht vorhanden (0x%llx)\n", (unsigned long long)st); mp = NULL; return; }
    st = mp->GetNumberOfProcessors(mp, &total, &enabled);
    if (st != EFI_SUCCESS) { fprintf(stderr, "MP-Services: GetNumberOfProcessors 0x%llx\n", (unsigned long long)st); mp = NULL; return; }
    mp->WhoAmI(mp, &me);
    fprintf(stderr, "MP-Services: %llu CPUs, %llu aktiv, BSP=%llu\n", (unsigned long long)total, (unsigned long long)enabled, (unsigned long long)me);
    for (UINTN i = 0; i < total && nAps < MAX_APS; i++) {
        EFI_PROCESSOR_INFORMATION pi; memset(&pi, 0, sizeof pi);
        EFI_STATUS ps = mp->GetProcessorInfo(mp, i, &pi);
        fprintf(stderr, "  CPU %llu: status 0x%llx flags 0x%x\n", (unsigned long long)i, (unsigned long long)ps, pi.StatusFlag);
        if (ps != EFI_SUCCESS) continue;
        if (i == me || (pi.StatusFlag & PROCESSOR_AS_BSP_BIT) || !(pi.StatusFlag & PROCESSOR_ENABLED_BIT)) continue;
        aps[nAps].index = i; aps[nAps].state = 0; nAps++;
    }
    cpuCount = nAps + 1;
}

int efi_cpu_count(void) { return cpuCount; }
int efi_ap_free(void) { int n = 0; for (int i = 0; i < nAps; i++) if (aps[i].state == 0) n++; return n; }

static void thread_body(void *p)
{
    SDL_Thread *t = (SDL_Thread *)p;
    uint32_t mxcsr = 0x1F80;
    __asm__ volatile("fninit\n\tldmxcsr %0" : : "m"(mxcsr));
    t->ret = t->fn(t->data);
    __atomic_store_n(&t->done, 1, __ATOMIC_RELEASE);
}
static void ap_entry(void *p)
{
    SDL_Thread *t = (SDL_Thread *)p;
    efi_call_on_stack(thread_body, t, t->stack + AP_STACK - 64);
}

SDL_Thread *SDL_CreateThread(SDL_ThreadFunction fn, const char *name, void *data)
{
    (void)name;
    if (!mp || shuttingDown) return NULL;
    for (int i = 0; i < nAps; i++) {
        if (aps[i].state != 0) continue;
        SDL_Thread *t = calloc(1, sizeof *t);
        if (!t) return NULL;
        t->fn = fn; t->data = data; t->ap = i;
        t->stack = efi_alloc_aligned(AP_STACK, 4096);
        if (!t->stack || gBS->CreateEvent(0, 0, NULL, NULL, &t->ev) != EFI_SUCCESS) { free(t); return NULL; }
        aps[i].state = 1;
        EFI_STATUS s = mp->StartupThisAP(mp, ap_entry, aps[i].index, t->ev, 0, t, NULL);
        if (s != EFI_SUCCESS) { aps[i].state = (s == EFI_NOT_READY) ? 0 : 2; gBS->CloseEvent(t->ev); free(t); return NULL; }
        return t;
    }
    return NULL;
}

void SDL_WaitThread(SDL_Thread *t, int *status)
{
    if (!t) return;
    while (!__atomic_load_n(&t->done, __ATOMIC_ACQUIRE)) __asm__ volatile("pause");
    for (int i = 0; i < 2000; i++) {                      /* warten, bis die Firmware den AP wieder als frei fuehrt */
        if (gBS->CheckEvent(t->ev) == EFI_SUCCESS) break;
        gBS->Stall(1000);
    }
    gBS->CloseEvent(t->ev);
    aps[t->ap].state = 0;
    if (status) *status = t->ret;
    free(t);
}

void efi_mp_shutdown(void) { shuttingDown = 1; }

int SDL_GetCPUCount(void) { return cpuCount; }
void SDL_Delay(Uint32 ms) { efi_spin_us((uint64_t)ms * 1000u); }

/* ---------------- Mutex / Cond ---------------- */
struct SDL_mutex { volatile int l; };
struct SDL_cond { volatile unsigned gen; };

SDL_mutex *SDL_CreateMutex(void) { return calloc(1, sizeof(SDL_mutex)); }
void SDL_DestroyMutex(SDL_mutex *m) { free(m); }
int SDL_LockMutex(SDL_mutex *m)
{
    while (__atomic_exchange_n(&m->l, 1, __ATOMIC_ACQUIRE)) while (__atomic_load_n(&m->l, __ATOMIC_RELAXED)) __asm__ volatile("pause");
    return 0;
}
int SDL_UnlockMutex(SDL_mutex *m) { __atomic_store_n(&m->l, 0, __ATOMIC_RELEASE); return 0; }
SDL_cond *SDL_CreateCond(void) { return calloc(1, sizeof(SDL_cond)); }
void SDL_DestroyCond(SDL_cond *c) { free(c); }
int SDL_CondWait(SDL_cond *c, SDL_mutex *m)
{
    unsigned g = __atomic_load_n(&c->gen, __ATOMIC_ACQUIRE);
    SDL_UnlockMutex(m);
    while (__atomic_load_n(&c->gen, __ATOMIC_ACQUIRE) == g) __asm__ volatile("pause");
    SDL_LockMutex(m);
    return 0;
}
int SDL_CondSignal(SDL_cond *c) { __atomic_add_fetch(&c->gen, 1, __ATOMIC_RELEASE); return 0; }
int SDL_CondBroadcast(SDL_cond *c) { __atomic_add_fetch(&c->gen, 1, __ATOMIC_RELEASE); return 0; }
int SDL_AtomicAdd(SDL_atomic_t *a, int v) { return __atomic_fetch_add(&a->value, v, __ATOMIC_SEQ_CST); }
