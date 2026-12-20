// SPDX-License-Identifier: GPL-2.0-or-later
#define _POSIX_C_SOURCE 200809L
#include "../src/er_yield.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
static uint64_t cpu(void){
    struct timespec t;
    assert(!clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t));
    return (uint64_t)t.tv_sec*1000000000+t.tv_nsec;
}
int main(int argc,char**argv){
    ErYieldState p={0};
    for(unsigned i=0;i<63;i++)assert(!er_yield_park(&p,42,1000+i*1000));
    assert(er_yield_park(&p,42,64000));
    for(unsigned i=0;i<512;i++)assert(!er_yield_park(&p,42+(i&1),65000+i*1000));
    for(unsigned i=0;i<512;i++)assert(!er_yield_park(&p,42,1000000+i*100000));
    for(unsigned i=0;i<512;i++)assert(!er_yield_park(&p,0,100000000+i*1000));
    if(argc<2)return 0;
    // A fixed-duration busy wait, not a game benchmark.
    int on=atoi(argv[1]);
    uint64_t start=cpu(),end=er_yield_ns()+250000000;
    do {
        if(on) er_guest_yield(&p,42); else sched_yield();
    } while(er_yield_ns()<end);
    printf("poll on=%d cpu_ms=%.2f parks=%llu\n",on,(cpu()-start)/1e6,(unsigned long long)p.parks);
}
