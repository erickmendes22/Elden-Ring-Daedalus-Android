#include "elden_feed131.h"
#include <cassert>
int main() {
    EldenFeed131::Window w;
    w.Configure(32,64,4); w.adaptive=true;
    for (int i=0;i<31;++i) assert(!w.Probe(false,false,0,true,false));
    assert(w.Probe(false,false,0,true,false));
    assert(!w.Accept(2)); assert(w.Accept(1)); w.Sent(false);
    for (int i=0;i<63;++i) assert(!w.Probe(false,false,0,true,false));
    assert(w.Probe(false,false,0,true,false));
    assert(!w.Accept(1)); assert(w.Accept(0)); w.Sent(false);
    for (int i=0;i<500;++i) {
        if(w.Probe(false,true,200,true,false) && w.Accept(1)) w.Sent(false);
    }
    assert(w.sent==4);
    EldenFeed131::Window t;
    t.Configure(1,64,4);
    for(unsigned i=0;i<100;++i) assert(!t.Probe(false,true,127,true,false));
    assert(t.Probe(false,true,128,true,false));
    assert(t.Accept(0)); t.Sent(false);
    assert(!t.open_used);
}
