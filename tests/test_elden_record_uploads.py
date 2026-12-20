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

if __name__=='__main__':
    test_uploads()
