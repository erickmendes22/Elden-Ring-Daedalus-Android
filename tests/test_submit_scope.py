"""Compile the production submission function against a controlled two-thread queue."""
from pathlib import Path
import tempfile,subprocess
rv=Path("gpu/shadps4/video_core/renderer_vulkan")
code=(rv/"vk_scheduler.cpp").read_text()
body=code[code.index("void Scheduler::SubmitExecution("):code.index("void Scheduler::SubmitRecorded(")]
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
struct SubmitInfo{unsigned num_wait_semas=2;};
std::mutex submit_mutex;
namespace FrameCapture {bool capture=false;bool Active(){return capture;}}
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
namespace BbCopy{struct Fence{};Fence CaptureFence(){return {};}}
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
 bool IsRecordingDeferred(){return true;}
 bool DeferredSubmitsPending(){return true;}
 void SyncRecording(){++calls;}
 void EndRendering(BbStats::RenderBreak){}
 DeliveryClock::time_point producer_start{};
 std::atomic<u64> producer_ns{},producer_count{},recorder_ns{},recorder_count{};
 int deferred_submits_issued=0;
 std::function<void(vk::CommandBuffer)> recorded;
 void Record(std::function<void(vk::CommandBuffer)> f){recorded=std::move(f);}
 void SubmitRecorded(vk::CommandBuffer,SubmitInfo&,u64,bool,BbCopy::Fence&){++submitted;}
 struct Chunk {bool empty=false; bool Empty(){return empty;}} block,*record_chunk=&block;
 std::vector<int> full_chunks;
 bool open=false;
 bool IsRendering(){return open;}
 unsigned published=0;
 std::atomic<bool> occupied{},prefix_visible{};
 bool contend=false;
 void KickRecording(bool force){
   assert(force);
   if(defer){assert(recorded);return;}
   assert(!calls);
   if(contend) {
     assert(occupied.load());
     prefix_visible.store(true);
   } else assert(available());
   ++published;
 }
 vk::CommandBuffer current_cmdbuf;
 void WaitHostCopies(){assert(calls==1 && !submitted);++calls;}
 void QueueSubmit(vk::CommandBuffer,SubmitInfo&,u64){assert(!available()&&calls==2);++submitted;}
 void AllocateWorkerCommandBuffers(){assert(available()&&submitted==1);}
 void PopPendingOperations(){assert(available());}
 void SubmitExecution(SubmitInfo&);
};
'''
post=r'''
int main(){
 for(int mode=0;mode<128;++mode){
   defer=mode&1;profile=mode&2;draw=mode&4;
   if(profile)GpuProfiler::Get()->marks.clear();
   Scheduler s;SubmitInfo info;
   s.open=mode&8;FrameCapture::capture=mode&16;s.block.empty=mode&32;
   if(mode&64)s.full_chunks.push_back(1);
   s.SubmitExecution(info);
   assert(s.published==unsigned(!defer&&!s.open&&!FrameCapture::capture&&(!s.block.empty||!s.full_chunks.empty())));
   if(defer)s.recorded({});
   assert(s.submitted==1 && available());
   if(profile)assert(GpuProfiler::Get()->marks==(draw?std::vector<int>{1,2}:std::vector<int>{}));
 }
 defer=false;profile=false;FrameCapture::capture=false;
 for(int batch=0;batch<2;++batch){
   Scheduler s;SubmitInfo info;s.contend=true;
   std::thread other([&]{
      std::lock_guard guard(submit_mutex);
      s.occupied.store(true);
      while(!s.prefix_visible.load())std::this_thread::yield();
   });
   while(!s.occupied.load())std::this_thread::yield();
   s.SubmitExecution(info);
   other.join();
   assert(s.published==1 && s.calls==2 && s.submitted==1);
 }
 puts("PASS direct/deferred, profiling on/off, draw/present and mutex scope");
}
'''
with tempfile.TemporaryDirectory() as d:
    src=Path(d)/"scope.cpp"
    src.write_text(pre+body+post)
    exe=Path(d)/"scope"
    subprocess.run(["g++","-std=c++20","-pthread","-O2","-Wall","-Wextra","-Werror",str(src),"-o",str(exe)],check=True)
    subprocess.run([str(exe)],timeout=10,check=True)
