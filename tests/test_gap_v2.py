"""Compile production Collect against deterministic GPU timestamps."""
from pathlib import Path
import tempfile,subprocess
rv=Path("gpu/shadps4/video_core/renderer_vulkan")
code=(rv/"vk_gpu_profiler.cpp").read_text()
hdr=(rv/"vk_gpu_profiler.h").read_text()
body=code[code.index("bool GpuProfiler::Collect("):code.index("void GpuProfiler::Print(")]
pre=r'''
#include <algorithm>
#include <array>
#include <cstdint>
#include <cassert>
#include <vector>
#include <cstdio>
#include <unordered_map>
using u32=uint32_t;
using u64=uint64_t;
namespace vk {enum class QueryResultFlagBits{e64};enum class Result{eSuccess,eNotReady};}
struct GpuProfiler {
 struct Device{
  std::vector<u64> data;
  vk::Result result=vk::Result::eSuccess;
  vk::Result getQueryPoolResults(int,int,u32 count,size_t,u64* to,size_t,vk::QueryResultFlagBits){
   assert(count==data.size());std::copy(data.begin(),data.end(),to);return result;}
 }device;
 int pool[1]{},tags[1]{},loads[1]{};
 struct Row{int tag;double active,gap;int load;};
 struct Pairs{Row row{};void Add(Row r,bool){row=r;}}pairs;
 std::vector<u64>keys[1];
 static constexpr u32 SliceQueries=4096;
 u32 used[1]{},skipped{},discarded_samples{},out_of_order{},controls{},control_marks{},detail_marks{};
 bool truncated[1]{},is_control[1]{};
 double period_ns=1e6,control_gap{},detail_gap{},control_ms{};
 bool Collect(u32);
'''
pre+=hdr[hdr.index('    static constexpr u64 IdleKey'):hdr.index('    /// The profiler when')]
pre+=hdr[hdr.index('    struct Total {'):hdr.index('    u64 current =')]+ '};\n'
post=r'''
int main(){
 for(bool control:{false,true}){
  GpuProfiler p;p.is_control[0]=control;
  p.keys[0]={10,p.IdleKey,p.PrefixKey,20,p.IdleKey,p.PrefixKey};
  p.device.data={0,5,7,8,16,17,19};p.used[0]=7;
  assert(p.Collect(0));
  if(control)assert(p.pairs.row.active==16&&p.pairs.row.gap==3);
  else{
   assert(p.detail_gap==3&&p.totals[p.PrefixKey].ms==3&&p.last_gap_count==2);
   assert(p.last_gaps[0].after==20&&p.last_gaps[1].after==0);
   double sum=0;for(auto& kv:p.totals)sum+=kv.second.ms;assert(sum==19);
  }
  p.device.data[1]=9;assert(p.Collect(0)&&p.out_of_order==1);
  p.truncated[0]=true;assert(p.Collect(0)&&p.discarded_samples==2);
  p.device.result=vk::Result::eNotReady;assert(!p.Collect(0)&&p.skipped==1);
 }
 puts("PASS frame time conserved, prefix excluded, control/detail, malformed and late samples");
}
'''
with tempfile.TemporaryDirectory() as d:
    src=Path(d)/'gap.cpp';src.write_text(pre+body+post)
    exe=Path(d)/'gap'
    subprocess.run(['g++','-std=c++20','-O2','-Wall','-Wextra','-Werror',str(src),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
