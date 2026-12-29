// SPDX-License-Identifier: GPL-2.0-or-later
#include "video_core/renderer_vulkan/elden_feed131.h"
#include <cassert>
using EldenFeed131::Window;
int main() {
    assert(Window::Dispatch167(0x23a45031,112,63,1));
    assert(Window::Dispatch167(0xc066f397,80,45,1));
    assert(!Window::Dispatch167(0xc066f397,112,63,1));
    assert(!Window::Dispatch167(0x23a45031,112,63,2));
    assert(!Window::Dispatch167(0,80,45,1));
    for (unsigned f=0;f<512;++f) for(unsigned pending=0;pending<5;++pending) {
        Window w{};
        w.Configure(32,64,4);
        w.geometry=f&1?799:912;
        w.packets=1083;
        w.last_geometry=w.geometry-(f&2?127:128);
        w.last=w.packets-(f&4?127:128);
        w.sent=f&8?4:3;
        w.extra_sent=f&16?1:0;
        bool ok=w.Tail167(!(f&32),f&64?127:128,pending,!(f&128),!(f&256));
        assert(ok==(!(f&239) && (pending<2 || (pending==2 && !(f&272)))));
        if(ok) {
            w.Sent(true,pending);
            w.packets+=5;
            assert(!w.Tail167(true,500,0,true,true));
            assert(w.sent<=w.limit && w.extra_sent<=w.extra_limit);
        }
    }
    Window w{};
    w.geometry=877;w.packets=1047;w.Sent(true,0);
    w.geometry=912;w.packets=1083;
    assert(!w.Tail167(true,400,0,true,true));
}
