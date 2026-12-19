// SPDX-License-Identifier: GPL-3.0-or-later
// Run the very same LLVM lowering used by the Android recompiler.
#include "../android/scripts/aot/elden_masked.h"
#include <llvm/ExecutionEngine/MCJIT.h>
#include <llvm/IR/Verifier.h>
#include <llvm/Support/TargetSelect.h>
#include <sys/mman.h>
#include <unistd.h>
#include <cassert>
#include <cstring>
using namespace llvm;

int main() {
    InitializeNativeTarget();
    InitializeNativeTargetAsmPrinter();
    LLVMContext c;
    auto m = std::make_unique<Module>("masked", c);
    IRBuilder<> b(c);
    auto p = b.getPtrTy();
    auto v = FixedVectorType::get(b.getInt64Ty(), 2);
    for (unsigned e : {4u, 8u}) for (bool store : {false,true}) {
        auto name = std::string(store ? "store" : "load") + std::to_string(e);
        auto f = Function::Create(FunctionType::get(b.getVoidTy(), {p,p,p}, false),
                                  Function::ExternalLinkage, name, m.get());
        b.SetInsertPoint(BasicBlock::Create(c, "entry", f));
        auto a = b.CreatePtrToInt(f->getArg(0), b.getInt64Ty());
        auto mask = b.CreateAlignedLoad(v, f->getArg(1), Align(1));
        auto data = store ? b.CreateAlignedLoad(v, f->getArg(2), Align(1)) : nullptr;
        auto result = bbr::eldenMasked(b, e, a, mask, data);
        if (!store) b.CreateAlignedStore(result, f->getArg(2), Align(1));
        b.CreateRetVoid();
    }
    assert(!verifyModule(*m, &errs()));
    std::unique_ptr<ExecutionEngine> jit(EngineBuilder(std::move(m)).create());
    assert(jit);
    using Fn = void(*)(void*,void*,void*);
    long page = sysconf(_SC_PAGESIZE);
    auto mem = static_cast<unsigned char*>(mmap(nullptr, 2*page, PROT_READ|PROT_WRITE,
                                               MAP_PRIVATE|MAP_ANONYMOUS, -1, 0));
    assert(mem != MAP_FAILED && !mprotect(mem+page, page, PROT_NONE));
    for (unsigned e : {4u, 8u}) {
        auto load = reinterpret_cast<Fn>(jit->getFunctionAddress("load"+std::to_string(e)));
        auto store = reinterpret_cast<Fn>(jit->getFunctionAddress("store"+std::to_string(e)));
        assert(load && store);
        for (unsigned n=0; n<=16/e; ++n) for (unsigned bits=0; bits<(1u<<n); ++bits) {
            auto ptr = mem + page - n*e - 1;
            unsigned char mask[16], data[16], out[16];
            for (unsigned i=0; i<16; ++i) {
                mask[i] = (i%e==e-1 && (bits & (1u<<(i/e)))) ? 0x80 : 0x7f;
                data[i] = i+1;
            }
            memset(ptr, 0xab, n*e+1);
            store(ptr, mask, data);
            load(ptr, mask, out);
            for (unsigned i=0; i<16; ++i) {
                bool on = bits & (1u<<(i/e));
                if (i<n*e) assert(ptr[i] == (on ? data[i] : 0xab));
                assert(out[i] == (on ? data[i] : 0));
            }
            assert(ptr[n*e]==0xab);
        }
    }
    munmap(mem, 2*page);
}
