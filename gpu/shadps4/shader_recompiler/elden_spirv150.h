// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Shader::EldenSpirv150 {

inline bool SingleSampleEnabled() {
    static const bool enabled = [] {
        const auto* v = std::getenv("BB_ER150_SINGLE_SAMPLE_FOLD");
        return v && v[0] == '1' && v[1] == 0;
    }();
    return enabled;
}

constexpr std::uint32_t kSpirvMagic = 0x07230203u;

constexpr std::uint16_t kOpName = 5;
constexpr std::uint16_t kOpExtInstImport = 11;
constexpr std::uint16_t kOpExtInst = 12;
constexpr std::uint16_t kOpEntryPoint = 15;
constexpr std::uint16_t kOpExecutionMode = 16;
constexpr std::uint16_t kOpCapability = 17;
constexpr std::uint16_t kOpTypeInt = 21;
constexpr std::uint16_t kOpConstant = 43;
constexpr std::uint16_t kOpFunction = 54;
constexpr std::uint16_t kOpVariable = 59;
constexpr std::uint16_t kOpLoad = 61;
constexpr std::uint16_t kOpDecorate = 71;
constexpr std::uint16_t kOpCopyObject = 83;
constexpr std::uint16_t kOpPhi = 245;
constexpr std::uint16_t kOpLabel = 248;
constexpr std::uint16_t kOpBranch = 249;
constexpr std::uint16_t kOpBranchConditional = 250;
constexpr std::uint16_t kOpSwitch = 251;
constexpr std::uint16_t kOpKill = 252;
constexpr std::uint16_t kOpTerminateInvocation = 4416;
constexpr std::uint16_t kOpDemoteToHelperInvocation = 5380;

constexpr std::uint32_t kCapSampleRateShading = 35;
constexpr std::uint32_t kDecBuiltIn = 11;
constexpr std::uint32_t kDecSample = 17;
constexpr std::uint32_t kDecNoContraction = 42;

constexpr std::uint32_t kBuiltInSampleId = 18;
constexpr std::uint32_t kBuiltInSamplePosition = 19;
constexpr std::uint32_t kBuiltInSampleMask = 20;
constexpr std::uint32_t kBuiltInFragDepth = 24;
constexpr std::uint32_t kBuiltInFragStencilRefEXT = 5014;

constexpr std::uint32_t kExecModeDepthReplacing = 12;
constexpr std::uint32_t kExecModeStencilRefReplacingEXT = 5027;
constexpr std::uint32_t kGlslStd450InterpolateAtSample = 77;

struct Stats {
    std::uint32_t words{};
    std::uint32_t ops{};
    std::uint32_t sample_rate_cap{};
    std::uint32_t sample_decors{};
    std::uint32_t sample_id_builtin{};
    std::uint32_t no_contraction{};
    std::uint32_t demotes{};
    bool writes_depth_or_stencil{};
    bool valid_stream{};
};

inline bool HasValidStream(std::span<const std::uint32_t> spv) noexcept {
    if (spv.size() < 5 || spv[0] != kSpirvMagic || spv[3] == 0) {
        return false;
    }
    std::size_t ix = 5;
    while (ix < spv.size()) {
        const std::uint32_t wc = spv[ix] >> 16;
        if (wc == 0 || wc > spv.size() - ix) {
            return false;
        }
        ix += wc;
    }
    return ix == spv.size();
}

inline bool MatchesLiteralString(std::span<const std::uint32_t> words, const char* expected) noexcept {
    std::size_t pos = 0;
    for (std::uint32_t w : words) {
        for (unsigned shift = 0; shift < 32; shift += 8) {
            const char c = static_cast<char>((w >> shift) & 0xFFu);
            if (expected[pos] != c) {
                return false;
            }
            if (c == '\0') {
                return true;
            }
            ++pos;
        }
    }
    return false;
}

inline std::size_t LiteralStringWordCount(std::span<const std::uint32_t> words) noexcept {
    for (std::size_t i = 0; i < words.size(); ++i) {
        const std::uint32_t w = words[i];
        if (((w & 0x000000FFu) == 0u) || ((w & 0x0000FF00u) == 0u) ||
            ((w & 0x00FF0000u) == 0u) || ((w & 0xFF000000u) == 0u)) {
            return i + 1;
        }
    }
    return words.size();
}

