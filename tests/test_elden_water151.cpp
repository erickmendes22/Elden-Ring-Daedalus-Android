// SPDX-License-Identifier: GPL-2.0-or-later
#include "video_core/renderer_vulkan/elden_water151.h"
#include "video_core/renderer_vulkan/elden_vrs119.h"
#include <cassert>
#include <cstdio>
using namespace Vulkan::EldenWater151;
int main() {
    unsigned eligible=0;
    for (unsigned i=0;i<(1u<<13);++i) {
        const auto b=[&](unsigned n){return (i>>n)&1u?true:false;};
        State s{b(0),b(1),b(2),b(3),b(4),b(5),b(6),b(7),b(8),b(9),b(10),b(11),b(12)};
        bool yes=Eligible(Hash,s);
        assert(yes==(i==8191)); eligible+=yes;
        assert(!Eligible(Hash+1,s));
        assert(!Eligible(Hash+(1ull<<32),s));
        for(unsigned mask=0;mask<8;++mask) assert((yes&&MatchExports(mask))==(i==8191&&mask==3));
    }
    static_assert(!Vulkan::EldenMaterial2x1(Hash));
    assert(eligible==1);
    std::puts("ER151 water: 8192 states, 65536 export-mask combinations, 1 eligible state, exact hash; material list unchanged");
}
