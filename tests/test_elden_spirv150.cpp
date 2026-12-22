// SPDX-License-Identifier: GPL-2.0-or-later
#include "shader_recompiler/elden_spirv150.h"
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <vector>

using namespace Shader::EldenSpirv150;

static void PushInst(std::vector<std::uint32_t>& out, std::uint16_t op,
                     std::initializer_list<std::uint32_t> ops) {
    out.push_back((static_cast<std::uint32_t>(ops.size() + 1) << 16) | op);
    out.insert(out.end(), ops.begin(), ops.end());
}

static std::vector<std::uint32_t> BuildSamplePs(bool include_const_zero,
                                                bool include_sample_mask,
                                                bool include_frag_depth) {
    std::vector<std::uint32_t> s = {kSpirvMagic, 0x00010500u, 0u, 40u, 0u};
    PushInst(s, kOpCapability, {1u});
    PushInst(s, kOpCapability, {kCapSampleRateShading});
    PushInst(s, kOpEntryPoint, {4u, 4u, 0x6E69616Du, 0x00000000u, 10u, 11u});
    if (include_frag_depth) {
        PushInst(s, kOpExecutionMode, {4u, kExecModeDepthReplacing});
    }
    PushInst(s, kOpName, {10u, 0x5F6C67u});
    PushInst(s, kOpDecorate, {10u, kDecBuiltIn, kBuiltInSampleId});
    PushInst(s, kOpDecorate, {11u, kDecSample});
    if (include_sample_mask) {
        PushInst(s, kOpDecorate, {12u, kDecBuiltIn, kBuiltInSampleMask});
    }
    PushInst(s, kOpDecorate, {21u, kDecNoContraction});
    PushInst(s, kOpDecorate, {23u, kDecNoContraction});

    PushInst(s, kOpTypeInt, {1u, 32u, 0u});
    if (include_const_zero) {
        PushInst(s, kOpConstant, {1u, 2u, 0u});
    }
    PushInst(s, kOpVariable, {5u, 10u, 1u});
    PushInst(s, kOpVariable, {6u, 11u, 1u});

    PushInst(s, kOpFunction, {7u, 4u, 0u, 8u});
    PushInst(s, kOpLabel, {30u});
    PushInst(s, kOpLoad, {1u, 20u, 10u});
    PushInst(s, 133u, {9u, 21u, 15u, 16u});
    PushInst(s, 184u, {13u, 22u, 21u, 17u});
    PushInst(s, kOpBranchConditional, {22u, 31u, 32u});

    PushInst(s, kOpLabel, {31u});
    PushInst(s, kOpDemoteToHelperInvocation, {});
    PushInst(s, kOpBranch, {32u});

    PushInst(s, kOpLabel, {32u});
    PushInst(s, 129u, {9u, 23u, 18u, 19u});
    PushInst(s, 253u, {});
    PushInst(s, 56u, {});
    return s;
}