inline Stats InspectStats(std::span<const std::uint32_t> spv) noexcept {
    Stats s{};
    s.words = static_cast<std::uint32_t>(spv.size());
    if (!HasValidStream(spv)) {
        return s;
    }
    s.valid_stream = true;
    for (std::size_t ix = 5; ix < spv.size();) {
        const std::uint32_t wc = spv[ix] >> 16;
        const std::uint16_t op = static_cast<std::uint16_t>(spv[ix] & 0xFFFFu);
        ++s.ops;
        if (op == kOpCapability && wc == 2 && spv[ix + 1] == kCapSampleRateShading) {
            ++s.sample_rate_cap;
        } else if (op == kOpExecutionMode && wc >= 3) {
            if (spv[ix + 2] == kExecModeDepthReplacing ||
                spv[ix + 2] == kExecModeStencilRefReplacingEXT) {
                s.writes_depth_or_stencil = true;
            }
        } else if (op == kOpDecorate && wc >= 3) {
            const std::uint32_t dec = spv[ix + 2];
            if (dec == kDecSample) {
                ++s.sample_decors;
            } else if (dec == kDecNoContraction) {
                ++s.no_contraction;
            } else if (dec == kDecBuiltIn && wc >= 4) {
                const std::uint32_t bi = spv[ix + 3];
                if (bi == kBuiltInSampleId) {
                    ++s.sample_id_builtin;
                } else if (bi == kBuiltInFragDepth || bi == kBuiltInFragStencilRefEXT) {
                    s.writes_depth_or_stencil = true;
                }
            }
        } else if (op == kOpDemoteToHelperInvocation || op == kOpKill ||
                   op == kOpTerminateInvocation) {
            ++s.demotes;
        }
        ix += wc;
    }
    return s;
}

// Bit-exact transform for Vulkan pipelines with rasterizationSamples == 1 and
// standardSampleLocations == true (Vulkan Spec 15.5 & 26.5):
//   - Folds BuiltIn SampleId loads to constant u32/i32(0) via OpCopyObject
//   - Removes SampleId variable from OpEntryPoint, annotations, and declarations
//   - Strips OpDecorate ... Sample from fragment inputs
//   - Strips OpCapability SampleRateShading when no other sample-rate op exists
// Returns an empty vector if nothing changed or if unsafe sample-rate ops exist.
// Literal operands may have the same numeric value as an SSA ID after cache
// renumbering. Only ignore positions that the SPIR-V grammar defines as literal.
inline bool IsKnownLiteralOperand(std::uint16_t opcode, std::uint32_t operand) {
    switch (opcode) {
    case 6:  return operand >= 2; // OpMemberName: member index, literal string
    case 8:  return operand >= 2; // OpLine: line, column
    case 16: return operand >= 2; // OpExecutionMode (not OpExecutionModeId)
    case 17: return operand == 1; // OpCapability
    case 43: return operand >= 3; // OpConstant: literal value words
    case 72: return operand == 2 || operand == 3; // member, decoration
    case 79: return operand >= 5; // OpVectorShuffle: component literals
    case 81: return operand >= 4; // OpCompositeExtract: indexes
    case 82: return operand >= 5; // OpCompositeInsert: indexes
    default: return false;
    }
}

