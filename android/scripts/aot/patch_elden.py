# SPDX-License-Identifier: GPL-3.0-or-later
"""Extend the pinned bb-recomp lowering. Keep unsupported widths fatal."""
from pathlib import Path
import shutil
import sys

src = Path(sys.argv[1]) / 'src'

def edit(name, marker, replacement):
    path = src / name
    text = path.read_text()
    if text.count(marker) != 1:
        raise ValueError(f'Unexpected bb-recomp source in {path}: {marker}')
    path.write_text(text.replace(marker, replacement))

shutil.copyfile(Path(__file__).with_name('elden_masked.h'), src / 'elden_masked.h')
edit('lower_ops.cpp', '#include "lower_impl.h"', '#include "lower_impl.h"\n#include "elden_masked.h"')
edit('lower_ops.cpp', '  case OP_LOADMEM: {', '''  case OP_VLOADVECTORMASKED:
  case OP_VSTOREVECTORMASKED: {
    const unsigned e = esz(op);
    if (size != 16 || (e != 4 && e != 8)) return false;
    if (op->Op == OP_VLOADVECTORMASKED) {
      auto* o = op->C<IROp_VLoadVectorMasked>();
      auto* address = memAddr(o->Addr, o->Offset, o->OffsetType, o->OffsetScale);
      def(node, eldenMasked(B, e, address, A(o->Mask), nullptr));
    } else {
      auto* o = op->C<IROp_VStoreVectorMasked>();
      auto* address = memAddr(o->Addr, o->Offset, o->OffsetType, o->OffsetScale);
      eldenMasked(B, e, address, A(o->Mask), A(o->Data));
    }
    return true;
  }
  case OP_LOADMEM: {''')
edit('version.h', '#define BBR_COMPILER_VERSION "3-tlou-string"',
     '#define BBR_COMPILER_VERSION "6-elden-gx"')

# The implicit and explicit SSE4.2 instructions share aggregation and flags.
# FEX encodes REX.W in control bit 8. Use unsigned arithmetic for INT_MIN.
helpers = '../helpers/bbr_x87_all.c'
edit(helpers, 'uint32_t bbr_vpcmpistrx(uint64_t lhs0', '''static int elden_length(uint64_t x, uint32_t control, int n) {
    if (control & 256) {
        if (x >> 63) x = 0 - x;
    } else {
        uint32_t lo = (uint32_t)x;
        x = (lo >> 31) ? (uint32_t)(0u - lo) : lo;
    }
    return x > (uint64_t)n ? n : (int)x;
}
static uint32_t elden_compare(uint64_t rax, uint64_t rdx, int explicit_len, uint64_t lhs0''')
edit(helpers, 'const int nl=bbr_pcmp_implicit_length(lhs,ctl,n), nr=bbr_pcmp_implicit_length(rhs,ctl,n);',
     '''const int nl=explicit_len ? elden_length(rax,control,n) : bbr_pcmp_implicit_length(lhs,ctl,n);
    const int nr=explicit_len ? elden_length(rdx,control,n) : bbr_pcmp_implicit_length(rhs,ctl,n);''')
with (src / helpers).open('a') as out:
    out.write('''
uint32_t bbr_vpcmpistrx(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint32_t ctl) {
    return elden_compare(0,0,0,a,b,c,d,ctl);
}
uint32_t bbr_vpcmpestrx(uint64_t a, uint64_t b, uint64_t c, uint64_t d,
                        uint64_t rax, uint64_t rdx, uint32_t ctl) {
    return elden_compare(rax,rdx,1,a,b,c,d,ctl);
}
''')
edit('lower_vector.cpp', '  case OP_VPCMPISTRX: {', '''  case OP_VPCMPESTRX: {
    auto* o = op->C<IROp_VPCMPESTRX>();
    Value* lhs = A(o->LHS);
    Value* rhs = A(o->RHS);
    Value* r = B.CreateCall(
        m.helper("bbr_vpcmpestrx", I32, {I64, I64, I64, I64, I64, I64, I32}),
        {B.CreateExtractElement(lhs, uint64_t(0)), B.CreateExtractElement(lhs, uint64_t(1)),
         B.CreateExtractElement(rhs, uint64_t(0)), B.CreateExtractElement(rhs, uint64_t(1)),
         A(o->RAX), A(o->RDX), c32(uint32_t(o->Control))});
    def(node, zx(r));
    return true;
  }
  case OP_VPCMPISTRX: {''')

# Large granular switches can outlast all the other workers. Move just the
# largest pending one to the front without clustering memory-heavy modules.
# Object indices, keys, progress accounting and final link order stay fixed.
edit('compile.cpp', '  std::atomic<unsigned> next {0};', '''  unsigned firstShard = 0;
  uint64_t largestGranular = 0;
  if (wantCode && opt.target.opt == 1 && plan.jobs > 1 && !granular.empty()) {
    for (unsigned k = 0; k < nshards; ++k) {
      if (keep[k]) continue;
      for (size_t j = bound[k]; j < bound[k+1]; ++j) {
        const Func& f = funcs[todo[j]];
        if (f.end > f.start && f.end - f.start > largestGranular && granular.count(f.start)) {
          largestGranular = f.end - f.start;
          firstShard = k;
        }
      }
    }
  }
  std::atomic<unsigned> next {0};''')
