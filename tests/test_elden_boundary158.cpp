#include "video_core/renderer_vulkan/elden_feed131.h"
#include <cassert>
#include <cstdio>
int main(){
 unsigned tests=0;
 for(unsigned f=0;f<64;++f)for(unsigned q=0;q<6;++q)
 for(unsigned n=0;n<5;++n)for(unsigned e=0;e<=n&&e<=3;++e){
  EldenFeed131::Window w;
  w.Configure(32,64,4);w.extra_limit=3;w.sent=n;w.extra_sent=e;
  w.open_used=f&1;w.geometry=128;w.last_geometry=f&2?128:0;
  bool draining=f&4,submitted=f&8,rescue=f&16,copy=f&32;
  bool held=w.HoldCopy158(copy,q);
  assert(held==(copy&&q>=2&&n>0&&!(f&1)&&(f&2)));
  bool accept=w.Admit158(q,draining,submitted,rescue);
  if(q==2) assert(accept==(draining&&submitted&&rescue&&e<3&&n<4&&!(f&1)));
  else assert(accept==(q==0||(q==1&&draining)));
  if(accept&&w.Boundary157(3,5,draining,337)){
    w.Sent(true,q);assert(w.sent<=4&&w.extra_sent<=3);
    assert(!w.Boundary157(5,3,draining,200));
  }
  ++tests;
 }
 printf("PASS %u cases\n",tests);
}