inline std::vector<std::uint32_t> FoldSingleSample(std::span<const std::uint32_t> spv) {
    if (!HasValidStream(spv)) {
        return {};
    }

    std::uint32_t glsl_ext_id = 0;
    std::uint32_t sample_id_var = 0;
    std::uint32_t u32_type_id = 0;
    std::uint32_t i32_type_id = 0;
    std::uint32_t u32_zero_id = 0;
    std::uint32_t i32_zero_id = 0;
    std::uint32_t sample_id_load_type = 0;
    bool has_sample_cap = false;
    bool has_sample_decor = false;
    bool unsafe_sample_feature = false;
    bool fragment = false;

    for (std::size_t ix = 5; ix < spv.size();) {
        const std::uint32_t wc = spv[ix] >> 16;
        const std::uint16_t op = static_cast<std::uint16_t>(spv[ix] & 0xFFFFu);
        if (op == kOpEntryPoint) {
            if (fragment || wc < 4 || spv[ix + 1] != 4) return {};
            fragment = true;
        } else if (op == kOpCapability && wc == 2 && spv[ix + 1] >= 61 && spv[ix + 1] <= 68) {
            return {}; // subgroup topology depends on invocation frequency
        } else if ((op == 72 && wc >= 4 && (spv[ix + 3] == kDecBuiltIn || spv[ix + 3] == kDecSample)) || op == 73 || op == 74 || op == 75 || op == 5381) {
            return {}; // member/group decorations or helper invocation queries
        } else if (op == kOpExtInstImport && wc >= 3) {
            if (MatchesLiteralString(spv.subspan(ix + 2, wc - 2), "GLSL.std.450")) {
                glsl_ext_id = spv[ix + 1];
            }
        } else if (op == kOpCapability && wc == 2 && spv[ix + 1] == kCapSampleRateShading) {
            has_sample_cap = true;
        } else if (op == kOpDecorate && wc >= 3) {
            const std::uint32_t dec = spv[ix + 2];
            if (dec == kDecSample) {
                has_sample_decor = true;
            } else if (dec == kDecBuiltIn && wc >= 4) {
                const std::uint32_t bi = spv[ix + 3];
                if (bi == kBuiltInSampleId) {
                    if (sample_id_var != 0 && sample_id_var != spv[ix + 1]) {
                        unsafe_sample_feature = true;
                    }
                    sample_id_var = spv[ix + 1];
                } else if (bi == kBuiltInSamplePosition || bi == kBuiltInSampleMask || bi == 23 || bi == 4993 || bi == 4994) {
                    unsafe_sample_feature = true;
                }
            }
        } else if (op == kOpTypeInt && wc == 4 && spv[ix + 2] == 32) {
            if (spv[ix + 3] == 0 && u32_type_id == 0) {
                u32_type_id = spv[ix + 1];
            } else if (spv[ix + 3] == 1 && i32_type_id == 0) {
                i32_type_id = spv[ix + 1];
            }
        } else if (op == kOpConstant && wc == 4 && spv[ix + 3] == 0) {
            if (spv[ix + 1] == u32_type_id && u32_zero_id == 0) {
                u32_zero_id = spv[ix + 2];
            } else if (spv[ix + 1] == i32_type_id && i32_zero_id == 0) {
                i32_zero_id = spv[ix + 2];
            }
        } else if (op == kOpExtInst && wc >= 5 && glsl_ext_id != 0 &&
                   spv[ix + 3] == glsl_ext_id &&
                   spv[ix + 4] == kGlslStd450InterpolateAtSample) {
            unsafe_sample_feature = true;
        }
        ix += wc;
    }

    if (!fragment || unsafe_sample_feature || (!has_sample_cap && !has_sample_decor && sample_id_var == 0)) {
        return {};
    }

    if (sample_id_var != 0) {
        for (std::size_t ix = 5; ix < spv.size();) {
            const std::uint32_t wc = spv[ix] >> 16;
            const std::uint16_t op = static_cast<std::uint16_t>(spv[ix] & 0xFFFFu);
            if (op == kOpEntryPoint || op == kOpDecorate || op == kOpName ||
                (op == kOpVariable && wc >= 4 && spv[ix + 2] == sample_id_var)) {
                ix += wc;
                continue;
            }
            if (op == kOpLoad && wc >= 4 && spv[ix + 3] == sample_id_var) {
                if (wc >= 5 && (spv[ix + 4] & 0x1u) != 0u) {
                    return {};
                }
                const std::uint32_t res_ty = spv[ix + 1];
                if (res_ty != u32_type_id && res_ty != i32_type_id) {
                    return {};
                }
                if (sample_id_load_type == 0) {
                    sample_id_load_type = res_ty;
                } else if (sample_id_load_type != res_ty) {
                    return {};
                }
                ix += wc;
                continue;
            }
            for (std::uint32_t k = 1; k < wc; ++k) {
                if (spv[ix + k] == sample_id_var && !IsKnownLiteralOperand(op, k)) {
                    return {};
                }
            }
            ix += wc;
        }
    }

    std::uint32_t bound = spv[3];
    std::uint32_t zero_const_id = 0;
    bool need_insert_zero = false;
    if (sample_id_var != 0 && sample_id_load_type != 0) {
        if (sample_id_load_type == u32_type_id) {
            if (u32_zero_id != 0) {
                zero_const_id = u32_zero_id;
            } else {
                zero_const_id = bound++;
                need_insert_zero = true;
            }
        } else if (sample_id_load_type == i32_type_id) {
            if (i32_zero_id != 0) {
                zero_const_id = i32_zero_id;
            } else {
                zero_const_id = bound++;
                need_insert_zero = true;
            }
        }
    }

    std::vector<std::uint32_t> out;
    out.reserve(spv.size() + (need_insert_zero ? 4 : 0));
    out.insert(out.end(), spv.begin(), spv.begin() + 5);
    out[3] = bound;

    bool inserted_zero = false;
    bool changed = false;
    for (std::size_t ix = 5; ix < spv.size();) {
        const std::uint32_t wc = spv[ix] >> 16;
        const std::uint16_t op = static_cast<std::uint16_t>(spv[ix] & 0xFFFFu);

        if (op == kOpCapability && wc == 2 && spv[ix + 1] == kCapSampleRateShading) {
            changed = true;
            ix += wc;
            continue;
        }
        if (op == kOpDecorate && wc >= 3) {
            if (spv[ix + 2] == kDecSample ||
                (sample_id_var != 0 && spv[ix + 1] == sample_id_var)) {
                changed = true;
                ix += wc;
                continue;
            }
        }
        if (op == kOpName && wc >= 2 && sample_id_var != 0 && spv[ix + 1] == sample_id_var) {
            changed = true;
            ix += wc;
            continue;
        }
        if (op == kOpVariable && wc >= 4 && sample_id_var != 0 && spv[ix + 2] == sample_id_var) {
            changed = true;
            ix += wc;
            continue;
        }
        if (op == kOpEntryPoint && wc >= 4 && sample_id_var != 0) {
            const std::size_t name_words = LiteralStringWordCount(spv.subspan(ix + 3, wc - 3));
            const std::size_t iface_start = 3 + name_words;
            std::vector<std::uint32_t> ep;
            ep.reserve(wc);
            for (std::size_t k = 0; k < iface_start && k < wc; ++k) {
                ep.push_back(spv[ix + k]);
            }
            for (std::size_t k = iface_start; k < wc; ++k) {
                if (spv[ix + k] == sample_id_var) {
                    changed = true;
                } else {
                    ep.push_back(spv[ix + k]);
                }
            }
            ep[0] = (static_cast<std::uint32_t>(ep.size()) << 16) | kOpEntryPoint;
            out.insert(out.end(), ep.begin(), ep.end());
            ix += wc;
            continue;
        }
        if (op == kOpLoad && wc >= 4 && sample_id_var != 0 && spv[ix + 3] == sample_id_var) {
            out.push_back((4u << 16) | kOpCopyObject);
            out.push_back(spv[ix + 1]);
            out.push_back(spv[ix + 2]);
            out.push_back(zero_const_id);
            changed = true;
            ix += wc;
            continue;
        }

        out.insert(out.end(), spv.begin() + static_cast<std::ptrdiff_t>(ix),
                   spv.begin() + static_cast<std::ptrdiff_t>(ix + wc));

        if (need_insert_zero && !inserted_zero && op == kOpTypeInt && wc == 4 &&
            spv[ix + 1] == sample_id_load_type) {
            out.push_back((4u << 16) | kOpConstant);
            out.push_back(sample_id_load_type);
            out.push_back(zero_const_id);
            out.push_back(0u);
            inserted_zero = true;
            changed = true;
        }
        ix += wc;
    }

    if (!changed || (need_insert_zero && !inserted_zero)) {
        return {};
    }
    return out;
}

