#include "video_core/renderer_vulkan/elden_feed131.h"
#include <cassert>
#include <cstdio>
int main() {
    unsigned cases=0;
    for (unsigned f=0;f<128;f++)
    for (unsigned pending=0;pending<6;pending++)
    for (unsigned geometry=0;geometry<=912;geometry++) {
        EldenFeed131::Window w;
        w.Configure(32,64,4);
        w.extra_limit=3;
        w.open_used=f&1;
        w.packets=geometry+128;
        w.geometry=geometry;
        w.sent=f&2?4:1;
        w.extra_sent=f&4?3:0;
        bool draining=f&8,ready=f&16,rescue=f&32;
        unsigned left=f&64?128:127;
        bool ok=w.CopyBoundary159(draining,left,pending,ready,rescue);
        assert(ok==(!(f&3)&&ready&&geometry>=128&&
            (draining?left>=128:geometry>=512)&&
            (pending<2||(pending==2&&rescue&&!(f&4)))));
        if(ok){
            w.Sent(true,pending);
            assert(!w.CopyBoundary159(true,500,0,true,true));
            assert(!w.Boundary157(3,5,true,500));
        }
        ++cases;
    }
    printf("%u checks passed\n",cases);
}