int main() {
    {
        const auto orig = BuildSamplePs(true, false, false);
        const auto st0 = InspectStats(orig);
        assert(st0.valid_stream && st0.sample_rate_cap == 1 && st0.sample_decors == 1 &&
               st0.sample_id_builtin == 1 && st0.no_contraction == 2 && st0.demotes == 1);

        const auto folded = FoldSingleSample(orig);
        assert(!folded.empty());
        const auto st1 = InspectStats(folded);
        assert(st1.valid_stream && st1.sample_rate_cap == 0 &&
               st1.sample_decors == 0 && st1.sample_id_builtin == 0 &&
               st1.no_contraction == 2);

        bool saw_copy = false;
        for (std::size_t ix = 5; ix < folded.size();) {
            const std::uint32_t wc = folded[ix] >> 16;
            const std::uint16_t op = static_cast<std::uint16_t>(folded[ix] & 0xFFFFu);
            if (op == kOpCopyObject && wc == 4 && folded[ix + 1] == 1u &&
                folded[ix + 2] == 20u && folded[ix + 3] == 2u) {
                saw_copy = true;
            }
            ix += wc;
        }
        assert(saw_copy);
        assert(FoldSingleSample(folded).empty());
    }

    {
        const auto orig = BuildSamplePs(false, false, false);
        const auto folded = FoldSingleSample(orig);
        assert(!folded.empty());
        assert(folded[3] == orig[3] + 1);
        const auto st1 = InspectStats(folded);
        assert(st1.valid_stream && st1.sample_rate_cap == 0 &&
               st1.sample_decors == 0 && st1.sample_id_builtin == 0);
        bool saw_const0 = false;
        bool saw_copy = false;
        for (std::size_t ix = 5; ix < folded.size();) {
            const std::uint32_t wc = folded[ix] >> 16;
            const std::uint16_t op = static_cast<std::uint16_t>(folded[ix] & 0xFFFFu);
            if (op == kOpConstant && wc == 4 && folded[ix + 1] == 1u &&
                folded[ix + 2] == 40u && folded[ix + 3] == 0u) {
                saw_const0 = true;
            }
            if (op == kOpCopyObject && wc == 4 && folded[ix + 2] == 20u &&
                folded[ix + 3] == 40u) {
                saw_copy = true;
            }
            ix += wc;
        }
        assert(saw_const0 && saw_copy);
    }

    {
        const auto orig = BuildSamplePs(true, true, false);
        assert(FoldSingleSample(orig).empty());
    }

    {
        const auto orig = BuildSamplePs(true, false, false);
        const auto relaxed = RelaxPsNoContraction(orig, true);
        assert(!relaxed.empty());
        const auto st = InspectStats(relaxed);
        assert(st.valid_stream && st.no_contraction == 1);
        bool kept_21 = false;
        bool kept_23 = false;
        for (std::size_t ix = 5; ix < relaxed.size();) {
            const std::uint32_t wc = relaxed[ix] >> 16;
            const std::uint16_t op = static_cast<std::uint16_t>(relaxed[ix] & 0xFFFFu);
            if (op == kOpDecorate && wc == 3 && relaxed[ix + 2] == kDecNoContraction) {
                if (relaxed[ix + 1] == 21u) kept_21 = true;
                if (relaxed[ix + 1] == 23u) kept_23 = true;
            }
            ix += wc;
        }
        assert(kept_21 && !kept_23);

        // Chained FoldSingleSample + RelaxPsNoContraction
        const auto folded = FoldSingleSample(orig);
        const auto both = RelaxPsNoContraction(folded, true);
        const auto st_both = InspectStats(both);
        assert(st_both.valid_stream && st_both.sample_rate_cap == 0 &&
               st_both.sample_decors == 0 && st_both.sample_id_builtin == 0 &&
               st_both.no_contraction == 1);
    }

    {
        const auto orig = BuildSamplePs(true, false, true);
        assert(RelaxPsNoContraction(orig, true).empty());
    }

    {
        // Literal 10 equals the sample variable ID; this is not a use of it.
        auto original = BuildSamplePs(true, false, false);
        for (std::size_t ix=5; ix<original.size();) {
            const auto wc=original[ix]>>16;
            if ((original[ix]&0xffff)==kOpFunction) {
                const std::uint32_t literal[]={ (4u<<16)|kOpConstant, 1u, 39u, 10u };
                original.insert(original.begin()+ix, std::begin(literal), std::end(literal));
                break;
            }
            ix+=wc;
        }
        assert(!FoldSingleSample(original).empty());
        assert(IsKnownLiteralOperand(79,5) && !IsKnownLiteralOperand(79,3));
        assert(IsKnownLiteralOperand(72,2) && !IsKnownLiteralOperand(72,1));
    }
    std::printf("ER150 SPIR-V tests passed (FoldSingleSample + RelaxPsNoContraction)\n");
    return 0;
}
