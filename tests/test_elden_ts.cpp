#include "video_core/renderer_vulkan/elden_ts.h"
#include "video_core/renderer_vulkan/elden_native_scene.h"
#include <cassert>
int main() {
    using namespace Vulkan;
    for (auto h : {0x9b4c8ae2u,0x8822fc3bu,0x4e76b84du}) {
        assert(EldenTS::Target(h,2) && !EldenTS::Target(h,1));
    }
    for (auto h : {0x59cb600au,0x0bb112c6u,0x4a5e0253u,0x6a992041u})
        assert(EldenTS::Target(h,1) && !EldenTS::Target(h,2));
    for (auto h : {0xb572822eu,0x455f6cb8u,0x9c0e8998u,0xfa791ab8u,0x0709c795u,0xc2f0f4b9u,
                   0x3abd27d9u,0x75200472u,0xe9f9fd86u})
        assert(!EldenTS::Target(h,3));
    assert(!EldenTS::Target(0x2ca4a789u,3));
    for (const auto& r : EldenTS::Rules) {
        assert(!EldenTS::Target(r.fs,0));
        if (!r.colors) {
            assert(EldenTS::Match(r.fs,r.vs,0,0,0,0));
            assert(!EldenTS::Match(r.fs,r.vs,1,10,4,5));
            continue;
        }
        assert(EldenTS::Alpha(r.colors,r.src,r.dst));
        assert(EldenTS::Match(r.fs,r.vs,r.colors,r.format,r.src,r.dst));
        assert(!EldenTS::Match(r.fs,r.vs,r.colors,r.format,r.src,1));
    }
    assert(EldenTS::Alpha(1,1,5) && EldenTS::Alpha(1,4,5));
    assert(!EldenTS::Alpha(1,4,1) && !EldenTS::Alpha(1,1,0));
    assert(!EldenTS::Alpha(0,1,5) && !EldenTS::Alpha(2,4,5));
    for (unsigned op : {252u,5380u,4416u,99u,207u,215u}) {
        unsigned module[]{0x07230203,0,0,1,0,(1u<<16)|op};
        assert(!EldenTS::EligibleCode(module));
    }
    assert(!NativeScene::Target(0xfa791ab8u));
    assert(EldenTS::Lower({}).empty());
    unsigned bad[]{0x07230203,0,0,0,0,0};
    assert(EldenTS::Lower(bad).empty());
}
