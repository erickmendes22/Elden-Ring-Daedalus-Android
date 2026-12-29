#pragma once
#include <cstdint>
#include <cstdio>
#include <pthread.h>
#include <time.h>

namespace ErSync174 {
enum Kind : uint8_t { Other, MutexCond, SemaphoreEvent, RwLock };
struct Counters {
    uint64_t start{}, calls[4]{}, sampledNs[4]{};
    unsigned samples[4]{}, rng{174}, untilSample{1};
    static uint64_t now() {
        timespec ts{};
        clock_gettime(CLOCK_MONOTONIC, &ts);
        return uint64_t(ts.tv_sec)*1000000000ull+ts.tv_nsec;
    }
    uint64_t begin(unsigned kind) {
        ++calls[kind];
        // One countdown in the existing host TLS. Jitter avoids phase
        // locking the sampler to a repeated job or a lock/unlock pair.
        if (--untilSample) return 0;
        rng = 1664525u*rng+1013904223u;
        untilSample=64+(rng >> 25);
        const auto t=now();
        if (!start) start=t;
        return t;
    }
    // Elapsed host-call time includes blocking and descheduling. Do not
    // add to frame time. Sample only, and report outside all guest locks
    // acquired internally by the dispatcher.
    void finish(unsigned kind, uint64_t t) {
        auto end=now();
        sampledNs[kind]+=end-t;
        ++samples[kind];
        if (end-start<5000000000ull) return;
        char name[32]="unknown";
        pthread_getname_np(pthread_self(),name,sizeof(name));
        std::printf("ER174 sync thread=%s seconds=%.3f mutexCond=%llu semFlag=%llu rw=%llu "
                    "samples=%u/%u/%u sampledUs=%llu/%llu/%llu\n",name,(end-start)/1e9,
                    (unsigned long long)calls[1],(unsigned long long)calls[2],(unsigned long long)calls[3],
                    samples[1],samples[2],samples[3],(unsigned long long)(sampledNs[1]/1000),
                    (unsigned long long)(sampledNs[2]/1000),(unsigned long long)(sampledNs[3]/1000));
        const auto seed=rng;
        *this={};
        rng=seed;
        start=end;
    }
};
} // namespace ErSync174
