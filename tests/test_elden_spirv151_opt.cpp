// SPDX-License-Identifier: GPL-2.0-or-later
#include "shader_recompiler/elden_spirv151_opt.h"
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <random>
#include <vector>

using namespace Shader::EldenSpirv151;

static void Push(std::vector<std::uint32_t>& s, std::uint16_t op,
                 std::initializer_list<std::uint32_t> ops) {
    s.push_back((static_cast<std::uint32_t>(ops.size() + 1) << 16) | op);
    s.insert(s.end(), ops.begin(), ops.end());
}

static void TestD1AlgebraicIdentity() {
    const std::uint32_t corners[] = {
        0u, 1u, 15u, 16u, 208u, 0x7FFFFFF0u, 0x7FFFFFFFu,
        0x80000000u, 0x80000001u, 0x8000000Fu, 0xFFFFFFF0u, 0xFFFFFFFFu
    };
    const std::uint32_t offs[] = {0u, 1u, 5u, 6u, 9u, 12u, 44u, 0x0FFFFFFFu, 0xFFFFFFFFu};
    for (std::uint32_t x : corners) {
        for (std::uint32_t c1 : offs) {
            for (std::uint32_t c2 : offs) {
                const std::int32_t sx = static_cast<std::int32_t>(x);
                const std::uint32_t sar4 = static_cast<std::uint32_t>(sx >> 4);
                const std::uint32_t and15 = x & 15u;
                const std::uint32_t lhs = ((sar4 + c1) * 16u) + (and15 + c2);
                const std::uint32_t rhs = x + (c1 * 16u + c2);
                assert(lhs == rhs);
                assert((lhs >> 2) == (rhs >> 2));
            }
        }
    }
    std::mt19937 rng(151);
    for (int i = 0; i < 200000; ++i) {
        const std::uint32_t x = rng(), c1 = rng(), c2 = rng();
        const std::uint32_t sar4 = static_cast<std::uint32_t>(static_cast<std::int32_t>(x) >> 4);
        const std::uint32_t lhs = ((sar4 + c1) * 16u) + ((x & 15u) + c2);
        const std::uint32_t rhs = x + (c1 * 16u + c2);
        assert(lhs == rhs);
    }
}

static void TestD1Spirv() {
    std::vector<std::uint32_t> s = {kSpirvMagic, 0x00010500u, 0u, 60u, 0u};
    Push(s, kOpCapability, {1u});
    Push(s, kOpEntryPoint, {4u, 10u, 0x6E69616Du, 0u});
    Push(s, kOpTypeInt, {1u, 32u, 0u});
    Push(s, kOpConstant, {1u, 2u, 4u});
    Push(s, kOpConstant, {1u, 3u, 15u});
    Push(s, kOpConstant, {1u, 4u, 16u});
    Push(s, kOpConstant, {1u, 5u, 6u});
    Push(s, kOpConstant, {1u, 6u, 12u});
    Push(s, kOpFunction, {7u, 10u, 0u, 8u});
    Push(s, kOpLabel, {20u});
    Push(s, kOpShiftRightArithmetic, {1u, 31u, 30u, 2u});
    Push(s, kOpBitwiseAnd, {1u, 32u, 3u, 30u});
    Push(s, kOpIAdd, {1u, 33u, 31u, 5u});
    Push(s, kOpIAdd, {1u, 34u, 32u, 6u});
    Push(s, kOpIMul, {1u, 35u, 33u, 4u});
    Push(s, kOpIAdd, {1u, 36u, 35u, 34u});
    Push(s, kOpIMul, {1u, 37u, 31u, 4u});
    Push(s, kOpIAdd, {1u, 38u, 37u, 32u});
    Push(s, kOpReturn, {});
    Push(s, kOpFunctionEnd, {});

    std::uint32_t hits = 0;
    const auto out = SimplifyStructuredSsboAddr(s, &hits);
    assert(hits == 2 && HasValidStream(out));
    assert(out[3] == 61u);
    bool saw_108 = false, saw_add108 = false, saw_copy = false;
    for (std::size_t ix = 5; ix < out.size();) {
        const auto wc = static_cast<std::uint16_t>(out[ix] >> 16);
        const auto op = static_cast<std::uint16_t>(out[ix] & 0xFFFFu);
        if (op == kOpConstant && wc == 4 && out[ix + 2] == 60u && out[ix + 3] == 108u) saw_108 = true;
        if (op == kOpIAdd && wc == 5 && out[ix + 2] == 36u && out[ix + 3] == 30u && out[ix + 4] == 60u) saw_add108 = true;
        if (op == kOpCopyObject && wc == 4 && out[ix + 2] == 38u && out[ix + 3] == 30u) saw_copy = true;
        ix += wc;
    }
    assert(saw_108 && saw_add108 && saw_copy);
    assert(SimplifyStructuredSsboAddr(out).empty());
    // NoWrap changes the arithmetic contract: reject before rewriting.
    auto decorated = s;
    decorated.insert(decorated.begin()+5, {(3u<<16)|71u, 36u, 4469u});
    assert(SimplifyStructuredSsboAddr(decorated).empty());
    decorated[7] = 4470u;
    assert(SimplifyStructuredSsboAddr(decorated).empty());
}

