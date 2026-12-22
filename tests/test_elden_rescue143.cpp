#include "elden_feed131.h"
#include <cassert>
#include <random>
using EldenFeed131::Window;
struct Original {
 unsigned packets{},next{32},last{},sent{},geometry{};
 bool open_used{};
 bool Probe(bool g,bool draining,unsigned left,bool closed,bool split) {
  ++packets; geometry+=g;
  if(sent>=4||packets<next||geometry>704||(draining&&left<128))return false;
  if(!closed&&(!split||open_used||geometry<96||geometry>608))return false;
  next=packets+32;return true;
 }
 bool Accept(unsigned p)const{return p<=1&&(!sent||!p||packets-last>=160);}
 void Sent(bool open){++sent;last=packets;next=packets+64;open_used|=open;}
};
int main() {
 std::mt19937 rng(143);
 for(unsigned n=0;n<3000;++n){
  Window w; w.Configure(32,64,4);w.adaptive=true;
  Original b;
  for(unsigned i=0;i<1400;++i){
   bool g=rng()%3, draining=i>900, closed=rng()%17==0, split=rng()%3==0;
   unsigned left=1400-i,pending=rng()%7;
   bool x=w.Probe(g,draining,left,closed,split), y=b.Probe(g,draining,left,closed,split);
   assert(x==y);
   if(x){assert(w.Accept(pending)==b.Accept(pending));if(w.Accept(pending)){w.Sent(!closed,pending);b.Sent(!closed);}}
   assert(w.packets==b.packets&&w.geometry==b.geometry&&w.sent==b.sent&&w.next==b.next);
  }
 }
 for(unsigned n=0;n<3000;++n){
  Window w;w.Configure(32,64,4);w.adaptive=true;w.extra_pending_limit=4;w.extra_limit=3;w.extra_gap=96;w.extra_min_packets=256;
  unsigned rescue=0;
  for(unsigned i=0;i<1600;++i){
   bool g=rng()%3,draining=i>1200,closed=rng()%9==0,task=rng()%4==0;
   unsigned left=1600-i, pending=rng()%9,old=w.packets;
   auto before=w.next;
   bool probe=task?(closed&&w.ProbeTask(draining,left)):w.Probe(g,draining,left,closed,false);
   if(task) assert(w.next==before);
   assert(w.packets==old+!task);
   if(probe){
    assert(closed&&(!draining||left>=128)&&w.geometry<=704);
    if(w.Accept(pending)){
     assert(pending<=4);
     if(pending>1){assert(rescue<3);assert(w.packets-w.last>=(w.sent?96:256));++rescue;}
     w.Sent(false,pending);
    }
   }
   assert(w.extra_sent==rescue&&w.sent<=4);
  }
 }
}
