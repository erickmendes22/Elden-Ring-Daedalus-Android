// SPDX-License-Identifier: GPL-2.0-or-later
#include <cassert>
#include <cstdio>
#include <algorithm>
#include <vector>
#include <cstring>
#include "video_core/renderer_vulkan/vk_draw_pipe.h"
#include "video_core/renderer_vulkan/elden_copy_batch.h"

extern "C" { std::uint64_t runtime_disabled_optimizations=0; }
namespace Common { void SetCurrentThreadName(const char*) {} }
using namespace Vulkan;
static_assert(BbThreads::DrawPipelineDefault(true,6,8));
static_assert(!BbThreads::DrawPipelineDefault(true,5,8));
static_assert(!BbThreads::DrawPipelineDefault(true,6,6));
static_assert(!BbThreads::DrawPipelineDefault(false,6,8));
static_assert(BbThreads::DrawPipelineDefault(false,8,8));
static void consume(void* ctx,const u8* data,u32 size) {
    unsigned id;
    memcpy(&id,data,sizeof(id));
    assert(DrawPipe::OnStageB());
    auto& next=*static_cast<unsigned*>(ctx);
    assert(id==next);
    ++next;
    assert(data[size-1]==u8(id));
}
static void copy(const BbCopy::Item& item) {
    memcpy(reinterpret_cast<void*>(item.destination),reinterpret_cast<void*>(item.source),item.size);
}
int main() {
    unsigned read=0, sent=0;
    std::vector<u8> in(256*1024),out(in.size());
    for(unsigned i=0;i<in.size();++i) in[i]=u8(i*77);
    for(bool stats:{false,true}) {
        DrawPipe pipe(consume,&read,stats);
        EldenCopyBatch batch;
        for(unsigned f=0;f<120;++f) {
            for(unsigned j=0;j<1504+(f%83);++j) {
                u32 size=64+sent%997;
                auto p=pipe.Begin(size);
                memcpy(p,&sent,sizeof(sent));
                p[size-1]=u8(sent++);
                pipe.Commit(size);
            }
            pipe.Drain();
            assert(read==sent && pipe.PendingPackets()==0);
            std::fill(out.begin(),out.end(),0);
            for(size_t i=0;i<in.size();) {
                size_t n=std::min<size_t>(in.size()-i,128+(i+f)%1024);
                batch.PushSmall({copy,nullptr,uintptr_t(in.data()+i),uintptr_t(out.data()+i),n,0});
                i+=n;
            }
            batch.Flush();
            BbCopy::WaitAsync();
            assert(in==out);
        }
    }
    printf("PASS %u ordered packets, ring wrap, drains, copy tails and shutdown\n",read);
}
