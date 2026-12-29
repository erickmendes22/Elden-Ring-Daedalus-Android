// SPDX-License-Identifier: GPL-2.0-or-later
#include "video_core/renderer_vulkan/elden_feed131.h"
#include <cassert>
#include <limits>
using EldenFeed131::Window;
int main() {
    for (unsigned n=1; n<=4096; ++n) {
        Window w{};
        w.Scale169(n);
        assert(w.leadMin>=48 && w.leadMin<=96);
        assert(w.middleMin>=192 && w.middleMin<=448);
        assert(w.tailMin>=384 && w.tailMin<=800);
        w.geometry=w.leadMin; w.packets=95;
        assert(!w.Lead166(false,0,true,true));
        w.packets=96;
        assert(w.Lead166(false,0,true,true));
        assert(!w.Lead166(false,3,true,true));
        assert(!w.Lead166(true,0,true,true));
        assert(!w.Lead166(false,0,false,true));
        w.SentLead166(0);
        w.geometry=w.middleMin; w.packets+=192;
        assert(w.Middle166(false,0,1,true,true)==(w.geometry-w.last_geometry>=192));
        assert(!w.Middle166(false,0,3,true,true));
        assert(!w.Middle166(true,127,1,true,true));
        w.geometry=w.tailMin; w.packets+=200;
        assert(w.Tail167(true,128,0,true,true));
        assert(!w.Tail167(true,127,0,true,true));
        assert(!w.Tail167(false,128,0,true,true));
        assert(!w.Tail167(true,128,2,true,false));
        assert(!w.Tail167(true,128,0,false,true));
        w.sent=w.limit;
        assert(!w.Tail167(true,128,0,true,true));
    }
    Window w{};
    w.Scale169(std::numeric_limits<unsigned>::max());
    assert(w.leadMin==96 && w.middleMin==448 && w.tailMin==800);
    EldenFeed131::History168 history{};
    for(int i=0;i<4;++i) history.Second169(true,false);
    history.Second169(true,true);
    assert(history.misses==0 && history.delayed==0);
    for(int i=0;i<5;++i) history.Second169(true,false);
    assert(history.delayed==16);
    history.Second169(false,false);
    assert(history.delayed==16);
    for(int i=0;i<16;++i) history.Second169(true,false);
    assert(history.delayed==0);
    assert(w.Dispatch169(true,0xc066f397,80,45,1));
    w.delay169=true;
    assert(w.Dispatch169(true,0x23a45031,112,63,1));
    ++w.tailProbes169;
    assert(!w.Dispatch169(true,0xc066f397,80,45,1));
    assert(w.Dispatch169(false,0xc066f397,80,45,1));
    assert(!w.Dispatch169(false,0xc7b60a5a,40,23,1));
    assert(!w.Dispatch169(true,0xc7b60a5a,40,22,1));
    assert(w.Dispatch169(true,0xc7b60a5a,40,23,1));
    assert(!w.Dispatch169(true,0xc7b60a5a,40,23,1));
    ++w.tailProbes169;
    assert(!w.Dispatch169(true,0x23a45031,112,63,1));
}
