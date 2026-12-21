"""Exercise the actual OnSubmit body and SPSC queue. Synthetic CPU costs, no GPU timing."""
from pathlib import Path
import subprocess,tempfile
rv=Path('gpu/shadps4/video_core/renderer_vulkan')
s=(rv/'vk_rasterizer.cpp').read_text()
method=s[s.index('void Rasterizer::OnSubmit()'):s.index('\n}',s.index('void Rasterizer::OnSubmit()'))+2]
begin=method.index('    // Publish the closed tail')
legacy=(method[:begin]+method[method.index('    texture_cache.RunGarbageCollector();'):]).replace('::OnSubmit()', '::Old()')
src=r'''
#include "elden_record_queue.h"
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <vector>
#include <thread>
#include <random>
using Time=std::chrono::steady_clock;
struct BbSettings {bool elden_ring=true; static BbSettings& Get(){static BbSettings b;return b;}};
namespace FrameCapture {bool capture=false; bool Active(){return capture;}}
void work(int us){
 if(!us)return;
 auto till=Time::now()+std::chrono::microseconds(us);
 while(Time::now()<till)std::atomic_signal_fence(std::memory_order_seq_cst);
}
struct Block {
 Block* queue_next=nullptr;
 int n=0,cost=0;
 unsigned serial=0;
 bool Empty()const{return !n;}
 unsigned Size()const{return 8*n;}
};
struct Scheduler {
 EldenCpu::RecordQueue<Block> q;
 std::unique_ptr<Block> current=q.Acquire();
 std::vector<std::unique_ptr<Block>> full;
 unsigned sent=0,done=0,kicks=0;
 bool open=false,deferred=true;
 bool IsRecordingDeferred(){return deferred;}
 bool IsRendering(){return open;}
 void add(int cost){
  if(current->Empty())current->serial=sent;
  current->cost+=cost;++current->n;++sent;
 }
 void KickRecording(bool force){
  assert(force);
  if(!current->Empty()){++kicks;q.Publish(full,current);}
 }
 void Flush(){
  KickRecording(true);q.Drain();assert(done==sent);
 }
 std::thread worker{[this]{
    q.Run([this](Block& b){
     assert(b.serial==done);work(b.cost);done+=b.n;b.n=0;b.cost=0;
    });
 }};
 ~Scheduler(){q.Close();worker.join();}
};
struct Rasterizer{
 Scheduler scheduler;
 int ready_batch{}; unsigned elden_geometry{},delivery_probe{},elden_next_probe{},elden_closed_probe{},elden_first_feed{},elden_second_probe{};
 bool elden_advance{},elden_submitted{},elden_refed{},fault_process_pending{};
 void DrainDrawPipe(){}
 struct Buffer{void ProcessFaultBuffer(){}}buffer_cache;
 struct Runtime{void TickFrame(){}}runtime;
 struct Cache{
  Scheduler& r;
  int rec=0,gc=0;bool append=false;
  void ProcessDownloadImages(){r.add(rec);}
  void RunGarbageCollector(){work(gc);if(append)r.add(1);}
 }texture_cache{scheduler};
 void OnSubmit();void Old();
};
'''+method+'\n'+legacy+r'''
int main(){
 Rasterizer r;
 auto& s=r.scheduler;
 for(int i=0;i<32;++i){
   BbSettings::Get().elden_ring=!(i&1);s.open=i&2;s.deferred=!(i&4);
   FrameCapture::capture=i&8;r.texture_cache.append=i&16;
   auto old=s.kicks;r.OnSubmit();assert(s.kicks-old==unsigned(!(i&15)));
   s.Flush();assert(!s.q.Busy());
 }
 BbSettings::Get().elden_ring=true;FrameCapture::capture=false;
 s.open=false;s.deferred=true;r.texture_cache.append=false;
 std::mt19937 gen(830);
 for(auto [cost,gc]:std::vector<std::pair<int,int>>{{15,25},{35,65},{80,120}}){
   std::vector<double> t[2];
   for(int i=0;i<8200;++i){
    r.texture_cache.append=gen()%16==0;
    const int first=gen()%2;
    r.texture_cache.rec=cost+(gen()%6);r.texture_cache.gc=gc+(gen()%8);
    for(int mode:{first,1-first}){
     const auto start=Time::now();
     if(mode)r.OnSubmit();else r.Old();
     s.Flush();
     if(i>=200)t[mode].push_back(std::chrono::duration<double,std::micro>(Time::now()-start).count());
    }
   }
   if(auto* out=std::getenv("ER_TAIL_CSV")){
      FILE* f=std::fopen(out,"a");assert(f);
      for(size_t j=0;j<t[0].size();++j)std::fprintf(f,"%d,%.6f,%.6f\n",cost,t[0][j],t[1][j]);
      std::fclose(f);
   }
   for(auto& v:t)std::sort(v.begin(),v.end());
   for(int m:{0,1}){
     double sum=0;for(double d:t[m])sum+=d;
     printf("rec=%d gc=%d %s mean=%.3f median=%.3f p95=%.3f p99=%.3f us\n",cost,gc,m?"new":"old",sum/t[m].size(),t[m][3999],t[m][7599],t[m][7919]);
   }
 }
}
'''
with tempfile.TemporaryDirectory() as d:
    exe=Path(d)/"test"
    subprocess.run(['g++','-std=c++20','-pthread','-O2','-Wall','-Wextra','-Werror','-I'+str(rv),'-x','c++','-','-o',str(exe)],input=src,text=True,check=True)
    subprocess.run([str(exe)],check=True,timeout=60)
