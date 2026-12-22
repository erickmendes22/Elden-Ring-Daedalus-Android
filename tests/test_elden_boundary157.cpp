#include "video_core/renderer_vulkan/elden_feed131.h"
#include <cassert>
#include <cstdio>
#include <algorithm>
int main() {
    using EldenFeed131::Window;
    unsigned checked=0;
    for (unsigned a=0;a<=9;++a)
    for (unsigned b=0;b<=9;++b)
    for (unsigned tail:{0u,127u,128u,563u,570u,633u})
    for (unsigned work:{0u,127u,128u,313u})
    for (unsigned flags=0;flags<16;++flags) {
        Window w{};
        w.sent=(flags&1)?w.limit:1;
        w.open_used=flags&2;
        w.last=256; w.last_geometry=100;
        w.packets=w.last+((flags&4)?127:512); w.geometry=100+work;
        const bool drain=flags&8;
        const bool allowed=w.Boundary157(a,b,drain,tail);
        assert(allowed==(a>=3&&a<=8&&b<=8&&a!=b&&(!drain||tail>=128)&&
            !(flags&7)&&work>=128));
        if (allowed) {
            w.Sent(true,0);
            w.packets+=200; w.geometry+=200;
            assert(!w.Boundary157(a,b,drain,tail));
        }
        ++checked;
    }
    printf("boundary cases=%u\n",checked);
}
