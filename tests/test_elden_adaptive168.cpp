// SPDX-License-Identifier: GPL-2.0-or-later
#include "video_core/renderer_vulkan/elden_feed131.h"
#include <cassert>
using namespace EldenFeed131;
int main() {
    History168 h{};
    for (int i=0;i<5000;i++) {
        assert(!h.Eligible());
        h.Complete(false);
    }
    h.Complete(true);
    for(int i=0;i<4;i++) {
        assert(h.Eligible());
        h.Complete(false);
    }
    assert(!h.Eligible());
    h.Complete(true);
    assert(h.Eligible());
    for(unsigned prev=0;prev<=1024;prev++) {
        Window w{};
        w.compact168=h.Compact(prev);
        bool small=prev>=752 && prev<=816;
        assert(w.compact168==small);
        w.geometry=417; w.packets=560;
        assert(w.Middle166(false,0,1,true,true)==small);
        assert(!w.Middle166(false,0,3,true,true));
        assert(!w.Middle166(false,0,2,true,false));
        assert(!w.Middle166(true,127,0,true,true));
        assert(!w.Middle166(false,0,1,false,true));
        w.geometry=483;
        assert(w.Middle166(false,0,1,true,true));
        w.Sent(true,1);
        assert(!w.Middle166(false,0,1,true,true));
        w.geometry=787; w.packets=960;
        assert(w.Tail167(true,128,1,true,true)==small);
        assert(!w.Tail167(true,127,1,true,true));
        assert(!w.Tail167(false,128,1,true,true));
        assert(!w.Tail167(true,128,3,true,true));
        assert(!w.Tail167(true,128,1,false,true));
        w.Sent(true,1);
        w.geometry+=35; w.packets+=36;
        assert(!w.Tail167(true,500,1,true,true));
    }
}
