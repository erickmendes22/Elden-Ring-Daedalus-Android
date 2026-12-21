"""Compile the release copy router with a deterministic scheduler double."""
from pathlib import Path
import os
from subprocess import run
from tempfile import TemporaryDirectory

def test_uploads():
    root = Path(__file__).resolve().parents[1]
    src = (root / 'gpu/shadps4/video_core/buffer_cache/buffer_cache.cpp').read_text()
    start = src.index('void BufferCache::SmallGuestCopy(')
    router = src[start:src.index('\n}', start)+2]
    pre = r"""
#include <cassert>
#include <cstdlib>
#include <functional>
#include <vector>
constexpr unsigned long long operator""_KB(unsigned long long v) {return v*1024;}
bool game, deferred, disabled, pool;
namespace BbSettings { struct Settings{bool elden_ring;}; Settings Get(){return {game};} }
namespace BbToggle { int PoolSmallCopies; bool Disabled(int){return disabled;} }
struct Buffer { bool is_coherent; };
namespace BbCopy {
struct Item { void(*run)(const Item&); unsigned size; unsigned long long extra; unsigned id; };
bool Enabled(){return pool;}
int fallback;
void QueueCopy(const Item&){++fallback;}
}
std::vector<unsigned> done;
void RunGuestCopy(const BbCopy::Item& i){done.push_back(i.id);}
struct Scheduler {
    int small=0, large=0;
    std::vector<std::function<void()>> work;
    bool IsRecordingDeferred(){return deferred;}
    void QueueSliceCopy(const BbCopy::Item&){++small;}
    void QueueSceneCopy(const BbCopy::Item&){++large;}
    template<class F>void RecordHostCopy(F f){work.emplace_back(f);}
};
struct BufferCache {
    Scheduler scheduler;
    Buffer stream_buffer;
    void SmallGuestCopy(const BbCopy::Item&);
};
using u64=unsigned long long;
"""
    post = r"""
int main(int argc,char**) {
    game=deferred=pool=true;
    BufferCache cache{};
    Buffer buffer{true};
    auto& s=cache.scheduler;
    unsigned id=0;
    auto push=[&](unsigned n){cache.SmallGuestCopy({RunGuestCopy,n,reinterpret_cast<u64>(&buffer),++id});};
    for(unsigned size:{1u,16384u,16385u,524288u,524289u}) push(size);
    if(argc>1){assert(s.small==2&&s.large==3&&s.work.empty());return 0;}
    assert(s.small==0&&s.large==1&&s.work.size()==4&&done.empty());
    for(auto& work:s.work)work();
    assert((done==std::vector<unsigned>{1,2,3,4}));
    deferred=false;push(16);
    deferred=true;disabled=true;push(16);
    assert(BbCopy::fallback==2&&s.work.size()==4);
}
"""
    with TemporaryDirectory() as d:
        exe = Path(d)/'route'
        run(['g++','-x','c++','-std=c++20','-Wall','-Werror','-o',exe,'-'],
            input=pre+router+post,text=True,check=True)
        env = dict(os.environ, BB_ELDEN_COPY_BATCH='1',BB_ELDEN_SLICE_COPIES='1')
        env.pop('BB_ELDEN_RECORD_UPLOADS',None)
        run([exe],env=env,check=True)
        run([exe,'control'],env=dict(env,BB_ELDEN_RECORD_UPLOADS='0'),check=True)



def test_graphics_snapshot():
    root = Path(__file__).resolve().parents[1] / 'gpu/shadps4'
    cache = (root / 'video_core/buffer_cache/buffer_cache.cpp').read_text()
    raster = (root / 'video_core/renderer_vulkan/vk_rasterizer.cpp').read_text()
    start = cache.index('const bool snapshot_input =')
    expr = cache[start:cache.index(';', start)+1]
    assert 'const bool pooled = !snapshot_input &&' in cache
    assert 'if ((snapshot_input || mesh || (slice && compute_read)) && !pooled)' in cache
    assert 'if (!snapshot_input && !stream_buffer.mapped_data.empty()' in cache
    assert 'index_buffer_size <= VideoCore::BufferCache::STREAM_THRESHOLD ||' in raster
    source = r"""
#include "video_core/texture_cache/elden_coherence.h"
#include <cassert>
struct BbSettings {
    bool elden_ring=true;
    static BbSettings Get(){return {};}
};
constexpr unsigned operator""_KB(unsigned long long n){return n*1024;}
constexpr unsigned STREAM_THRESHOLD=16_KB;
bool capture(bool mesh_input,bool stream_scene_data,unsigned size,
             bool is_written=false,bool is_texel_buffer=false,bool dense_arenas=true){
""" + expr + r"""
    return snapshot_input;
}
int main(){
    for(unsigned n: {2u,16_KB,16_KB+1,64_KB,512_KB}){
        assert(capture(true,false,n));
        assert(!capture(true,false,n,true));
        assert(!capture(true,false,n,false,true));
        assert(!capture(true,false,n,false,false,false));
        assert(!capture(false,false,n));
        assert(capture(false,true,n)==(n>16_KB && n<=64_KB));
    }
}
"""
    with TemporaryDirectory() as tmp:
        exe = Path(tmp)/'snapshot'
        run(['g++','-I',str(root),'-include','initializer_list','-x','c++','-std=c++20',
             '-Wall','-Werror','-o',exe,'-'],input=source,text=True,check=True)
        run([exe],check=True)


if __name__=='__main__':
    test_uploads()
    test_graphics_snapshot()
