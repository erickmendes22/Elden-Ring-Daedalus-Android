// Link with the synthetic units generated from elden_leaf_x86.S and their table.
#include <cassert>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <guest_state.h>
extern "C" {
extern uint64_t bbr_image_base;
extern unsigned char bbr_dirty[];
void bbr_1000(GuestState*);
void bbr_1200(GuestState*);
void bbr_1400(GuestState*);
void bbr_1600(GuestState*);
void bbr_1800(GuestState*);
static uint64_t patched;
void bbr_dirty_entry(GuestState* s,uint64_t addr) { patched=addr; s->rip=bbr_image_base+addr; assert(s->gregs[bbaot::RSP]); }
void bbr_unwound(GuestState* s) { assert(patched && s->rip==bbr_image_base+patched); }
void bbr_dispatch(GuestState*,uint64_t) { __builtin_trap(); }
}
int main() {
    alignas(16) unsigned char data[256]{};
    uint64_t stack[32]{};
    GuestState s{};
    bbr_image_base=0x1234000000;
    uint64_t x=1;
    for(unsigned i=0;i<65536;i++) {
        x=x*6364136223846793005ULL+1;
        stack[16]=x;
        std::memcpy(data+9,&x,4);
        std::memcpy(data+143,&x,8);
        auto call=[&](auto fn) {
            s.gregs[bbaot::RSP]=uintptr_t(stack+16);
            s.gregs[bbaot::RDI]=uintptr_t(data+16);
            s.gregs[bbaot::RBX]=x;
            s.gregs[bbaot::RAX]=~0ULL;
            fn(&s);
            assert(s.rip==x && s.gregs[bbaot::RSP]==uintptr_t(stack+17));
            assert(s.gregs[bbaot::RBX]==x && s.gregs[bbaot::RDI]==uintptr_t(data+16));
            return s.gregs[bbaot::RAX];
        };
        assert(call(bbr_1000)==uint32_t(x));
        assert(call(bbr_1200)==x);
        assert(call(bbr_1400)==uint32_t(~x));
        uint32_t count;
        std::memcpy(data+16,&x,4);
        assert(call(bbr_1600)==uint32_t(x));
        assert(call(bbr_1800)==uint32_t(x+1));
        std::memcpy(&count,data+16,4);
        assert(count==uint32_t(x));
    }
    bbr_dirty[1]=1;
    s.gregs[bbaot::RSP]=uintptr_t(stack+16);
    s.gregs[bbaot::RDI]=0;
    bbr_1000(&s);
    assert(patched==0x1100);
    puts("PASS displacements, unaligned loads, zero extension, negative case, atomic pair and dirty redirect");
}
