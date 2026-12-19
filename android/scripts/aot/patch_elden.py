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
     '#define BBR_COMPILER_VERSION "5-elden-jumps"')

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
