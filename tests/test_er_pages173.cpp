// SPDX-License-Identifier: GPL-2.0-or-later
#include "video_core/page_storage173.h"
#include <cassert>
#include <cstdint>
#include <random>
struct Page {
    unsigned char writes:7;
    unsigned char reads:1;
};
int main(){
    constexpr unsigned n=1u<<20;
    std::mt19937 rng(173);
    for(unsigned cycle=0;cycle<8;++cycle) {
        VideoCore::PageWatchers::CounterTable<Page,n> pages(true);
        VideoCore::PageWatchers::CounterTable<Page,n> reference(false);
        for(unsigned i=0;i<n;++i) assert(!pages[i].writes && !pages[i].reads);
        for(unsigned j=0;j<n;++j){
            unsigned i=rng()%n;
            auto& a=pages[i];auto& b=reference[i];
            a.reads=b.reads=rng()%2;
            a.writes=b.writes=rng()%128;
        }
        for(unsigned i=0;i<n;++i){
            assert(pages[i].reads==reference[i].reads);
            assert(pages[i].writes==reference[i].writes);
        }
    }
}
