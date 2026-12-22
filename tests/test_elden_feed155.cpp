#include "video_core/renderer_vulkan/elden_feed131.h"
#include <cassert>
int main() {
    unsigned hits = 0;
    for (unsigned flags=0; flags<8; ++flags)
    for (unsigned n=0;n<512;n++)
    for (unsigned q=0;q<6;q++)
    for (unsigned g=0;g<128;g++) {
        EldenFeed131::Window w;
        w.packets=n; w.sent=flags&1; w.geometry=g;
        const bool earlier=w.Early155(q,flags&2,flags&4);
        assert(earlier==(flags==6 && n>=128 && n<256 && q==2 && g<=96));
        w.extra_min_packets=earlier?128:256;
        w.extra_pending_limit=4;
        if(earlier) {assert(w.Accept(q)); ++hits;}
    }
    assert(hits==128*97);
}
