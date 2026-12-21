"""Host A/B. Real queue, chunk, signal paths and copy pool. Vulkan callbacks mocked."""
from pathlib import Path
import subprocess,tempfile,os
rv=Path("gpu/shadps4/video_core/renderer_vulkan")
h=(rv/'vk_scheduler.h').read_text()
c=(rv/'vk_scheduler.cpp').read_text()
src=r"""
#include "bbport_toggles.h"
#include "bbport_copy.h"
#include "bbport_completion.h"
#include "elden_record_queue.h"
#include <cassert>
#include <cstring>
#include <thread>
#include <cstdio>
#include <vector>
#include <algorithm>
#include <ctime>
std::uint64_t runtime_disabled_optimizations=0;
namespace vk{struct CommandBuffer{};}
namespace EldenCandidate{bool Standalone(const char*){return true;}bool Enabled(){return false;}}
"""+h[h.index('class RecordChunk {'):h.index('class Scheduler {')]+r"""
using Q=EldenCpu::RecordQueue<RecordChunk>;
struct Scheduler{
 Q q;
 std::unique_ptr<RecordChunk> block=q.Acquire();
 std::vector<std::unique_ptr<RecordChunk>> full;
 struct Scene{void Flush(){}}scene_copies;
 bool use_record_queue=true;
 std::atomic<uint64_t> deferred_signals_issued{};
 std::shared_ptr<BbCompletion::Counter> deferred_signals_done=std::make_shared<BbCompletion::Counter>();
 bool IsRecordingDeferred(){return true;}
 void WaitHostCopies(){BbCopy::WaitAsync();}
 template<class F>void Record(F f){assert(block->Push(std::move(f)));}
 void KickRecording(bool){q.Publish(full,block);}
"""+h[h.index('    void SignalAfterHostCopies(std::function'):h.index('    /// bbport: before a guest-visible write')]+"""
};
"""+c[c.index('void Scheduler::SignalAfterHostCopies('):c.index('void Scheduler::WaitDeferredSignals')]+r"""
using Clock=std::chrono::steady_clock;
double us(Clock::time_point t){return std::chrono::duration<double,std::micro>(Clock::now()-t).count();}
double cpu(){timespec t;clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t);return t.tv_sec*1e6+t.tv_nsec/1e3;}
void pin(int index){if(!getenv("PIN_PAIR"))return; cpu_set_t mask;CPU_ZERO(&mask);CPU_SET(atoi(getenv("PIN_PAIR"))+index,&mask);assert(!sched_setaffinity(0,sizeof(mask),&mask));}
int main(int argc,char** argv){
 Scheduler s;
 std::thread rec([&]{pin(1);s.q.Run([](RecordChunk& b){b.Execute({});});});
 std::vector<unsigned char> source(5263360,17),dest(source.size());
 unsigned long done=0,seq=0;
 pin(0);
 const int count=argc>1?atoi(argv[1]):540;
 assert(count>0 && count<=2000);
 const int rounds=argc>2?atoi(argv[2]):400;
 for(int split:{0,1})for(int i=-30;i<rounds;i++)for(int k:{0,1}){
  bool direct=(i&1)^k; if(getenv("CONTROL"))direct=false;
  int n=0;double first=0,wait=0;
  auto start=Clock::now();double front=cpu();
  for(int j=0;j<count;j++){
   const bool boundary=(split && j==count/3)||j==count-1;
   int end=int((j+1)*source.size()/count)-(boundary?2048:0);
   int len=end-n;
   source[n]=static_cast<unsigned char>(seq);
   if(getenv("ASYNC_TEST") && j%47==0)BbCopy::Async([&,n,len]{memcpy(dest.data()+n,source.data()+n,len);});
   else s.Record([&,n,len](vk::CommandBuffer){memcpy(dest.data()+n,source.data()+n,len);});
   std::array<unsigned long,4> packet{seq++,unsigned(n),unsigned(end),17};
   auto signal=[&,packet]{
    assert(done++==packet[0]);
    assert(dest[packet[1]]==static_cast<unsigned char>(packet[0]));
   };
   if(direct)s.SignalAfterHostCopies(signal);
   else s.SignalAfterHostCopies(std::function<void()>(signal));
   n=end;
   if(boundary){
    // Hold the final 2 KiB for the closed tail. Same bytes on both sides.
    s.Record([&,n](vk::CommandBuffer){memcpy(dest.data()+n,source.data()+n,2048);});
    n+=2048;
    if(direct)s.KickRecording(true);
    auto target=s.deferred_signals_issued.load();
    if(!s.block->Empty())s.KickRecording(true);
    assert(target==seq);
    auto w=Clock::now();s.q.Drain();BbCopy::WaitAsync();s.deferred_signals_done->Wait(seq);
    wait+=us(w);assert(seq==done);if(j!=count-1)first=us(start);
   }
  }
  double elapsed=us(start),active=cpu()-front;
  assert(!memcmp(source.data(),dest.data(),n));
  if(i>=0)printf("%d,%d,%d,%.3f,%.3f,%.3f,%.3f\n",split,i,(i&1)^k,first,elapsed,active,wait);
 }
 s.q.Close();rec.join();assert(!s.q.Busy());
}
"""
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'common').mkdir();(p/'common/thread.h').write_text('namespace Common{inline void SetCurrentThreadName(const char*){}}')
 subprocess.run(['g++','-std=c++20','-O2','-pthread','-I'+d,'-Igpu/shim','-I'+str(rv),'-x','c++','-','gpu/shim/bbport_copy.cpp','-o',str(p/'bench')]+os.getenv('EXTRA','').split(),input=src,text=True,check=True)
 import sys
 subprocess.run([str(p/'bench'),*sys.argv[1:]],check=True,timeout=90)
