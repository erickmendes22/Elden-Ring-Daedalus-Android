// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdlib>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Shader::EldenSpirv151 {

constexpr std::uint32_t kSpirvMagic = 0x07230203u;

// Exact Khronos SPIR-V opcodes (verified against spirv.h)
constexpr std::uint16_t kOpName = 5;
constexpr std::uint16_t kOpEntryPoint = 15;
constexpr std::uint16_t kOpCapability = 17;
constexpr std::uint16_t kOpTypeInt = 21;
constexpr std::uint16_t kOpConstant = 43;
constexpr std::uint16_t kOpFunction = 54;
constexpr std::uint16_t kOpFunctionEnd = 56;
constexpr std::uint16_t kOpVariable = 59;
constexpr std::uint16_t kOpLoad = 61;
constexpr std::uint16_t kOpStore = 62;
constexpr std::uint16_t kOpAccessChain = 65;
constexpr std::uint16_t kOpDecorate = 71;
constexpr std::uint16_t kOpMemberDecorate = 72;
constexpr std::uint16_t kOpCompositeConstruct = 80;
constexpr std::uint16_t kOpCompositeExtract = 81;
constexpr std::uint16_t kOpCopyObject = 83;
constexpr std::uint16_t kOpSampledImage = 86;
constexpr std::uint16_t kOpImageSampleImplicitLod = 87;
constexpr std::uint16_t kOpBitcast = 124;
constexpr std::uint16_t kOpSNegate = 126;
constexpr std::uint16_t kOpFNegate = 127;
constexpr std::uint16_t kOpIAdd = 128;
constexpr std::uint16_t kOpFAdd = 129;
constexpr std::uint16_t kOpISub = 130;
constexpr std::uint16_t kOpFSub = 131;
constexpr std::uint16_t kOpIMul = 132;
constexpr std::uint16_t kOpFMul = 133;
constexpr std::uint16_t kOpFDiv = 136;
constexpr std::uint16_t kOpLogicalOr = 166;
constexpr std::uint16_t kOpLogicalAnd = 167;
constexpr std::uint16_t kOpLogicalNot = 168;
constexpr std::uint16_t kOpSelect = 169;
constexpr std::uint16_t kOpShiftRightLogical = 194;
constexpr std::uint16_t kOpShiftRightArithmetic = 195;
constexpr std::uint16_t kOpShiftLeftLogical = 196;
constexpr std::uint16_t kOpBitwiseOr = 197;
constexpr std::uint16_t kOpBitwiseXor = 198;
constexpr std::uint16_t kOpBitwiseAnd = 199;
constexpr std::uint16_t kOpPhi = 245;
constexpr std::uint16_t kOpLoopMerge = 246;
constexpr std::uint16_t kOpSelectionMerge = 247;
constexpr std::uint16_t kOpLabel = 248;
constexpr std::uint16_t kOpBranch = 249;
constexpr std::uint16_t kOpBranchConditional = 250;
constexpr std::uint16_t kOpSwitch = 251;
constexpr std::uint16_t kOpKill = 252;
constexpr std::uint16_t kOpReturn = 253;
constexpr std::uint16_t kOpTerminateInvocation = 4416;
constexpr std::uint16_t kOpDemoteToHelperInvocation = 5380;

constexpr std::uint32_t kDecNoContraction = 42;

struct Inst {
    std::size_t offset{};
    std::uint16_t op{};
    std::uint16_t wc{};
    std::uint32_t type_id{};
    std::uint32_t res_id{};
    std::vector<std::uint32_t> words;
};

