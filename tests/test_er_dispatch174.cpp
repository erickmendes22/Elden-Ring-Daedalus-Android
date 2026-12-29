#include "../src/guest_host_registry.h"
#include "../src/er_sync174.h"
#include <cassert>
#include <thread>

int main() {
    GuestHost::Registry<10, 2> reg;
    int objects[4]{};
    for (unsigned k=0;k<4;++k) {
        auto alloc=[](uint32_t id){return uintptr_t(16+16*id);};
        auto f=reg.Register(objects+k,"test",GUEST_ABI_SYSV,alloc,true,k);
        assert(f && f==reg.Find(k) && f->register_args && f->sync_kind==k);
        assert(reg.Register(objects+k,"again",GUEST_ABI_SYSV,alloc)==f);
        assert(f->veneer==16+16*k);
    }
    auto ms=reg.Register(objects,"ms",GUEST_ABI_MS,[](auto){return 96;},true);
    assert(ms && !ms->register_args && !ms->sync_kind);
    auto check=[]{
        static thread_local ErSync174::Counters c;
        for (int n=0;n<65536;++n) {
            unsigned k=1+n%3;
            auto t=c.begin(k);
            if(t)c.finish(k,t);
        }
        for(int i=1;i<=3;++i){
            assert(c.calls[i]>=21845);
            assert(c.samples[i]>80 && c.samples[i]<300);
        }
        c.start=1;
        c.finish(1,c.now());
        assert(c.calls[1]==0 && c.samples[1]==0);
    };
    std::thread t(check);
    check();
    t.join();
}
