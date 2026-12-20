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
     '#define BBR_COMPILER_VERSION "7-elden-guards"')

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
edit('compile.cpp', '    h.u64(opt.target.aarch64); h.u64(opt.target.opt);', '''    if (opt.target.aarch64 && opt.target.opt == 1) h.str("elden-o1-guards-v2");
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

# Split oversized granular functions before calculating object keys.
edit('compile.cpp','  const unsigned nshards = std::max','  unsigned nshards = std::max')
marker='  if (opt.unitsOnly) return 0;'
edit('compile.cpp',marker,marker+'''
  if (wantCode0 && opt.target.aarch64 && opt.target.opt==1 && nshards>1 &&
      !granularAll && !granular.empty()) {
    for (size_t j=0;j<todo.size();++j) {
      const Func& f=funcs[todo[j]];
      if (f.end-f.start>=4096 && granular.count(f.start)) {
        bound.push_back(j);
        bound.push_back(j+1);
      }
    }
    std::sort(bound.begin(),bound.end());
    bound.erase(std::unique(bound.begin(),bound.end()),bound.end());
    nshards=unsigned(bound.size()-1);
  }''')

# Report actual lowered memory operations, including cached shards.
edit('lower_llvm.h','  uint32_t irOps = 0;', '  uint32_t erMem[4]{};\n  uint32_t irOps = 0;')
for i,name in enumerate(('LOADMEM','STOREMEM','LOADMEMTSO','STOREMEMTSO')):
    key='  case OP_'+name+': {'
    edit('lower_ops.cpp',key,key+'\n    ++res->erMem['+str(i)+'];')
edit('compile.cpp','struct ShardStats {','struct ShardStats {\n  uint64_t erMem[4]{};')
for dst,srcname in [('st','lr'),('tot','s')]:
    key=f'{dst}.irOps += {srcname}.irOps;'
    edit('compile.cpp',key,key+f'\n    for (unsigned i=0;i<4;++i) {dst}.erMem[i]+={srcname}.erMem[i];')
edit('compile.cpp','uint64_t* p[24];','uint64_t* p[28];')
edit('compile.cpp','&s.jmpFailed, &s.tableBytes};','''&s.jmpFailed, &s.tableBytes,
                   &s.erMem[0],&s.erMem[1],&s.erMem[2],&s.erMem[3]};
  static_assert(sizeof q==sizeof p);''')
for marker in ['fprintf(f, "bbr-shard 2', 'fscanf(f, "bbr-shard 2']:
    edit('compile.cpp',marker,marker[:-1]+'3')
edit('compile.cpp','  say("spin-wait loads',r'''  say("ER memory tso=%d ordered=%" PRIu64 "/%" PRIu64 " ordinary=%" PRIu64 "/%" PRIu64 "\n",
      int(liftOpt.tso),tot.erMem[2],tot.erMem[3],tot.erMem[0],tot.erMem[1]);
  say("spin-wait loads''')

# Use the table's real array type so ADRP/LDRB can encode the index.
edit('lower_llvm.h','struct LowerOptions {','''struct LowerOptions {
  uint64_t erDirtyCount=0;
  std::function<int(uint64_t)> erLeaf;''')
marker='  lo.dirtyCheck = opt.dirtyCheck;'
edit('compile.cpp',marker,marker+'''
  lo.erDirtyCount=starts.size();
  if (opt.target.aarch64 && opt.target.opt==1 && opt.dirtyCheck && !opt.storeFlagsAtCalls &&
      !liftOpt.tso && !granularAll && hookSites.empty() && catalog.groups.empty()) {
    lo.erLeaf=[&](uint64_t pc) {
      if (granular.count(pc) || (liftOpt.retTwiceTargets && liftOpt.retTwiceTargets->count(pc))) return 0;
      const auto* p=img.fileBytes(pc,10);
      if (!p) return 0;
      // mov eax/rax, [rdi+disp8] followed by ret. Keep the complete
      // signed displacement and the destination width in the descriptor.
      if (p[0]==0x8b && p[1]==0x47 && p[3]==0xc3) return 256+int(p[2]);
      if (p[0]==0x48 && p[1]==0x8b && p[2]==0x47 && p[4]==0xc3) return 512+int(p[3]);
      constexpr uint8_t inc[]={0xf0,0xff,0x47,8,0xc3};
      constexpr uint8_t add[]={0xb8,1,0,0,0,0xf0,0x0f,0xc1,7,0xc3};
      constexpr uint8_t sub[]={0xb8,255,255,255,255,0xf0,0x0f,0xc1,7,0xc3};
      return !std::memcmp(p,inc,sizeof inc) ? 2 : !std::memcmp(p,add,sizeof add) ? 1 :
             !std::memcmp(p,sub,sizeof sub) ? -1 : 0;
    };
  }''')
edit('lower_llvm.cpp','      m.dirtyVar = new GlobalVariable(mod, m.I8, false, GlobalValue::ExternalLinkage, nullptr, "bbr_dirty");',
     '''      Type* dirtyTy=m.I8;
      if (o.erDirtyCount) dirtyTy=ArrayType::get(m.I8,o.erDirtyCount);
      m.dirtyVar = new GlobalVariable(mod,dirtyTy,false,GlobalValue::ExternalLinkage,nullptr,"bbr_dirty");''')
for target in ['rsw','decline']:
    marker='    B.CreateCondBr(B.CreateICmpNE(flag, c64(0)), '+target+', fi);'
    edit('lower_llvm.cpp',marker,marker[:-1]+'''
      ->setMetadata(LLVMContext::MD_prof, MDBuilder(C).createBranchWeights(1, 2000));''')
marker='      B.CreateCondBr(B.CreateICmpEQ(rip, retAddr), ok, other);'
edit('lower_llvm.cpp',marker,marker[:-1]+'''
        ->setMetadata(LLVMContext::MD_prof, MDBuilder(C).createBranchWeights(2000, 1));''')

# Recognize exact leaf counters and unsigned field reads and carry the caller's dirty state across
# their fast path. Unknown instructions and indirect transfers stay generic.
marker='  void fill();'
edit('lower_impl.h',marker,marker+'\n  int erInlineLeaf(const IR::IROp_ExitFunction* op);')
marker='void Lower::emitExit(Ref node, const IR::IROp_ExitFunction* op) {'
edit('lower_llvm.cpp',marker,'''int Lower::erInlineLeaf(const IR::IROp_ExitFunction* op) {
  if (!m.O.erLeaf || !m.O.dirtyCheck || !m.O.unitIndex ||
      m.O.hookSites || !m.O.defPrefix.empty() || !gprUsed[4] ||
      op->Hint!=IR::BranchHint::Call || op->CallReturnBlock.IsInvalid() ||
      (meta && (meta->granular || meta->erGxPhase))) return 0;
  uint64_t a=0;
  if (!addrConst(op->NewRIP,a)) return 0;
  const auto pc=a-m.O.liftBase;
  return m.O.unitIndex(pc)>=0 ? m.O.erLeaf(pc) : 0;
}

'''+marker)
marker='case IR::OP_EXITFUNCTION: if (swCases.count(IR.GetID(Node).Value)'
edit('lower_llvm.cpp',marker,'''case IR::OP_EXITFUNCTION:
          if (int kind=erInlineLeaf(op->C<IR::IROp_ExitFunction>())) {
            d &= ~(3ull<<16);
            d |= 1ull<<4;
            if (kind!=2 && gprUsed[0]) d |= 1;
            break;
          }
          if (swCases.count(IR.GetID(Node).Value)''')
marker='    ++res->callExits;'
edit('lower_llvm.cpp',marker,marker+'''
    if (int kind=erInlineLeaf(op)) {
      auto* clean=newBB("counter");
      auto* slow=newBB("patched");
      auto* mismatch=newBB("counterExit");
      auto* p=B.CreateConstInBoundsGEP1_64(I8,m.dirtyVar,m.O.unitIndex(vaddr));
      B.CreateCondBr(B.CreateICmpEQ(B.CreateLoad(I8,p),ConstantInt::get(I8,0)),clean,slow)
        ->setMetadata(LLVMContext::MD_prof,MDBuilder(C).createBranchWeights(2000,1));
      B.SetInsertPoint(clean);
      const auto savedDirty=dirty;
      Value* arg=B.CreateLoad(I64,gprUsed[7] ? gpr[7] : gep(offsetof(Core::CPUState,gregs)+56));
      if (kind>=256) {
        const int64_t disp=int8_t(kind & 255);
        Value* ptr=B.CreateIntToPtr(B.CreateAdd(arg,c64(disp)),Ptr);
        auto* read=B.CreateAlignedLoad(kind>=512 ? I64 : I32,ptr,Align(1));
        read->setVolatile(true);
        B.CreateStore(B.CreateZExtOrTrunc(read,I64),gprUsed[0] ? gpr[0] : gep(offsetof(Core::CPUState,gregs)));
        if (gprUsed[0]) dirty|=1;
      } else {
      if (kind==2) arg=B.CreateAdd(arg,c64(8));
      Value* old=B.CreateAtomicRMW(AtomicRMWInst::Add,B.CreateIntToPtr(arg,Ptr),
                     c32(kind<0 ? ~0u : 1u),Align(4),AtomicOrdering::SequentiallyConsistent);
      if (kind!=2) {
        B.CreateStore(B.CreateZExt(old,I64),gprUsed[0] ? gpr[0] : gep(offsetof(Core::CPUState,gregs)));
        if (gprUsed[0]) dirty|=1;
      }
      }
      Value* sp=B.CreateLoad(I64,gpr[4]);
      Value* popped=B.CreateAlignedLoad(I64,B.CreateIntToPtr(sp,Ptr),Align(1));
      B.CreateStore(B.CreateAdd(sp,c64(8)),gpr[4]);
      dirty|=1ull<<4;
      B.CreateCondBr(B.CreateICmpEQ(popped,retAddr),bbOf[op->CallReturnBlock.ID().Value],mismatch)
        ->setMetadata(LLVMContext::MD_prof,MDBuilder(C).createBranchWeights(2000,1));
      B.SetInsertPoint(mismatch);
      spill(false);
      B.CreateAlignedStore(popped,gep(ripOff),Align(8));
      auto* u=B.CreateCall(m.helper("bbr_unwound",m.Void,{Ptr}),{S});
      u->setTailCallKind(CallInst::TCK_MustTail);
      B.CreateRetVoid();
      dirty=savedDirty;
      B.SetInsertPoint(slow);
      spill(false);
      auto* redirect=B.CreateCall(m.helper("bbr_dirty_entry",m.Void,{Ptr,I64}),{S,c64(vaddr)});
      redirect->setTailCallKind(CallInst::TCK_MustTail);
      B.CreateRetVoid();
      ++res->directCalls;
      return;
    }''')

# Preserve the original GX fallback unless the complete function matches
# and all three phase counters can be identified in the lowered control flow.
edit('lifter.h','  bool erGxPhase = false;', '''  bool erGxPhase = false;
  bool erGxPolls = false;''')
marker='        meta.granular = impl_->granular;'
edit('lifter.cpp',marker,marker+'''
        if (meta.erGxPhase && !extra && !meta.granular &&
            f.start == 0x2a9c4a0 && f.end == 0x2a9ce44 && entry == lo) {
          uint64_t fingerprint=14695981039346656037ULL;
          for (auto p=lo;p<hi;++p)
            fingerprint=(fingerprint ^ *reinterpret_cast<const uint8_t*>(p))*1099511628211ULL;
          unsigned seen=0;
          for (auto [bb,h]:IR.GetBlocks()) {
            const auto pc=f.start+h->C<IR::IROp_CodeBlock>()->GuestEntryOffset;
            const unsigned bit=pc==0x2a9c690 ? 1 : pc==0x2a9ccb5 ? 2 : pc==0x2a9cd75 ? 4 : 0;
            if (!bit) continue;
            unsigned loads=0;
            for (auto [n,op]:IR.GetCode(bb))
              if (op->Op==IR::OP_LOADMEM && op->Size==IR::OpSize::i32Bit &&
                  op->C<IR::IROp_LoadMem>()->Class==IR::RegClass::GPR) ++loads;
            if (loads==1) seen |= bit;
          }
          meta.erGxPolls=fingerprint==0x65ac01270f05924aULL && seen==7;
        }''')
edit('lower_impl.h','  uint32_t curBlock = ~0u;', '''  bool erPollBlock = false;
  uint32_t curBlock = ~0u;''')
edit('lower_llvm.cpp','    curBlock = id;', '''    curBlock = id;
    if (meta && meta->erGxPolls) {
      const auto pc=entryRip-m.O.liftBase+blocks[id].hdr->C<IR::IROp_CodeBlock>()->GuestEntryOffset;
      erPollBlock=pc==0x2a9c690 || pc==0x2a9ccb5 || pc==0x2a9cd75;
    }''')
edit('lower_ops.cpp','    if (gx) B.CreateFence(AtomicOrdering::Acquire);','''    if (gx && !meta->erGxPolls) B.CreateFence(AtomicOrdering::Acquire);
    if (gx && meta->erGxPolls && erPollBlock && bytes==4 && !fpr) {
      l->setAlignment(Align(4));
      l->setAtomic(AtomicOrdering::Acquire);
    }''')
