// SPDX-License-Identifier: GPL-2.0-or-later
#include "video_core/buffer_cache/elden_dma148.h"
#include "video_core/renderer_vulkan/elden_feed131.h"
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <random>
#include <vector>
using U = std::uint64_t;
constexpr unsigned shift=14, pageblocks=256, pages=8, blocks=pages*pageblocks;
struct Range {U start,end;};
struct Arena {U cpu_addr,size_bytes,bda;};
int main() {
    std::mt19937 rng(148);
    U tested=0, skipped=0, activated=0;
    for (unsigned round=0;round<4000;++round) {
        std::array<Arena,pages> arenas{};
        std::array<const Arena*,pages> map{};
        std::array<U,blocks> eager{}, lazy{};
        std::array<bool,blocks> resident{};
        for (unsigned p=0;p<pages;++p) {
            arenas[p]={U(p*pageblocks)<<shift,U(pageblocks)<<shift,0x10000000ULL+U(p)*0x1000000};
            map[p]=&arenas[p];
        }
        Arena merged{U(2*pageblocks)<<shift,U(3*pageblocks)<<shift,0x80000000ULL};
        bool enabled=false;
        EldenFeed131::Window feed;
        feed.Configure(32,64,4);feed.adaptive=true;feed.extra_pending_limit=4;
        feed.extra_limit=3;feed.extra_gap=96;feed.extra_min_packets=256;
        const auto lookup=[&](U b) {return map[b/pageblocks];};
        const auto bda=[&](U b){const auto* a=lookup(b);return a->bda+(b<<shift)-a->cpu_addr;};
        const auto rebuild=[&] {
            std::vector<Range> ranges;
            // Intentionally coalesce across different arena boundaries.
            for (U b=0;b<blocks;) {
                if (!resident[b]) {++b;continue;}
                U e=b+1;while(e<blocks&&resident[e])++e;
                ranges.push_back({b,e});b=e;
            }
            const bool ok=EldenDma148::Rebuild(ranges,shift,lookup,[&](const Arena* a,U start,U end) {
                for(U b=start;b<end;++b)lazy[b]=a->bda+(b<<shift)-a->cpu_addr;
            });
            assert(ok);
            assert(lazy==eager);
        };
        const unsigned draws=1278+round%2;
        for (unsigned d=0;d<draws;++d) {
            if (d==300) {
                for(unsigned p=2;p<5;++p) map[p]=&merged;
                for(U b=2*pageblocks;b<5*pageblocks;++b) if(resident[b]) {
                    eager[b]=bda(b);if(enabled)lazy[b]=eager[b];else ++skipped;
                }
            }
            if (d%17==0) {
                const U begin=rng()%blocks,end=std::min<U>(blocks,begin+1+rng()%64);
                for(U b=begin;b<end;++b) if(!resident[b]) {
                    resident[b]=true;eager[b]=bda(b);
                    if(enabled)lazy[b]=eager[b];else ++skipped;
                }
            }
            // 1/3 never need DMA, others first need it before or after relocation.
            if (!enabled && ((round%3==1&&d==200)||(round%3==2&&d==900))) {
                rebuild();enabled=true;++activated;
            }
            if(enabled) {
                const U b=rng()%blocks;
                assert(lazy[b]==eager[b]);
            }
            const bool closed=(rng()%9)==0;
            const bool ok=feed.Probe(d%3!=0,d>1100,draws-d,closed,false);
            const unsigned pending=rng()%7;
            if(ok&&feed.Accept(pending))feed.Sent(false,pending);
            assert(feed.sent<=4&&feed.extra_sent<=3);
            ++tested;
        }
        if(enabled) assert(lazy==eager);
        else for(U v:lazy)assert(v==0);
    }
    // Missing mappings must not silently become null or stale addresses.
    const std::array<Range,1> invalid{{{0,1}}};
    assert(!EldenDma148::Rebuild(invalid,shift,[](U)->const Arena*{return nullptr;},
                                [](const Arena*,U,U){assert(false);}));
    std::printf("ER148: %llu draws, %llu deferred entry updates, %llu activations, identical mappings\n",
                (unsigned long long)tested,(unsigned long long)skipped,(unsigned long long)activated);
}
