// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <cstddef>
#include <span>
#include <vector>
namespace Vulkan::NativeScene {
using Word = std::uint32_t;
constexpr bool Target(Word ps) {
    return ps == 0xb572822eu || ps == 0x9c0e8998u || ps == 0x455f6cb8u;
}
// Only for original recompiler modules. Require a uint32 member with the expected
// push ABI, an ordinary scalar load and an existing same-type zero constant.
inline std::vector<Word> Fold(std::span<const Word> code) {
    if (code.size() < 5 || code[0] != 0x07230203 || !code[3] || code[3] > 65536) return {};
    Word type{}, zero{}, index{}, block{}, ptr{}, pc{};
    std::vector<Word> paths;
    std::vector<Word> out;
    for (std::size_t i=5; i<code.size();) {
        const Word count=code[i]>>16, op=code[i]&65535;
        if (!count || count>code.size()-i) return {};
        const auto w=code.subspan(i,count);
        if (op==72 && count==5 && w[2]==12 && w[3]==35 && w[4]==124) block=w[1];
        if (op==21 && count==4 && w[2]==32 && !w[3]) type=w[1];
        if (op==32 && count==4 && w[2]==9 && block && w[3]==block) ptr=w[1];
        if (op==59 && count==4 && w[3]==9 && ptr && w[1]==ptr) pc=w[2];
        if (op==43 && count==4 && type && w[1]==type) {
            if (!w[3]) zero=w[2];
            if (w[3]==12) index=w[2];
        }
        if (op==65 && count==5 && pc && index && w[3]==pc && w[4]==index)
            paths.push_back(w[2]);
        if (op==61 && count==4 && zero && w[1]==type) {
            for (const auto path:paths) if (w[3]==path) {
                if (out.empty()) out.assign(code.begin(),code.end());
                out[i]=(4u<<16)|83u; // OpCopyObject, preserving result type and ID
                out[i+3]=zero;
                break;
            }
        }
        i+=count;
    }
    return out;
}
} // namespace Vulkan::NativeScene
