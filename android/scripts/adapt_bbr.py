# SPDX-License-Identifier: GPL-2.0-or-later
from pathlib import Path
import sys
p=Path(sys.argv[1])/'guest_cpu_aot.cpp'
s=p.read_text()
def edit(a,b):
    global s
    assert s.count(a)==1,a
    s=s.replace(a,b)
edit('[[gnu::noinline]] void HostCall', '''struct ErHost {
    GuestState* s;
    uint64_t target, returnPC;
    // guest_context_set writes the entire payload before setting replace.
    // Ordinary host calls need only the guest pointer, target and flag.
    uint64_t regs[16],rip;
    uint32_t mx;
    uint16_t fcw;
    bool replace;
    ErHost(GuestState* state, uint64_t pc, uint64_t ret) : s(state), target(pc), returnPC(ret), replace(false) {}
};
thread_local ErHost* er_host;
static unsigned char er_traps[65536];
static void (*er_unresolved)(uint32_t,uintptr_t);
[[gnu::noinline]] void HostCall''')
edit('    Trace(t, EvHost, reinterpret_cast<uint64_t>(fn), sp, ret);','''    ErHost frame{s,target,ret};
    ErHost* parent=er_host;
    er_host=&frame;
    auto slot=reinterpret_cast<uintptr_t>(fn)-reinterpret_cast<uintptr_t>(er_traps);
    if(slot<sizeof(er_traps)){
        er_unresolved(uint32_t(slot),s->gregs[RDI]);
        Fatal("unresolved import returned");
    }
    Trace(t, EvHost, reinterpret_cast<uint64_t>(fn), sp, ret);''')
edit('    s->gregs[RSP] = sp + 8;','''    er_host=parent;
    if(frame.replace) {
        std::memcpy(s->gregs,frame.regs,sizeof(frame.regs));
        s->rip=frame.rip;s->mxcsr=frame.mx;s->FCW=frame.fcw;
        if(s->rip-E.stub_base < E.stub_bytes && (s->rip-E.stub_base)%16==8){
            s->rip=ReadGuest(s->gregs[RSP]);
            s->gregs[RSP]+=8;
        }
        return;
    }
    s->gregs[RSP] = sp + 8;''')
# Keep the failing transfer and guest stack in the exported session log too.
edit('        MissLogWrite(line, size_t(std::min<int>(m, int(sizeof line) - 1)));', r'''        if (m > 0) {
            const auto n = size_t(std::min<int>(m, int(sizeof line) - 1));
            MissLogWrite(line, n);
            if (inside && !panic)
                std::fprintf(stderr, "AOT transfer: %.*s", int(n), line);
        }''')
p.write_text(s.replace("Driveclub","Elden Ring"))
