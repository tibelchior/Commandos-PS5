/* The guest's 4 GiB on the console (from Sims-PS5, after UT3-PS5): a reserved virtual range at RECOMP_MEM_BASE, and
 * what the game reserves is backed by direct memory in 64 KiB units. Backing stays mapped; release zeroes. */
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ps5platform/shm.h>
#include "guestmem.h"

#define CHUNK 0x10000u
#define SPAN 0x100000000ull
#define MAX_RUN (64u * 1024 * 1024)

static uint8_t *base;
static uint8_t mapped[SPAN / CHUNK];
static uint64_t backed;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

extern int sceKernelReserveVirtualRange(void **addr, size_t len, int flags, size_t alignment);
extern int sceKernelMunmap(void *addr, size_t len);

uint8_t *ps5_guest_reserve(void)
{
    void *at = (void *)(uintptr_t)RECOMP_MEM_BASE;   /* the lifted code has this address built in */
    int rc = sceKernelReserveVirtualRange(&at, SPAN, 0, CHUNK);
    fprintf(stderr, "[mem] reserve 4 GiB at %llx: 0x%x -> %p\n", (unsigned long long)RECOMP_MEM_BASE, (unsigned)rc, rc ? NULL : at);
    if (!rc && at == (void *)(uintptr_t)RECOMP_MEM_BASE) return base = at;
    if (!rc) sceKernelMunmap(at, SPAN);
    return NULL;
}

int ps5_guest_commit(uint32_t addr, uint64_t len)
{
    if (!len) return 0;
    uint64_t c = addr / CHUNK, last = ((uint64_t)addr + len + CHUNK - 1) / CHUNK;
    if (last > SPAN / CHUNK) last = SPAN / CHUNK;
    pthread_mutex_lock(&lock);
    while (c < last) {
        if (mapped[c]) { ++c; continue; }
        uint64_t e = c;
        while (e < last && !mapped[e] && (e - c) * CHUNK < MAX_RUN) ++e;
        uint8_t *at = base + c * CHUNK;
        size_t n = (size_t)(e - c) * CHUNK;
        struct ps5_shm shm;
        void *view = NULL;
        int rc = ps5_shm_create(n, &shm);
        if (!rc) {
            rc = ps5_shm_map(&shm, 0, n, at, PS5_SHM_READ | PS5_SHM_WRITE, PS5_SHM_FIXED, &view);
            if (!rc && view != (void *)at) rc = PS5_SHM_NO_PLACE;
        }
        if (rc) {
            fprintf(stderr, "[mem] commit %08llx+%zx failed: 0x%x (%llu MiB backed)\n", (unsigned long long)(c * CHUNK), n,
                    (unsigned)rc, (unsigned long long)(backed >> 20));
            pthread_mutex_unlock(&lock);
            return -1;
        }
        memset(at, 0, n);   /* direct memory is handed out as it was released */
        for (uint64_t k = c; k < e; ++k) mapped[k] = 1;
        backed += n;
        c = e;
    }
    pthread_mutex_unlock(&lock);
    return 0;
}

/* Zeroes the backed parts of the range; unbacked chunks are zero when backed later. */
void ps5_guest_zero(uint32_t addr, uint64_t len)
{
    uint64_t p = addr, end = (uint64_t)addr + len;
    while (p < end) {
        uint64_t c = p / CHUNK, next = (c + 1) * CHUNK;
        if (next > end) next = end;
        if (mapped[c]) memset(base + p, 0, (size_t)(next - p));
        p = next;
    }
}

unsigned ps5_guest_backed_mib(void) { return (unsigned)(backed >> 20); }