// Relaxes OpDecorate %id NoContraction on fragment shaders that do not write
// FragDepth or FragStencilRef so Mesa/Turnip NIR can fuse fmul+fadd into
// mad.f32 / fma.f32 and lower GPR pressure.
// When keep_demote_exact == true, preserves NoContraction on the full SSA
// backward slice feeding any branch condition that leads to a Demote/Kill block.
inline std::vector<std::uint32_t> RelaxPsNoContraction(std::span<const std::uint32_t> spv,
                                                       bool keep_demote_exact = true) {
    const Stats stats = InspectStats(spv);
    if (!stats.valid_stream || stats.no_contraction == 0 || stats.writes_depth_or_stencil) {
        return {};
    }

    std::unordered_set<std::uint32_t> protected_ids;
    if (keep_demote_exact && stats.demotes > 0) {
        std::unordered_map<std::uint32_t, std::vector<std::uint32_t>> def_operands;
        std::unordered_set<std::uint32_t> demote_blocks;
        struct BranchCond {
            std::uint32_t cond_id;
            std::uint32_t block_id;
            std::vector<std::uint32_t> targets;
        };
        std::vector<BranchCond> branches;
        std::unordered_map<std::uint32_t, std::vector<std::uint32_t>> predecessors;

        bool in_function = false;
        std::uint32_t cur_block = 0;
        for (std::size_t ix = 5; ix < spv.size();) {
            const std::uint32_t wc = spv[ix] >> 16;
            const std::uint16_t op = static_cast<std::uint16_t>(spv[ix] & 0xFFFFu);
            if (op == kOpFunction) {
                in_function = true;
            } else if (in_function) {
                if (op == kOpLabel && wc >= 2) {
                    cur_block = spv[ix + 1];
                } else if (op == kOpDemoteToHelperInvocation || op == kOpKill ||
                           op == kOpTerminateInvocation) {
                    if (cur_block != 0) {
                        demote_blocks.insert(cur_block);
                    }
                } else if (op == kOpBranch && wc >= 2 && cur_block != 0) {
                    predecessors[spv[ix + 1]].push_back(cur_block);
                } else if (op == kOpBranchConditional && wc >= 4 && cur_block != 0) {
                    BranchCond bc{spv[ix + 1], cur_block, {spv[ix + 2], spv[ix + 3]}};
                    predecessors[spv[ix + 2]].push_back(cur_block);
                    predecessors[spv[ix + 3]].push_back(cur_block);
                    branches.push_back(std::move(bc));
                } else if (op == kOpSwitch && wc >= 3 && cur_block != 0) {
                    BranchCond bc{spv[ix + 1], cur_block, {spv[ix + 2]}};
                    predecessors[spv[ix + 2]].push_back(cur_block);
                    for (std::size_t k = 4; k < wc; k += 2) {
                        bc.targets.push_back(spv[ix + k]);
                        predecessors[spv[ix + k]].push_back(cur_block);
                    }
                    branches.push_back(std::move(bc));
                } else if (wc >= 4) {
                    const std::uint32_t res_id = spv[ix + 2];
                    if (res_id < spv[3]) {
                        auto& ops = def_operands[res_id];
                        if (op == kOpPhi) {
                            for (std::size_t k = 3; k + 1 < wc; k += 2) {
                                ops.push_back(spv[ix + k]);
                            }
                        } else {
                            for (std::size_t k = 3; k < wc; ++k) {
                                ops.push_back(spv[ix + k]);
                            }
                        }
                    }
                }
            }
            ix += wc;
        }

        std::unordered_set<std::uint32_t> reaches_demote = demote_blocks;
        std::vector<std::uint32_t> cfg_stack(demote_blocks.begin(), demote_blocks.end());
        while (!cfg_stack.empty()) {
            const std::uint32_t b = cfg_stack.back();
            cfg_stack.pop_back();
            if (const auto it = predecessors.find(b); it != predecessors.end()) {
                for (std::uint32_t pred : it->second) {
                    if (reaches_demote.insert(pred).second) {
                        cfg_stack.push_back(pred);
                    }
                }
            }
        }

        std::vector<std::uint32_t> ssa_stack;
        for (const auto& br : branches) {
            bool controls_demote = false;
            for (std::uint32_t tgt : br.targets) {
                if (reaches_demote.contains(tgt)) {
                    controls_demote = true;
                    break;
                }
            }
            if (controls_demote && protected_ids.insert(br.cond_id).second) {
                ssa_stack.push_back(br.cond_id);
            }
        }
        while (!ssa_stack.empty()) {
            const std::uint32_t id = ssa_stack.back();
            ssa_stack.pop_back();
            if (const auto it = def_operands.find(id); it != def_operands.end()) {
                for (std::uint32_t dep : it->second) {
                    if (protected_ids.insert(dep).second) {
                        ssa_stack.push_back(dep);
                    }
                }
            }
        }
    }

    std::vector<std::uint32_t> out;
    out.reserve(spv.size());
    out.insert(out.end(), spv.begin(), spv.begin() + 5);
    bool changed = false;
    for (std::size_t ix = 5; ix < spv.size();) {
        const std::uint32_t wc = spv[ix] >> 16;
        const std::uint16_t op = static_cast<std::uint16_t>(spv[ix] & 0xFFFFu);
        if (op == kOpDecorate && wc == 3 && spv[ix + 2] == kDecNoContraction &&
            !protected_ids.contains(spv[ix + 1])) {
            changed = true;
            ix += wc;
            continue;
        }
        out.insert(out.end(), spv.begin() + static_cast<std::ptrdiff_t>(ix),
                   spv.begin() + static_cast<std::ptrdiff_t>(ix + wc));
        ix += wc;
    }
    return changed ? out : std::vector<std::uint32_t>{};
}

} // namespace Shader::EldenSpirv150
