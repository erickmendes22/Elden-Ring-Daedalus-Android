#include "bbport_gc_budget.h"
#include <cassert>
#include <cstdio>
#include <cstdint>
#ifdef ER17_TILES
#include "er16_tiling.h"
#endif
int main() {
    using BbGcBudget::ProtectHot;
    assert(!ProtectHot(true, 500, 1024));
    assert(!ProtectHot(false, 768, 1024));
    assert(ProtectHot(false, 767, 1024));
    assert(!ProtectHot(false, 0, 0));
#ifdef ER17_TILES
    er16::TileCache<uint64_t,2> cache{};
    unsigned hits=0;
    for (unsigned i=0;i<2247*150;i++) {
        er16::TileKey k{1280,720,131072+(i%8)*4096,65536,32,32,16416,16384,32};
        uint64_t out[2]{};
        if (!cache.get(k,out)) {
            out[0]=k.full_pixels;out[1]=k.avoid_pixels;
            cache.put(k,out);
        } else ++hits;
        assert(out[0]==k.full_pixels && out[1]==k.avoid_pixels);
        k.pipes=16;
        assert(!cache.get(k,out));
    }
    printf("synthetic repeated 720p keys: hits %u/%u\n",hits,2247*150);
    assert(hits==2247*150-8);
#endif
}
