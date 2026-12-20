# SPDX-License-Identifier: GPL-2.0-or-later
from pathlib import Path
import sys
p=Path(sys.argv[1])/'guest_cpu_aot.cpp'
s=p.read_text()
def edit(a,b):
    global s
    assert s.count(a)==1,a
    s=s.replace(a,b)
# The owner is non-null for all callers. Only libraries with immutable
# indices populate this per-thread cache. Keep acquiring the live slot so
# variant activation and rollback are visible even on a hit.
edit('inline UnitFn Lookup(uint64_t offset, Thread* thread = nullptr) {',
     '[[gnu::always_inline]] inline UnitFn Lookup(uint64_t offset, Thread* thread) {')
edit('    Thread::DispatchEntry* cached = nullptr;', '''    auto* cached = &thread->dispatch_cache[hash >> 25];
    if (__builtin_expect(cached->key == key, 1))
        return __atomic_load_n(cached->slot, __ATOMIC_ACQUIRE);''')
edit('''    if (thread && E.dirty_flags) {
        cached = &thread->dispatch_cache[hash >> 25];
        if (cached->key == key) {
            return __atomic_load_n(cached->slot, __ATOMIC_ACQUIRE);
        }
    }
''','')
edit('if (cached) *cached = {key, slot};','if (E.dirty_flags) *cached = {key, slot};')
# E.size is capped at 0xfffffff0 and every caller checks the offset.
edit('inline void Dispatch(GuestState* s, uint64_t target, bool tail) {',
     '[[gnu::always_inline]] inline void Dispatch(GuestState* s, uint64_t target, bool tail) {')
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
# Keep the normal RDX and XMM0/1 result state for the register-only route,
# as on FEX. No guest-stack arguments or XMM2-7 are needed for these imports.
bridge = p.with_name("host_call_arm64.S")
prefix, marker, words = bridge.read_text().partition("bbcpu_aot_host_call_words:")
assert marker and words.count("    blr x16\n")==1
assert words.count("    str x0, [x19, #32] // RAX\n")==1
words = words.replace("    blr x16\n", "    ldp q0, q1, [x19, #448]\n    blr x16\n")
words = words.replace("    str x0, [x19, #32] // RAX\n",
                      "    str x0, [x19, #32] // RAX\n"
                      "    str x1, [x19, #48] // RDX\n"
                      "    stp q0, q1, [x19, #448]\n")
bridge.write_text(prefix+marker+words)