static void TestD2HoistSample() {
    std::vector<std::uint32_t> s = {kSpirvMagic, 0x00010500u, 0u, 80u, 0u};
    Push(s, kOpCapability, {1u});
    Push(s, kOpEntryPoint, {4u, 10u, 0x6E69616Du, 0u});
    Push(s, kOpFunction, {7u, 10u, 0u, 8u});
    Push(s, kOpLabel, {20u});
    Push(s, kOpLogicalNot, {2u, 22u, 21u});
    Push(s, kOpSelectionMerge, {24u, 0u});
    Push(s, kOpBranchConditional, {21u, 23u, 24u});
    Push(s, kOpLabel, {23u});
    Push(s, kOpFMul, {3u, 30u, 15u, 16u});
    Push(s, kOpCompositeConstruct, {4u, 31u, 30u, 17u});
    Push(s, kOpLoad, {5u, 32u, 11u});
    Push(s, kOpLoad, {6u, 33u, 12u});
    Push(s, kOpSampledImage, {9u, 34u, 32u, 33u});
    Push(s, kOpImageSampleImplicitLod, {13u, 35u, 34u, 31u, 0u});
    Push(s, kOpBranch, {24u});
    Push(s, kOpLabel, {24u});
    Push(s, kOpLogicalOr, {2u, 40u, 22u, 25u});
    Push(s, kOpSelectionMerge, {27u, 0u});
    Push(s, kOpBranchConditional, {40u, 26u, 27u});
    Push(s, kOpLabel, {26u});
    Push(s, kOpFMul, {3u, 50u, 15u, 16u});
    Push(s, kOpCompositeConstruct, {4u, 51u, 50u, 17u});
    Push(s, kOpLoad, {5u, 52u, 11u});
    Push(s, kOpLoad, {6u, 53u, 12u});
    Push(s, kOpSampledImage, {9u, 54u, 52u, 53u});
    Push(s, kOpImageSampleImplicitLod, {13u, 55u, 54u, 51u, 0u});
    Push(s, kOpBranch, {27u});
    Push(s, kOpLabel, {27u});
    Push(s, kOpReturn, {});
    Push(s, kOpFunctionEnd, {});

    std::uint32_t hoisted = 0;
    const auto out = HoistUnconditionalDuplicateSample(s, &hoisted);
    assert(hoisted == 1 && HasValidStream(out));
    unsigned sample_count = 0;
    bool saw_copy55 = false;
    for (std::size_t ix = 5; ix < out.size();) {
        const auto wc = static_cast<std::uint16_t>(out[ix] >> 16);
        const auto op = static_cast<std::uint16_t>(out[ix] & 0xFFFFu);
        if (op == kOpImageSampleImplicitLod) ++sample_count;
        if (op == kOpCopyObject && wc == 4 && out[ix + 2] == 55u && out[ix + 3] == 35u) saw_copy55 = true;
        ix += wc;
    }
    assert(sample_count == 1 && saw_copy55);
    assert(HoistUnconditionalDuplicateSample(out).empty());
}

static void TestD3PhiDiamond() {
    std::vector<std::uint32_t> s = {kSpirvMagic, 0x00010500u, 0u, 80u, 0u};
    Push(s, kOpCapability, {1u});
    Push(s, kOpEntryPoint, {4u, 10u, 0x6E69616Du, 0u});
    Push(s, kOpDecorate, {31u, kDecNoContraction});
    Push(s, kOpDecorate, {41u, kDecNoContraction});
    Push(s, kOpFunction, {7u, 10u, 0u, 8u});
    Push(s, kOpLabel, {20u});
    Push(s, kOpSelectionMerge, {22u, 0u});
    Push(s, kOpBranchConditional, {15u, 21u, 22u});
    Push(s, kOpLabel, {21u});
    Push(s, kOpFDiv, {3u, 31u, 16u, 17u});
    Push(s, kOpBranch, {22u});
    Push(s, kOpLabel, {22u});
    Push(s, kOpPhi, {3u, 32u, 31u, 21u, 18u, 20u});
    Push(s, kOpSelectionMerge, {24u, 0u});
    Push(s, kOpBranchConditional, {15u, 23u, 24u});
    Push(s, kOpLabel, {23u});
    Push(s, kOpFDiv, {3u, 41u, 16u, 17u});
    Push(s, kOpBranch, {24u});
    Push(s, kOpLabel, {24u});
    Push(s, kOpPhi, {3u, 42u, 41u, 23u, 18u, 22u});
    Push(s, kOpReturn, {});
    Push(s, kOpFunctionEnd, {});

    std::uint32_t deduped = 0;
    const auto out = EliminateDuplicateSameCondPhiDiamond(s, &deduped);
    assert(deduped == 1 && HasValidStream(out));
    unsigned fdivs = 0;
    bool saw_copy42 = false;
    for (std::size_t ix = 5; ix < out.size();) {
        const auto wc = static_cast<std::uint16_t>(out[ix] >> 16);
        const auto op = static_cast<std::uint16_t>(out[ix] & 0xFFFFu);
        if (op == kOpFDiv) ++fdivs;
        if (op == kOpCopyObject && wc == 4 && out[ix + 2] == 42u && out[ix + 3] == 32u) saw_copy42 = true;
        ix += wc;
    }
    assert(fdivs == 1 && saw_copy42);
    assert(EliminateDuplicateSameCondPhiDiamond(out).empty());
}

int main() {
    TestD1AlgebraicIdentity();
    TestD1Spirv();
    TestD2HoistSample();
    TestD3PhiDiamond();
    std::printf("ER151 exact SPIR-V tests passed (D1+D2+D3)\n");
    return 0;
}
