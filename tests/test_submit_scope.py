"""Compile the production submission function against a controlled two-thread queue."""
from pathlib import Path
import tempfile,subprocess
rv=Path("gpu/shadps4/video_core/renderer_vulkan")
code=(rv/"vk_scheduler.cpp").read_text()
body=code[code.index("bool Scheduler::SubmitExecution("):code.index("void Scheduler::SubmitRecorded(")]
pre=r'''
#include <functional>
#include <cassert>
#include <atomic>
#include <chrono>
#include <string>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>
#include <cstdio>
using u64=uint64_t;
using DeliveryClock=std::chrono::steady_clock;
struct Scheduler;
namespace EldenPair {bool Enabled(){return false;}bool Use(){return true;}}
namespace EldenOverlap {std::atomic<bool> use{true};}
struct SubmitInfo{unsigned num_wait_semas=2,num_signal_semas=0;bool fence=false;};
std::mutex submit_mutex;
bool defer=false,profile=false,draw=false;
bool DeferredSubmitWanted(){return defer;}
bool available(){
 bool free=false;
 std::thread probe([&]{free=submit_mutex.try_lock(); if(free)submit_mutex.unlock();});
 probe.join();return free;
}
struct FrontCheck{FrontCheck(Scheduler*,const char*){}};
namespace vk{struct CommandBuffer{int end(){return 0;}};}
void Check(int x){assert(!x);}
namespace BbStats{enum class RenderBreak{Submit};}
namespace Trail{
struct Event{const char* label;u64 a,b,c,d,e,f,g;};
bool Active(Scheduler&){return false;}void Note(Event){} void Boundary(Scheduler&,bool){}
}
namespace BbSettings{struct Settings{bool elden_ring=true;}; Settings Get(){return {};}}
namespace BbCopy{int batches=0;void FlushBatch(){++batches;}struct Fence{};Fence CaptureFence(){return {};}}
struct GpuProfiler{
 static constexpr u64 IdleKey=1,PrefixKey=2;
 static GpuProfiler* Get(){static GpuProfiler g;return profile?&g:nullptr;}
 bool Records(Scheduler*){return draw;}
 std::vector<int> marks;
 template<class F>void Mark(u64 k,F label){assert(!label().empty());marks.push_back(k);}
};
struct Scheduler {
 struct Dummy{void Invalidate(){}void Flush(){}int NextTick(){return 1;}
 void Refresh(){assert(available());}} scene_copies,guest_graphics_bind,guest_vertex_layout,guest_descriptor_memo,dynamic_state,work_semaphore;
 std::function<bool()> queue_work_pending=[](){return true;};
 std::function<void(SubmitInfo&)> on_submit=[](SubmitInfo&){assert(!available());};
 int calls=0,submitted=0;
 bool IsRecordingDeferred(){return defer;}
 bool pending=false,open=false;
 struct{unsigned count{};}versions;
 bool IsRendering()const{return open;}
 bool DeferredSubmitsPending(){return pending;}
 void SyncRecording(){++calls;}
 void EndRendering(BbStats::RenderBreak){}
 DeliveryClock::time_point producer_start{};
 std::atomic<u64> producer_ns{},producer_count{},recorder_ns{},recorder_count{};
 int deferred_submits_issued=0;
 std::function<void(vk::CommandBuffer)> recorded;
 void Record(std::function<void(vk::CommandBuffer)> f){recorded=std::move(f);}
 void SubmitRecorded(vk::CommandBuffer,SubmitInfo&,u64,bool,BbCopy::Fence&){++submitted;}
 void KickRecording(bool){assert(recorded);}
 vk::CommandBuffer current_cmdbuf;
 bool local=false;
 void WaitHostCopies(){assert(available()==local);assert(calls==1 && !submitted);++calls;}
 void QueueSubmit(vk::CommandBuffer,SubmitInfo&,u64){assert(!available()&&calls==2);++submitted;}
 void AllocateWorkerCommandBuffers(){assert(available()&&submitted==1);}
 void PopPendingOperations(){assert(available());}
 bool SubmitExecution(SubmitInfo&,bool automatic=false);
};
'''
post=r'''
int main(){
 for(int mode=0;mode<8;++mode){
   defer=mode&1;profile=mode&2;draw=mode&4;
   if(profile)GpuProfiler::Get()->marks.clear();
   Scheduler s;SubmitInfo info;
   s.SubmitExecution(info);
   if(defer)s.recorded({});
   assert(s.submitted==1 && available());
   if(profile)assert(GpuProfiler::Get()->marks==(draw?std::vector<int>{1,2}:std::vector<int>{}));
 }
 defer=false;profile=false;draw=true;
 for(unsigned mask=0;mask<32;mask++){
   Scheduler s;SubmitInfo info{mask&1,mask&2,bool(mask&4)};
   bool sparse=mask&8;
   s.queue_work_pending=[&]{return sparse;};
   s.on_submit=[&](SubmitInfo&){assert(!available());sparse=mask&16;};
   s.local=!mask;
   assert(s.SubmitExecution(info)&&s.submitted==1);
 }
 defer=true;profile=false;draw=true;
 for(unsigned mask=0;mask<64;mask++){
   Scheduler s; SubmitInfo info;
   s.pending=mask&1;s.open=mask&2;s.versions.count=mask&4;
   s.queue_work_pending=[=]{return bool(mask&8);};
   if(mask&16)s.on_submit={};
   std::atomic<bool> locked=false,release=false;
   std::thread holder;
   if(mask&32) {
     holder=std::thread([&]{std::lock_guard lk{submit_mutex}; locked=true;while(!release)std::this_thread::yield();});
     while(!locked)std::this_thread::yield();
   }
   int batches=BbCopy::batches;
   assert(s.SubmitExecution(info,true)==(mask==0));
   assert(!s.calls && !s.submitted && bool(s.recorded)==(mask==0));
   assert(BbCopy::batches==batches+int(!mask));
   if(mask&32){release=true;holder.join();}
   if(!mask){s.recorded({});assert(s.submitted==1);}
 }
 defer=false;
 {Scheduler s;SubmitInfo info;s.queue_work_pending=[](){return false;};
 assert(!s.SubmitExecution(info,true));assert(!s.calls);}
 puts("PASS 64 automatic combinations, rejection before side effects, TLS, queue contention");
 puts("PASS direct/deferred, profiling on/off, draw/present and mutex scope");
}
'''
with tempfile.TemporaryDirectory() as d:
    src=Path(d)/"scope.cpp"
    src.write_text(pre+body+post)
    exe=Path(d)/"scope"
    subprocess.run(["g++","-std=c++20","-pthread","-O2","-Wall","-Wextra","-Werror",str(src),"-o",str(exe)],check=True)
    subprocess.run([str(exe)],timeout=10,check=True)