struct PassReport {
    std::uint32_t ssbo_addr_simplified{};
    std::uint32_t dup_samples_hoisted{};
    std::uint32_t phi_diamonds_deduped{};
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

inline bool IsSingleFragmentModuleSafe(std::span<const std::uint32_t> spv) noexcept {
    if (!HasValidStream(spv)) {
        return false;
    }
    unsigned entries = 0;
    unsigned funcs = 0;
    for (std::size_t ix = 5; ix < spv.size();) {
        const std::uint32_t wc = spv[ix] >> 16;
        const std::uint16_t op = static_cast<std::uint16_t>(spv[ix] & 0xFFFFu);
        if (op == kOpEntryPoint) {
            if (wc < 4 || spv[ix + 1] != 4u) {
                return false;
            }
            ++entries;
        } else if (op == kOpFunction) {
            ++funcs;
        } else if (op == kOpCapability && wc == 2 && spv[ix + 1] >= 61u && spv[ix + 1] <= 68u) {
            return false;
        }
        ix += wc;
    }
    return entries == 1 && funcs == 1;
}

inline bool IsPureValueOp(std::uint16_t op) noexcept {
    switch (op) {
    case kOpBitcast:
    case kOpSNegate:
    case kOpFNegate:
    case kOpIAdd:
    case kOpFAdd:
    case kOpISub:
    case kOpFSub:
    case kOpIMul:
    case kOpFMul:
    case kOpFDiv:
    case kOpLogicalOr:
    case kOpLogicalAnd:
    case kOpLogicalNot:
    case kOpSelect:
    case kOpShiftRightLogical:
    case kOpShiftRightArithmetic:
    case kOpShiftLeftLogical:
    case kOpBitwiseOr:
    case kOpBitwiseXor:
    case kOpBitwiseAnd:
    case kOpCompositeConstruct:
    case kOpCompositeExtract:
    case kOpCopyObject:
        return true;
    default:
        return false;
    }
}

// ============================================================================
// Pass D1: Bit-exact SSBO address simplification over Z / 2^32 Z
//   (((x >>s 4) + c1) * 16) + ((x & 15) + c2) == x + (16*c1 + c2)  (mod 2^32)
//   ((x >>s 4) * 16) + (x & 15)               == x                 (mod 2^32)
// ============================================================================
inline bool SsboAddressEnabled() {
    static const bool enabled = [] {
        const char* v = std::getenv("BB_ER151_SSBO_ADDR");
        return v && v[0] == '1' && v[1] == '\0';
    }();
    return enabled;
}

inline std::vector<std::uint32_t> SimplifyStructuredSsboAddr(
    std::span<const std::uint32_t> spv, std::uint32_t* out_hits = nullptr) {
    if (!HasValidStream(spv)) {
        return {};
    }

    // NoSignedWrap/NoUnsignedWrap decorations are not modular arithmetic.
    // Reject the complete module if either is present (including decoration groups).
    for (std::size_t ix = 5; ix < spv.size();) {
        const auto wc = spv[ix] >> 16;
        const auto op = spv[ix] & 0xffffu;
        if ((op == 71u && wc >= 3 && (spv[ix+2] == 4469u || spv[ix+2] == 4470u)) ||
            (op == 72u && wc >= 4 && (spv[ix+3] == 4469u || spv[ix+3] == 4470u))) return {};
        ix += wc;
    }
    std::uint32_t u32_type = 0;
    std::unordered_map<std::uint32_t, std::uint32_t> u32_const_val;
    std::unordered_map<std::uint32_t, std::uint32_t> val_to_u32_const;

    struct Def {
        std::uint16_t op{};
        std::uint32_t type_id{};
        std::uint32_t a{};
        std::uint32_t b{};
    };
    std::unordered_map<std::uint32_t, Def> defs;

    for (std::size_t ix = 5; ix < spv.size();) {
        const std::uint32_t wc = spv[ix] >> 16;
        const std::uint16_t op = static_cast<std::uint16_t>(spv[ix] & 0xFFFFu);
        if (op == kOpTypeInt && wc == 4 && spv[ix + 2] == 32u && spv[ix + 3] == 0u && u32_type == 0) {
            u32_type = spv[ix + 1];
        } else if (op == kOpConstant && wc == 4 && u32_type != 0 && spv[ix + 1] == u32_type) {
            u32_const_val[spv[ix + 2]] = spv[ix + 3];
            val_to_u32_const.try_emplace(spv[ix + 3], spv[ix + 2]);
        } else if ((op == kOpIAdd || op == kOpIMul || op == kOpShiftRightArithmetic ||
                    op == kOpBitwiseAnd) &&
                   wc == 5 && spv[ix + 1] == u32_type) {
            defs[spv[ix + 2]] = Def{op, spv[ix + 1], spv[ix + 3], spv[ix + 4]};
        }
        ix += wc;
    }
    if (u32_type == 0) {
        return {};
    }

    const auto is_u32_const = [&](std::uint32_t id, std::uint32_t expected) -> bool {
        const auto it = u32_const_val.find(id);
        return it != u32_const_val.end() && it->second == expected;
    };
    const auto get_u32_const = [&](std::uint32_t id, std::uint32_t& val) -> bool {
        const auto it = u32_const_val.find(id);
        if (it == u32_const_val.end()) {
            return false;
        }
        val = it->second;
        return true;
    };

    struct Replacement {
        std::uint32_t x_id{};
        std::uint32_t byte_offset{};
    };
    std::unordered_map<std::uint32_t, Replacement> replacements;

    const auto match_sar4 = [&](std::uint32_t id, std::uint32_t& x_out) -> bool {
        const auto it = defs.find(id);
        if (it == defs.end() || it->second.op != kOpShiftRightArithmetic) {
            return false;
        }
        if (!is_u32_const(it->second.b, 4u)) {
            return false;
        }
        x_out = it->second.a;
        return true;
    };
    const auto match_and15 = [&](std::uint32_t id, std::uint32_t expected_x) -> bool {
        const auto it = defs.find(id);
        if (it == defs.end() || it->second.op != kOpBitwiseAnd) {
            return false;
        }
        return (it->second.a == expected_x && is_u32_const(it->second.b, 15u)) ||
               (it->second.b == expected_x && is_u32_const(it->second.a, 15u));
    };

    for (const auto& [res_id, d] : defs) {
        if (d.op != kOpIAdd) {
            continue;
        }
        const std::uint32_t pairs[2][2] = {{d.a, d.b}, {d.b, d.a}};
        for (const auto& p : pairs) {
            const auto it_mul = defs.find(p[0]);
            if (it_mul == defs.end() || it_mul->second.op != kOpIMul) {
                continue;
            }
            std::uint32_t mul_arg = 0;
            if (is_u32_const(it_mul->second.b, 16u)) {
                mul_arg = it_mul->second.a;
            } else if (is_u32_const(it_mul->second.a, 16u)) {
                mul_arg = it_mul->second.b;
            } else {
                continue;
            }

            std::uint32_t x_id = 0;
            std::uint32_t c1 = 0;
            bool ok_left = match_sar4(mul_arg, x_id);
            if (!ok_left) {
                const auto it_add1 = defs.find(mul_arg);
                if (it_add1 != defs.end() && it_add1->second.op == kOpIAdd) {
                    if (match_sar4(it_add1->second.a, x_id) && get_u32_const(it_add1->second.b, c1)) {
                        ok_left = true;
                    } else if (match_sar4(it_add1->second.b, x_id) && get_u32_const(it_add1->second.a, c1)) {
                        ok_left = true;
                    }
                }
            }
            if (!ok_left) {
                continue;
            }

            std::uint32_t c2 = 0;
            bool ok_right = match_and15(p[1], x_id);
            if (!ok_right) {
                const auto it_add2 = defs.find(p[1]);
                if (it_add2 != defs.end() && it_add2->second.op == kOpIAdd) {
                    if (match_and15(it_add2->second.a, x_id) && get_u32_const(it_add2->second.b, c2)) {
                        ok_right = true;
                    } else if (match_and15(it_add2->second.b, x_id) && get_u32_const(it_add2->second.a, c2)) {
                        ok_right = true;
                    }
                }
            }
            if (!ok_right) {
                continue;
            }

            const std::uint32_t byte_off = static_cast<std::uint32_t>(c1 * 16u + c2);
            replacements[res_id] = Replacement{x_id, byte_off};
            break;
        }
    }

    if (replacements.empty()) {
        return {};
    }

    std::uint32_t bound = spv[3];
    std::vector<std::pair<std::uint32_t, std::uint32_t>> new_consts;
    for (const auto& [rid, rep] : replacements) {
        if (rep.byte_offset != 0u && !val_to_u32_const.contains(rep.byte_offset)) {
            const std::uint32_t cid = bound++;
            val_to_u32_const[rep.byte_offset] = cid;
            new_consts.emplace_back(cid, rep.byte_offset);
        }
    }

    std::vector<std::uint32_t> out;
    out.reserve(spv.size() + new_consts.size() * 4);
    out.insert(out.end(), spv.begin(), spv.begin() + 5);
    out[3] = bound;

    bool inserted_consts = false;
    for (std::size_t ix = 5; ix < spv.size();) {
        const std::uint32_t wc = spv[ix] >> 16;
        const std::uint16_t op = static_cast<std::uint16_t>(spv[ix] & 0xFFFFu);
        if (op == kOpIAdd && wc == 5 && spv[ix + 1] == u32_type) {
            if (const auto it = replacements.find(spv[ix + 2]); it != replacements.end()) {
                if (it->second.byte_offset == 0u) {
                    out.push_back((4u << 16) | kOpCopyObject);
                    out.push_back(u32_type);
                    out.push_back(spv[ix + 2]);
                    out.push_back(it->second.x_id);
                } else {
                    out.push_back((5u << 16) | kOpIAdd);
                    out.push_back(u32_type);
                    out.push_back(spv[ix + 2]);
                    out.push_back(it->second.x_id);
                    out.push_back(val_to_u32_const.at(it->second.byte_offset));
                }
                ix += wc;
                continue;
            }
        }
        out.insert(out.end(), spv.begin() + static_cast<std::ptrdiff_t>(ix),
                   spv.begin() + static_cast<std::ptrdiff_t>(ix + wc));
        if (!inserted_consts && !new_consts.empty() && op == kOpTypeInt && wc == 4 &&
            spv[ix + 1] == u32_type) {
            for (const auto& [cid, cval] : new_consts) {
                out.push_back((4u << 16) | kOpConstant);
                out.push_back(u32_type);
                out.push_back(cid);
                out.push_back(cval);
            }
            inserted_consts = true;
        }
        ix += wc;
    }

    if (!new_consts.empty() && !inserted_consts) {
        return {};
    }
    if (out_hits) {
        *out_hits = static_cast<std::uint32_t>(replacements.size());
    }
    return out;
}

// ============================================================================
// Pass D2: Hoist unconditionally executed duplicate OpImageSampleImplicitLod
// ============================================================================
inline std::vector<std::uint32_t> HoistUnconditionalDuplicateSample(
    std::span<const std::uint32_t> spv, std::uint32_t* out_hoisted = nullptr) {
    if (!IsSingleFragmentModuleSafe(spv)) {
        return {};
    }

    struct Block {
        std::uint32_t label{};
        std::size_t start_inst{};
        std::size_t end_inst{};
    };

    std::vector<Inst> insts;
    std::unordered_map<std::uint32_t, std::size_t> def_inst;
    std::unordered_map<std::uint32_t, std::uint32_t> def_block;
    std::vector<Block> blocks;
    std::unordered_map<std::uint32_t, std::size_t> label_to_block;
    std::unordered_set<std::uint32_t> has_nocontract;

    bool in_func = false;
    std::uint32_t cur_label = 0;
    for (std::size_t ix = 5; ix < spv.size();) {
        const std::uint16_t wc = static_cast<std::uint16_t>(spv[ix] >> 16);
        const std::uint16_t op = static_cast<std::uint16_t>(spv[ix] & 0xFFFFu);
        Inst ins{};
        ins.offset = ix;
        ins.op = op;
        ins.wc = wc;
        ins.words.assign(spv.begin() + static_cast<std::ptrdiff_t>(ix),
                         spv.begin() + static_cast<std::ptrdiff_t>(ix + wc));
        if (op == kOpDecorate && wc == 3 && spv[ix + 2] == kDecNoContraction) {
            has_nocontract.insert(spv[ix + 1]);
        }
        if (op == kOpFunction) {
            in_func = true;
        } else if (op == kOpFunctionEnd) {
            if (!blocks.empty()) {
                blocks.back().end_inst = insts.size();
            }
            in_func = false;
        } else if (in_func && op == kOpLabel && wc == 2) {
            if (!blocks.empty()) {
                blocks.back().end_inst = insts.size();
            }
            cur_label = spv[ix + 1];
            label_to_block[cur_label] = blocks.size();
            blocks.push_back(Block{cur_label, insts.size(), insts.size()});
        }
        if (IsPureValueOp(op) || op == kOpLoad || op == kOpSampledImage ||
            op == kOpImageSampleImplicitLod || op == kOpPhi || op == kOpAccessChain) {
            if (wc >= 3) {
                ins.type_id = spv[ix + 1];
                ins.res_id = spv[ix + 2];
                def_inst[ins.res_id] = insts.size();
                if (in_func) {
                    def_block[ins.res_id] = cur_label;
                }
            }
        }
        insts.push_back(std::move(ins));
        ix += wc;
    }

    if (blocks.size() < 4) {
        return {};
    }

    const Block& b0 = blocks[0];
    if (b0.end_inst - b0.start_inst < 3) {
        return {};
    }
    const Inst& b0_br = insts[b0.end_inst - 1];
    const Inst& b0_sm = insts[b0.end_inst - 2];
    if (b0_br.op != kOpBranchConditional || b0_br.wc != 4 ||
        b0_sm.op != kOpSelectionMerge || b0_sm.wc != 3) {
        return {};
    }
    const std::uint32_t cond = b0_br.words[1];
    const std::uint32_t b_then_lbl = b0_br.words[2];
    const std::uint32_t m_lbl = b0_br.words[3];
    if (b0_sm.words[1] != m_lbl || !label_to_block.contains(b_then_lbl) ||
        !label_to_block.contains(m_lbl)) {
        return {};
    }

    const Block& b_then = blocks[label_to_block[b_then_lbl]];
    const Block& b_m = blocks[label_to_block[m_lbl]];
    if (b_then.end_inst <= b_then.start_inst + 1 ||
        insts[b_then.end_inst - 1].op != kOpBranch ||
        insts[b_then.end_inst - 1].words[1] != m_lbl) {
        return {};
    }
    if (b_m.end_inst <= b_m.start_inst + 2 ||
        insts[b_m.end_inst - 1].op != kOpBranchConditional ||
        insts[b_m.end_inst - 1].wc != 4) {
        return {};
    }
    const std::uint32_t cond2 = insts[b_m.end_inst - 1].words[1];
    const std::uint32_t b_body_lbl = insts[b_m.end_inst - 1].words[2];
    if (!label_to_block.contains(b_body_lbl)) {
        return {};
    }
    const auto it_c2 = def_inst.find(cond2);
    if (it_c2 == def_inst.end() || insts[it_c2->second].op != kOpLogicalOr) {
        return {};
    }
    const auto is_not_cond = [&](std::uint32_t id) -> bool {
        const auto it = def_inst.find(id);
        return it != def_inst.end() && insts[it->second].op == kOpLogicalNot &&
               insts[it->second].words[3] == cond;
    };
    if (!is_not_cond(insts[it_c2->second].words[3]) &&
        !is_not_cond(insts[it_c2->second].words[4])) {
        return {};
    }

    auto collect_pure_slice = [&](std::uint32_t root, std::uint32_t blk,
                                  std::vector<std::size_t>& order,
                                  std::unordered_set<std::uint32_t>& visited) -> bool {
        auto dfs = [&](auto&& self, std::uint32_t id) -> bool {
            if (!def_block.contains(id) || def_block[id] == b0.label) {
                return true;
            }
            if (def_block[id] != blk) {
                return false;
            }
            if (!visited.insert(id).second) {
                return true;
            }
            const auto it = def_inst.find(id);
            if (it == def_inst.end()) {
                return false;
            }
            const Inst& ins = insts[it->second];
            if (!IsPureValueOp(ins.op)) {
                return false;
            }
            for (std::size_t k = 3; k < ins.words.size(); ++k) {
                if (!self(self, ins.words[k])) {
                    return false;
                }
            }
            order.push_back(it->second);
            return true;
        };
        return dfs(dfs, root);
    };

    auto trees_equal = [&](auto&& self, std::uint32_t a, std::uint32_t b,
                           std::uint32_t blk_a, std::uint32_t blk_b) -> bool {
        const bool a_ext = !def_block.contains(a) || def_block[a] == b0.label;
        const bool b_ext = !def_block.contains(b) || def_block[b] == b0.label;
        if (a_ext || b_ext) {
            return a == b;
        }
        if (def_block[a] != blk_a || def_block[b] != blk_b) {
            return false;
        }
        const Inst& ia = insts[def_inst.at(a)];
        const Inst& ib = insts[def_inst.at(b)];
        if (ia.op != ib.op || ia.wc != ib.wc || ia.type_id != ib.type_id ||
            has_nocontract.contains(a) != has_nocontract.contains(b)) {
            return false;
        }
        for (std::size_t k = 3; k < ia.words.size(); ++k) {
            if (!self(self, ia.words[k], ib.words[k], blk_a, blk_b)) {
                return false;
            }
        }
        return true;
    };

    struct SampleMatch {
        std::size_t img_load_idx{};
        std::size_t samp_load_idx{};
        std::size_t sampled_img_idx{};
        std::size_t sample_idx{};
        std::uint32_t img_var{};
        std::uint32_t samp_var{};
        std::uint32_t coord_id{};
    };

    auto find_sample = [&](const Block& blk) -> std::vector<SampleMatch> {
        std::vector<SampleMatch> res;
        for (std::size_t i = blk.start_inst + 1; i < blk.end_inst; ++i) {
            const Inst& s = insts[i];
            if (s.op != kOpImageSampleImplicitLod || s.wc < 5) {
                continue;
            }
            if (s.wc == 6 && s.words[5] != 0u) {
                continue;
            }
            const auto it_si = def_inst.find(s.words[3]);
            if (it_si == def_inst.end() || insts[it_si->second].op != kOpSampledImage ||
                def_block[s.words[3]] != blk.label) {
                continue;
            }
            const Inst& si = insts[it_si->second];
            const auto it_il = def_inst.find(si.words[3]);
            const auto it_sl = def_inst.find(si.words[4]);
            if (it_il == def_inst.end() || it_sl == def_inst.end()) {
                continue;
            }
            const Inst& il = insts[it_il->second];
            const Inst& sl = insts[it_sl->second];
            if (il.op != kOpLoad || sl.op != kOpLoad ||
                def_block[il.res_id] != blk.label || def_block[sl.res_id] != blk.label) {
                continue;
            }
            res.push_back(SampleMatch{
                it_il->second, it_sl->second, it_si->second, i,
                il.words[3], sl.words[3], s.words[4]
            });
        }
        return res;
    };

    const Block& b_body = blocks[label_to_block[b_body_lbl]];
    const auto s_then = find_sample(b_then);
    const auto s_body = find_sample(b_body);

    std::vector<std::size_t> hoist_insts;
    std::unordered_set<std::size_t> hoisted_set;
    std::unordered_map<std::size_t, std::uint32_t> replace_body_sample;

    for (const auto& st : s_then) {
        std::vector<std::size_t> uv_slice;
        std::unordered_set<std::uint32_t> vis;
        if (!collect_pure_slice(st.coord_id, b_then.label, uv_slice, vis)) {
            continue;
        }
        for (const auto& sb : s_body) {
            if (replace_body_sample.contains(sb.sample_idx)) {
                continue;
            }
            if (st.img_var != sb.img_var || st.samp_var != sb.samp_var) {
                continue;
            }
            if (insts[st.sample_idx].type_id != insts[sb.sample_idx].type_id) {
                continue;
            }
            if (!trees_equal(trees_equal, st.coord_id, sb.coord_id, b_then.label, b_body.label)) {
                continue;
            }
            for (std::size_t idx : uv_slice) {
                if (hoisted_set.insert(idx).second) {
                    hoist_insts.push_back(idx);
                }
            }
            for (std::size_t idx : {st.img_load_idx, st.samp_load_idx, st.sampled_img_idx, st.sample_idx}) {
                if (hoisted_set.insert(idx).second) {
                    hoist_insts.push_back(idx);
                }
            }
            replace_body_sample[sb.sample_idx] = insts[st.sample_idx].res_id;
            break;
        }
    }

    if (replace_body_sample.empty()) {
        return {};
    }

    std::sort(hoist_insts.begin(), hoist_insts.end());
    const std::size_t insert_before = b0.end_inst - 2;

    std::vector<std::uint32_t> out;
    out.reserve(spv.size());
    out.insert(out.end(), spv.begin(), spv.begin() + 5);

    for (std::size_t i = 0; i < insts.size(); ++i) {
        if (i == insert_before) {
            for (std::size_t hi : hoist_insts) {
                out.insert(out.end(), insts[hi].words.begin(), insts[hi].words.end());
            }
        }
        if (hoisted_set.contains(i)) {
            continue;
        }
        if (const auto it = replace_body_sample.find(i); it != replace_body_sample.end()) {
            out.push_back((4u << 16) | kOpCopyObject);
            out.push_back(insts[i].type_id);
            out.push_back(insts[i].res_id);
            out.push_back(it->second);
            continue;
        }
        out.insert(out.end(), insts[i].words.begin(), insts[i].words.end());
    }

    if (out_hoisted) {
        *out_hoisted = static_cast<std::uint32_t>(replace_body_sample.size());
    }
    return out;
}

// ============================================================================
// Pass D3: Eliminate duplicate same-condition pure OpPhi diamonds
// ============================================================================
inline std::vector<std::uint32_t> EliminateDuplicateSameCondPhiDiamond(
    std::span<const std::uint32_t> spv, std::uint32_t* out_deduped = nullptr) {
    if (!IsSingleFragmentModuleSafe(spv)) {
        return {};
    }

    struct Block {
        std::uint32_t label{};
        std::size_t start_inst{};
        std::size_t end_inst{};
        std::vector<std::size_t> preds;
        std::vector<std::size_t> succs;
    };

    std::vector<Inst> insts;
    std::unordered_map<std::uint32_t, std::size_t> def_inst;
    std::unordered_map<std::uint32_t, std::size_t> def_block_idx;
    std::unordered_set<std::uint32_t> has_nocontract;
    std::vector<Block> blocks;
    std::unordered_map<std::uint32_t, std::size_t> label_to_block;

    bool in_func = false;
    for (std::size_t ix = 5; ix < spv.size();) {
        const std::uint16_t wc = static_cast<std::uint16_t>(spv[ix] >> 16);
        const std::uint16_t op = static_cast<std::uint16_t>(spv[ix] & 0xFFFFu);
        Inst ins{};
        ins.offset = ix;
        ins.op = op;
        ins.wc = wc;
        ins.words.assign(spv.begin() + static_cast<std::ptrdiff_t>(ix),
                         spv.begin() + static_cast<std::ptrdiff_t>(ix + wc));
        if (op == kOpDecorate && wc == 3 && spv[ix + 2] == kDecNoContraction) {
            has_nocontract.insert(spv[ix + 1]);
        }
        if (op == kOpFunction) {
            in_func = true;
        } else if (op == kOpFunctionEnd) {
            if (!blocks.empty()) blocks.back().end_inst = insts.size();
            in_func = false;
        } else if (in_func && op == kOpLabel && wc == 2) {
            if (!blocks.empty()) blocks.back().end_inst = insts.size();
            label_to_block[spv[ix + 1]] = blocks.size();
            blocks.push_back(Block{spv[ix + 1], insts.size(), insts.size(), {}, {}});
        }
        if (IsPureValueOp(op) || op == kOpPhi) {
            if (wc >= 3) {
                ins.type_id = spv[ix + 1];
                ins.res_id = spv[ix + 2];
                def_inst[ins.res_id] = insts.size();
                if (in_func && !blocks.empty()) {
                    def_block_idx[ins.res_id] = blocks.size() - 1;
                }
            }
        }
        insts.push_back(std::move(ins));
        ix += wc;
    }

    const std::size_t nb = blocks.size();
    if (nb < 4) {
        return {};
    }

    for (std::size_t b = 0; b < nb; ++b) {
        if (blocks[b].end_inst <= blocks[b].start_inst) continue;
        const Inst& term = insts[blocks[b].end_inst - 1];
        auto add_edge = [&](std::uint32_t lbl) {
            if (const auto it = label_to_block.find(lbl); it != label_to_block.end()) {
                blocks[b].succs.push_back(it->second);
                blocks[it->second].preds.push_back(b);
            }
        };
        if (term.op == kOpBranch && term.wc == 2) {
            add_edge(term.words[1]);
        } else if (term.op == kOpBranchConditional && term.wc >= 4) {
            add_edge(term.words[2]);
            add_edge(term.words[3]);
        } else if (term.op == kOpSwitch && term.wc >= 3) {
            add_edge(term.words[2]);
            for (std::size_t k = 4; k < term.wc; k += 2) {
                add_edge(term.words[k]);
            }
        }
    }

    const std::size_t words_per_dom = (nb + 63) / 64;
    std::vector<std::uint64_t> dom(nb * words_per_dom, ~0ULL);
    auto clear_row = [&](std::size_t b) {
        for (std::size_t w = 0; w < words_per_dom; ++w) dom[b * words_per_dom + w] = 0ULL;
    };
    auto set_bit = [&](std::size_t b, std::size_t bit) {
        dom[b * words_per_dom + (bit / 64)] |= (1ULL << (bit % 64));
    };
    auto has_bit = [&](std::size_t b, std::size_t bit) -> bool {
        return (dom[b * words_per_dom + (bit / 64)] & (1ULL << (bit % 64))) != 0ULL;
    };
    clear_row(0);
    set_bit(0, 0);
    bool changed_dom = true;
    while (changed_dom) {
        changed_dom = false;
        for (std::size_t b = 1; b < nb; ++b) {
            if (blocks[b].preds.empty()) continue;
            for (std::size_t w = 0; w < words_per_dom; ++w) {
                std::uint64_t acc = ~0ULL;
                for (std::size_t p : blocks[b].preds) {
                    acc &= dom[p * words_per_dom + w];
                }
                if (w == b / 64) {
                    acc |= (1ULL << (b % 64));
                }
                if (acc != dom[b * words_per_dom + w]) {
                    dom[b * words_per_dom + w] = acc;
                    changed_dom = true;
                }
            }
        }
    }

    struct Diamond {
        std::size_t header_b{};
        std::size_t then_b{};
        std::size_t merge_b{};
        std::uint32_t cond{};
        std::uint32_t then_val{};
        std::uint32_t else_val{};
        std::size_t phi_inst{};
        std::uint32_t phi_res{};
        std::uint32_t phi_type{};
    };

    std::vector<Diamond> diamonds;
    for (std::size_t h = 0; h < nb; ++h) {
        if (blocks[h].end_inst - blocks[h].start_inst < 3) continue;
        const Inst& br = insts[blocks[h].end_inst - 1];
        const Inst& sm = insts[blocks[h].end_inst - 2];
        if (br.op != kOpBranchConditional || br.wc != 4 || sm.op != kOpSelectionMerge || sm.wc != 3) {
            continue;
        }
        const std::uint32_t cond = br.words[1];
        const std::uint32_t t_lbl = br.words[2];
        const std::uint32_t m_lbl = br.words[3];
        if (sm.words[1] != m_lbl || t_lbl == m_lbl) continue;
        if (!label_to_block.contains(t_lbl) || !label_to_block.contains(m_lbl)) continue;
        const std::size_t tb = label_to_block[t_lbl];
        const std::size_t mb = label_to_block[m_lbl];
        if (blocks[tb].preds.size() != 1 || blocks[tb].preds[0] != h) continue;
        if (blocks[tb].end_inst <= blocks[tb].start_inst + 1) continue;
        const Inst& t_term = insts[blocks[tb].end_inst - 1];
        if (t_term.op != kOpBranch || t_term.words[1] != m_lbl) continue;
        bool all_pure = true;
        for (std::size_t i = blocks[tb].start_inst + 1; i + 1 < blocks[tb].end_inst; ++i) {
            if (!IsPureValueOp(insts[i].op)) {
                all_pure = false;
                break;
            }
        }
        if (!all_pure) continue;
        if (blocks[mb].preds.size() != 2 || blocks[mb].end_inst <= blocks[mb].start_inst + 1) continue;
        const Inst& phi = insts[blocks[mb].start_inst + 1];
        if (phi.op != kOpPhi || phi.wc != 7) continue;
        if (blocks[mb].start_inst + 2 < blocks[mb].end_inst &&
            insts[blocks[mb].start_inst + 2].op == kOpPhi) {
            continue;
        }
        std::uint32_t t_val = 0, e_val = 0;
        if (phi.words[4] == t_lbl && phi.words[6] == blocks[h].label) {
            t_val = phi.words[3];
            e_val = phi.words[5];
        } else if (phi.words[6] == t_lbl && phi.words[4] == blocks[h].label) {
            t_val = phi.words[5];
            e_val = phi.words[3];
        } else {
            continue;
        }
        diamonds.push_back(Diamond{h, tb, mb, cond, t_val, e_val,
                                   blocks[mb].start_inst + 1, phi.res_id, phi.type_id});
    }

    auto pure_trees_equal = [&](auto&& self, std::uint32_t a, std::uint32_t b,
                                std::size_t tb1, std::size_t tb2) -> bool {
        const bool a_local = def_block_idx.contains(a) && def_block_idx[a] == tb1;
        const bool b_local = def_block_idx.contains(b) && def_block_idx[b] == tb2;
        if (!a_local && !b_local) {
            return a == b;
        }
        if (a_local != b_local) {
            return false;
        }
        const Inst& ia = insts[def_inst.at(a)];
        const Inst& ib = insts[def_inst.at(b)];
        if (ia.op != ib.op || ia.wc != ib.wc || ia.type_id != ib.type_id ||
            has_nocontract.contains(a) != has_nocontract.contains(b)) {
            return false;
        }
        for (std::size_t k = 3; k < ia.words.size(); ++k) {
            if (!self(self, ia.words[k], ib.words[k], tb1, tb2)) {
                return false;
            }
        }
        return true;
    };

    std::unordered_map<std::size_t, std::uint32_t> replace_phi;
    std::unordered_set<std::size_t> remove_insts;
    std::unordered_map<std::size_t, std::uint32_t> rewrite_br_to_uncond;

    for (std::size_t j = 0; j < diamonds.size(); ++j) {
        const auto& d2 = diamonds[j];
        for (std::size_t i = 0; i < j; ++i) {
            const auto& d1 = diamonds[i];
            if (d1.cond != d2.cond || d1.else_val != d2.else_val || d1.phi_type != d2.phi_type) {
                continue;
            }
            if (!has_bit(d2.header_b, d1.merge_b)) {
                continue;
            }
            if (!pure_trees_equal(pure_trees_equal, d1.then_val, d2.then_val, d1.then_b, d2.then_b)) {
                continue;
            }
            std::unordered_set<std::uint32_t> t2_defs;
            for (std::size_t k = blocks[d2.then_b].start_inst; k < blocks[d2.then_b].end_inst; ++k) {
                if (insts[k].res_id != 0) t2_defs.insert(insts[k].res_id);
            }
            bool escaped = false;
            for (std::size_t k = 0; k < insts.size(); ++k) {
                if (k >= blocks[d2.then_b].start_inst && k < blocks[d2.then_b].end_inst) continue;
                if (k == d2.phi_inst) continue;
                if (insts[k].op == kOpDecorate || insts[k].op == kOpName) continue;
                for (std::size_t w = 1; w < insts[k].words.size(); ++w) {
                    if (t2_defs.contains(insts[k].words[w])) {
                        escaped = true;
                        break;
                    }
                }
                if (escaped) break;
            }
            if (escaped) continue;

            remove_insts.insert(blocks[d2.header_b].end_inst - 2);
            rewrite_br_to_uncond[blocks[d2.header_b].end_inst - 1] = blocks[d2.merge_b].label;
            for (std::size_t k = blocks[d2.then_b].start_inst; k < blocks[d2.then_b].end_inst; ++k) {
                remove_insts.insert(k);
            }
            for (std::size_t k = 0; k < insts.size(); ++k) {
                if ((insts[k].op == kOpDecorate || insts[k].op == kOpName) &&
                    insts[k].words.size() >= 2 && t2_defs.contains(insts[k].words[1])) {
                    remove_insts.insert(k);
                }
            }
            replace_phi[d2.phi_inst] = d1.phi_res;
            break;
        }
    }

    if (replace_phi.empty()) {
        return {};
    }

    std::vector<std::uint32_t> out;
    out.reserve(spv.size());
    out.insert(out.end(), spv.begin(), spv.begin() + 5);
    for (std::size_t k = 0; k < insts.size(); ++k) {
        if (remove_insts.contains(k)) {
            continue;
        }
        if (const auto it = rewrite_br_to_uncond.find(k); it != rewrite_br_to_uncond.end()) {
            out.push_back((2u << 16) | kOpBranch);
            out.push_back(it->second);
            continue;
        }
        if (const auto it = replace_phi.find(k); it != replace_phi.end()) {
            out.push_back((4u << 16) | kOpCopyObject);
            out.push_back(insts[k].type_id);
            out.push_back(insts[k].res_id);
            out.push_back(it->second);
            continue;
        }
        out.insert(out.end(), insts[k].words.begin(), insts[k].words.end());
    }

    if (out_deduped) {
        *out_deduped = static_cast<std::uint32_t>(replace_phi.size());
    }
    return out;
}

inline std::vector<std::uint32_t> OptimizeExactFragment(
    std::span<const std::uint32_t> spv, bool ssbo_addr, bool hoist_dup_tex,
    bool dedup_phi_diamond, PassReport* report = nullptr) {
    PassReport local{};
    std::vector<std::uint32_t> cur;
    auto current_span = [&]() -> std::span<const std::uint32_t> {
        return cur.empty() ? spv : std::span<const std::uint32_t>{cur};
    };
    if (ssbo_addr) {
        if (auto next = SimplifyStructuredSsboAddr(current_span(), &local.ssbo_addr_simplified);
            !next.empty()) {
            cur = std::move(next);
        }
    }
    if (hoist_dup_tex) {
        if (auto next = HoistUnconditionalDuplicateSample(current_span(), &local.dup_samples_hoisted);
            !next.empty()) {
            cur = std::move(next);
        }
    }
    if (dedup_phi_diamond) {
        if (auto next = EliminateDuplicateSameCondPhiDiamond(current_span(), &local.phi_diamonds_deduped);
            !next.empty()) {
            cur = std::move(next);
        }
    }
    if (report) {
        *report = local;
    }
    return cur;
}

} // namespace Shader::EldenSpirv151