edit('compile.cpp', '''      const unsigned k = next++;
      if (k >= nshards || bbrStopRequested()) break;
      if (keep[k]) continue;
      bbrProgress(k, nshards);''', '''      const unsigned rank = next++;
      if (rank >= nshards || bbrStopRequested()) break;
      const unsigned k = rank == 0 ? firstShard : rank <= firstShard ? rank - 1 : rank;
      if (keep[k]) continue;
      bbrProgress(rank, nshards);''')

# Very large resume switches can exhaust LLVM's register allocator. Use
# the baseline pipeline only for modules containing such a unit. Do not
# promote the massive switch to SSA and then spill it in fast codegen.
edit('compile.cpp', '  UnitLowerer& ul; ShardStats& st;', '''  UnitLowerer& ul; ShardStats& st;
  bool wideResume = false;''')
edit('compile.cpp', '    ul.lower(entry, ir, &lr, &meta);', '''    ul.lower(entry, ir, &lr, &meta);
    if (lr.granularCases >= 4096) wideResume = true;''')
edit('compile.cpp', '    h.u64(opt.target.aarch64); h.u64(opt.target.opt);', '''    if (opt.target.aarch64 && opt.target.opt == 1) h.str("elden-o1-wide-v3");
    h.u64(opt.target.aarch64); h.u64(opt.target.opt);''')
edit('compile.cpp', '    Lifter lifter(img, liftOpt);\n    auto tm = makeTargetMachine(opt.target);', '''    Lifter lifter(img, liftOpt);
    std::unique_ptr<TargetMachine> wideMachine;
    auto tm = makeTargetMachine(opt.target);''')
edit('compile.cpp', '        optimizeModule(*mod, *tm, opt.target.opt);', '''        TargetMachine* backend = tm.get();
        if (opt.target.aarch64 && opt.target.opt == 1 && sink.wideResume) {
          if (!wideMachine) {
            auto wide = opt.target;
            wide.opt = 0;
            wideMachine = makeTargetMachine(wide);
            if (!wideMachine) { failed = true; return; }
          }
          backend = wideMachine.get();
          fprintf(stderr, "ARM64 O1: bounded codegen for shard %u (%zu units, large resume switch)\\n",
                  k, st.unitVaddrs.size());
        } else {
          optimizeModule(*mod, *tm, opt.target.opt);
        }''')
edit('compile.cpp', '        if (!emitObject(*mod, *tm, obj)) { failed = true; continue; }',
     '        if (!emitObject(*mod, *backend, obj)) { failed = true; continue; }')

# GX publishes stack-backed output vectors, increments the phase count and
# polls the completed count before reading other workers' slots. A plain ARM
# load of that count does not acquire the writes preceding a locked increment.
# Match the three phases in one mapped function, including its resume units.
edit('lifter.h', 'struct UnitMeta {', '''struct UnitMeta {
  bool erGxPhase = false;''')
edit('lifter.cpp', '        UnitMeta meta;', '''        UnitMeta meta;
        if (f.start <= 0x2a9c5bb && f.end >= 0x2a9cd79 && f.end - f.start <= 0x1000) {
          const auto* code = reinterpret_cast<const uint8_t*>(lo);
          const auto at = [&](uint64_t pc) { return code + (pc - f.start); };
          constexpr uint8_t arrive[] = {0xf0,0x41,0xff,0x45,0x14};
          constexpr uint8_t poll[] = {0x41,0x8b,0x45,0x14};
          meta.erGxPhase = !std::memcmp(at(0x2a9c65b), arrive, sizeof arrive)
                        && !std::memcmp(at(0x2a9cc85), arrive, sizeof arrive)
                        && !std::memcmp(at(0x2a9cd45), arrive, sizeof arrive)
                        && !std::memcmp(at(0x2a9c690), poll, sizeof poll)
                        && !std::memcmp(at(0x2a9ccb5), poll, sizeof poll)
                        && !std::memcmp(at(0x2a9cd75), poll, sizeof poll);
        }''')
edit('lower_ops.cpp', '  const bool vol = quietLoop.count(curBlock) != 0;', '''  const bool gx = meta && meta->erGxPhase;
  const bool vol = gx || quietLoop.count(curBlock) != 0;''')
edit('lower_ops.cpp', 'l->setVolatile(vol); return l;', '''l->setVolatile(vol);
    if (gx) B.CreateFence(AtomicOrdering::Acquire);
    return l;''')
store = 'void Lower::storeVal(Value* addr, Value* v, unsigned bytes, bool fpr) {'
edit('lower_ops.cpp', store, store + '\n  if (meta && meta->erGxPhase) B.CreateFence(AtomicOrdering::Release);')
