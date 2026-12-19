// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <llvm/IR/IRBuilder.h>

namespace bbr {
// FEX splits YMM into two 128-bit accesses on armv8.2. The caller
// resolves the address (including the high half's offset) independently.
// A select after a regular load would fault on inactive lanes across a page.
inline llvm::Value* eldenMasked(llvm::IRBuilder<>& b, unsigned bytes,
                                llvm::Value* address, llvm::Value* mask,
                                llvm::Value* data) {
  using namespace llvm;
  auto* lanes = FixedVectorType::get(b.getIntNTy(bytes * 8), 16 / bytes);
  auto* zero = Constant::getNullValue(lanes);
  auto* enabled = b.CreateICmpSLT(b.CreateBitCast(mask, lanes), zero);
  auto* ptr = b.CreateIntToPtr(address, b.getPtrTy());
  if (data)
    return b.CreateMaskedStore(b.CreateBitCast(data, lanes), ptr, Align(1), enabled);
  auto* value = b.CreateMaskedLoad(lanes, ptr, Align(1), enabled, zero);
  return b.CreateBitCast(value, mask->getType());
}
} // namespace bbr
