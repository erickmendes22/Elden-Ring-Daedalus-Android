// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <stdint.h>
#include <time.h>
#include <sched.h>
#include <errno.h>

typedef struct {
    uint64_t site, first, last, calls, parks, report;
    unsigned count;
} ErYieldState;

static inline uint64_t er_yield_ns(void) {
    struct timespec t;
    if(clock_gettime(CLOCK_MONOTONIC,&t)) return 0;
    return (uint64_t)t.tv_sec*1000000000ull+(uint64_t)t.tv_nsec;
}

// Only repeated guest yields at the same return PC qualify. An isolated
// yield, a short synchronization or a new frame keeps scheduler semantics.
static inline int er_yield_park(ErYieldState *s,uint64_t pc,uint64_t now) {
    if (!pc || !now || pc!=s->site || now-s->last>16000) {
        s->site=pc;
        s->first=now;
        s->count=0;
    }
    s->last=now;
    if (++s->count<64 || now-s->first<40000) return 0;
    s->count=0;
    s->first=now;
    return 1;
}

static inline void er_guest_yield(ErYieldState *s,uint64_t pc) {
    const int saved=errno;
    const uint64_t now=er_yield_ns();
    ++s->calls;
    if(er_yield_park(s,pc,now)) {
        const struct timespec nap={0,5000};
        if(nanosleep(&nap,NULL)==0) ++s->parks;
        else sched_yield();
    } else sched_yield();
    errno=saved;
}
