// SPDX-License-Identifier: GPL-2.0-or-later
// Link the staged ABI 2 runtime and host_call_arm64.S with section GC.
#include <guest_cpu_aot.cpp>
#include <cassert>
static void primary(GuestState* s) { s->rip=1; }
static void patched(GuestState* s) { s->rip=2; }
static uint64_t addArgs(uint64_t x, uint64_t y) { return x+y; }
int main() {
    constexpr unsigned count=4096;
    Engine::Slot slots[2*count]{};
    E.base=0x120000000ull;
    E.size=0x100000;
    E.table=slots;
    E.mask=2*count-1;
    E.shift=19;
    E.fns.resize(count,primary);
    uint8_t flags[count]{};
    E.dirty_flags=flags;
    Thread a{}, b{};
    auto offset=[](uint32_t i) {return i*16u;};
    unsigned rows[count];
    for(unsigned i=0;i<count;++i) {
        uint32_t key=offset(i)+1;
        unsigned h=(key*0x9E3779B1u)>>E.shift;
        while(slots[h].key.load()) h=(h+1)&E.mask;
        rows[i]=h;
        slots[h].key.store(key);
        slots[h].index=i;
    }
    OwnedGuestState sa(&a), sb(&b);
    auto volatile dispatch=&bbr_dispatch;
    auto volatile tail=&bbr_dispatch_tail;
    for(unsigned n=0;n<1048576;++n) {
        const auto i=(n*263u)%count;
        const auto pc=offset(i);
        dispatch(&sa,E.base+pc);
        assert(sa.rip==1);
        __atomic_store_n(&E.fns[i], &patched, __ATOMIC_RELEASE);
        sa.rip=E.base+pc;
        tail(&sa);
        assert(sa.rip==2);
        dispatch(&sb,E.base+pc);
        assert(sb.rip==2);
        __atomic_store_n(&E.fns[i], &primary, __ATOMIC_RELEASE);
        dispatch(&sb,E.base+pc);
        assert(sb.rip==1);
        assert(!Lookup(pc+1,&a));
    }
    // Same low address bits as the first cached unit but outside the image.
    E.stub_base=E.base+(1ull<<32);
    E.stub_bytes=32;
    void* imports[]={reinterpret_cast<void*>(addArgs),reinterpret_cast<void*>(addArgs)};
    unsigned char words[]={0,1};
    E.stub_fns=imports;
    E.stub_word_calls=words;
    uint64_t stack[32]={0x12345678};
    for(unsigned i=0;i<65536;++i) {
        dispatch(&sa,E.base);
        assert(sa.rip==1);
        sa.gregs[RSP]=uintptr_t(stack);
        sa.gregs[RDI]=i;
        sa.gregs[RSI]=100;
        dispatch(&sa,E.stub_base+(i%2)*16);
        assert(sa.rip==stack[0] && sa.gregs[RAX]==i+100);
        assert(sa.gregs[RSP]==uintptr_t(stack+1) && er_host==nullptr);
    }
    Thread old{};
    E.dirty_flags=nullptr;
    for(unsigned i=0;i<count;++i) {
        assert(Lookup(offset(i),&old)==primary);
        slots[rows[i]].key.store(0xffffffffu);
        assert(!Lookup(offset(i),&old));
    }
    E.table=nullptr;
    puts("PASS dispatch cache collisions, live patch, rollback, missing and removed units");
}
