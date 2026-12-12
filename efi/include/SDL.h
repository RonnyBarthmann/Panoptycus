#ifndef EFI_SDL_SHIM_H
#define EFI_SDL_SHIM_H
/* Minimale SDL-Attrappe: nur Threads, Mutex, Cond, Atomic, Delay, CPU-Zaehler (Rest macht efi/*.c). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define SDLCALL
typedef uint8_t Uint8; typedef uint16_t Uint16; typedef uint32_t Uint32; typedef uint64_t Uint64;
typedef struct SDL_Thread SDL_Thread;
typedef struct SDL_mutex SDL_mutex;
typedef struct SDL_cond SDL_cond;
typedef struct SDL_Window SDL_Window;
typedef struct { volatile int value; } SDL_atomic_t;
typedef int (*SDL_ThreadFunction)(void *);
SDL_Thread *SDL_CreateThread(SDL_ThreadFunction fn, const char *name, void *data);
void SDL_WaitThread(SDL_Thread *t, int *status);
SDL_mutex *SDL_CreateMutex(void);
void SDL_DestroyMutex(SDL_mutex *m);
int SDL_LockMutex(SDL_mutex *m);
int SDL_UnlockMutex(SDL_mutex *m);
SDL_cond *SDL_CreateCond(void);
void SDL_DestroyCond(SDL_cond *c);
int SDL_CondWait(SDL_cond *c, SDL_mutex *m);
int SDL_CondSignal(SDL_cond *c);
int SDL_CondBroadcast(SDL_cond *c);
int SDL_AtomicAdd(SDL_atomic_t *a, int v);
int SDL_GetCPUCount(void);
void SDL_Delay(Uint32 ms);
#endif
