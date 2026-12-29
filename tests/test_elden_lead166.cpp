#include "elden_feed131.h"
#include <cassert>
#include <cstdio>
using EldenFeed131::Window;
int main() {
    for(unsigned flags=0;flags<128;flags++) for(unsigned g=0;g<600;g++) {
        Window w{};
        w.geometry=g; w.packets=g+128; w.extra_limit=3;
        w.open_used=flags&1; w.lead166=flags&2;
        w.sent=(flags&4)?2:0;
        auto pending=(flags>>3)&3;
        bool draining=flags&32, submitted=flags&64;
        auto ok=w.Lead166(draining,pending,submitted,true);
        assert(ok==(g>=96 && g<256 && !(flags&7) && !draining && submitted && pending<=2));
        if(ok) {
            if(pending==2) assert(!w.Lead166(false,2,true,false));
            w.SentLead166(pending);
            assert(!w.Lead166(false,0,true,true));
            assert(!w.CopyBoundary159(false,0,0,true,true));
            w.geometry=514;w.packets=684;
            assert(w.CopyBoundary159(false,0,0,true,true));
        }
    }
    Window w{};
    w.extra_sent=1;w.geometry=w.packets=128;
    assert(!w.Lead166(false,2,true,true));
    w.last_geometry=100;
    assert(!w.Lead166(false,0,true,true));

    Window z{};
    z.Configure(32,64,4);z.extra_limit=3;
    z.geometry=98;z.packets=239;
    z.SentLead166(2);
    z.geometry=483;z.packets=640;
    assert(z.Middle166(false,0,2,true,true));
    assert(!z.Middle166(true,127,0,true,true));
    assert(!z.Middle166(false,0,3,true,true));
    assert(!z.Middle166(false,0,2,false,true));
    assert(!z.Middle166(false,0,2,true,false));
    z.Sent(true,2); z.middle166=true;
    z.geometry=877;z.packets=1047;
    assert(!z.Middle166(false,0,0,true,true));
    assert(z.Finish166(3,5,true,128));
    assert(!z.Finish166(3,5,false,128));
    assert(!z.Finish166(3,5,true,127));
    assert(!z.Finish166(3,3,true,128));
    assert(!z.AllowFinish166(3,true,true));
    assert(!z.AllowFinish166(2,false,true));
    assert(z.AllowFinish166(2,true,true));
    z.extra_sent=3;
    assert(!z.AllowFinish166(2,true,true));
    z.sent=z.limit;
    assert(!z.Finish166(3,5,true,128));
}
