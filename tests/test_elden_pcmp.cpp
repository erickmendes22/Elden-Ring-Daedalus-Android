// SPDX-License-Identifier: GPL-3.0-or-later
// Compare the bundled helper's result and four flags against SSE4.2.
#include <nmmintrin.h>
#include <cassert>
#include <cstdint>
#include <random>
#include <cstdio>

extern "C" uint32_t bbr_vpcmpestrx(uint64_t, uint64_t, uint64_t, uint64_t,
                                    uint64_t, uint64_t, uint32_t);
template<int ctl> void test(std::mt19937_64& rng) {
    for (int i=0; i<1024; ++i) {
        uint64_t a=rng(), b=rng(), c=(i%4 ? rng() : a), d=(i%3 ? rng() : b);
        int x=int(rng()%41)-20, y=int(rng()%41)-20;
        if (i%17==0) x=INT32_MIN;
        auto l=_mm_set_epi64x(b,a), r=_mm_set_epi64x(d,c);
        uint32_t m=_mm_cvtsi128_si32(_mm_cmpestrm(l,x,r,y,ctl));
        uint32_t flags=8*_mm_cmpestrs(l,x,r,y,ctl)+4*_mm_cmpestrz(l,x,r,y,ctl)
                       +2*_mm_cmpestrc(l,x,r,y,ctl)+_mm_cmpestro(l,x,r,y,ctl);
        auto expected=m|(flags<<28);
        assert(bbr_vpcmpestrx(a,b,c,d,UINT64_C(0x1234567800000000)|uint32_t(x),
                              uint32_t(y),ctl)==expected);
        assert(bbr_vpcmpestrx(a,b,c,d,x==INT32_MIN ? INT64_MIN : int64_t(x),
                              int64_t(y),ctl|256)==expected);
    }
    if constexpr (ctl>0) test<ctl-1>(rng);
}
int main() {
    if (!__builtin_cpu_supports("sse4.2")) return 77;
    std::mt19937_64 rng(0x17);
    test<63>(rng);
    puts("131072 explicit-length SSE4.2 comparisons passed");
}
