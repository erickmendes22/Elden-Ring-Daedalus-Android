// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <iterator>
#include "shader_recompiler/elden_center_sample.h"
namespace Vulkan::EldenTS {
using U = std::uint32_t;
// Shader pairs from the CUSA18723 pipeline cache. Check once during
// pipeline creation, never scan the table on DrawRec. Match the GCN
// blend factors and the actual number/format of the render targets.
struct Rule {
    U fs, vs;
    std::uint8_t colors, format, src, dst;
};
inline constexpr Rule Rules[] = {
    {0x0bb112c6, 0x62b2db1f, 1, 10, 4, 5},
    {0x0bb112c6, 0xccb1cc61, 1, 10, 4, 5},
    {0x34d3bee3, 0x140fb8c8, 1, 10, 4, 5},
    {0x34d3bee3, 0x44932925, 1, 10, 4, 5},
    {0x4a5e0253, 0xb4d331ab, 1, 6, 4, 5},
    {0x4e76b84d, 0x370b1663, 0, 0, 0, 0},
    {0x4e76b84d, 0x4247e8f7, 0, 0, 0, 0},
    {0x4e76b84d, 0x42ce6b82, 0, 0, 0, 0},
    {0x4e76b84d, 0x7bf6770f, 0, 0, 0, 0},
    {0x4e76b84d, 0x84052eca, 0, 0, 0, 0},
    {0x4e76b84d, 0x9bf50ec3, 0, 0, 0, 0},
    {0x4e76b84d, 0xd3353308, 0, 0, 0, 0},
    {0x59cb600a, 0xf45a5a66, 1, 6, 1, 5},
    {0x6a992041, 0xec6fac96, 1, 6, 4, 5},
    {0x8822fc3b, 0x41dd2f90, 0, 0, 0, 0},
    {0x9a0df420, 0xa1bf7f9c, 1, 10, 1, 5},
    {0x9b4c8ae2, 0xdc8cd6bd, 0, 0, 0, 0},
    {0xab29805c, 0xa1bf7f9c, 1, 10, 1, 5},
    {0xd3ef7f85, 0x8fb7fb81, 1, 10, 4, 5},
    {0xd3ef7f85, 0xb48b49fb, 1, 10, 4, 5},
    {0xf839c1c7, 0x19dd58ea, 1, 10, 4, 5},
    {0xf839c1c7, 0x9a268cc4, 1, 10, 4, 5},
    {0xfa1e3535, 0xa1bf7f9c, 1, 10, 1, 5},
};
constexpr auto First(U fs) {
    return std::lower_bound(std::begin(Rules), std::end(Rules), fs,
                            [](Rule r, U id) { return r.fs < id; });
}
constexpr bool Target(U fs, unsigned mask) {
    if (!mask) return false;
    const auto it = First(fs);
    return it != std::end(Rules) && it->fs == fs && (mask & (it->colors ? 1u : 2u));
}
// No additive particles or MRT. Depth-only atlas draws have a separate allowlist.
constexpr bool Alpha(U colors, U src, U dst) {
    return colors == 1 && (src == 1 || src == 4) && dst == 5;
}
constexpr bool EligibleCode(std::span<const U> code) {
    if (code.size() <= 5 || code[0] != 0x07230203) return false;
    for (size_t i = 5; i < code.size();) {
        const U n = code[i] >> 16, op = code[i] & 65535;
        if (!n || n > code.size() - i || op == 252 || op == 5380 || op == 4416 ||
            op == 99 || (op >= 207 && op <= 215)) return false;
        i += n;
    }
    return true;
}
constexpr bool Match(U fs, U vs, U colors, U format, U src, U dst) {
    for (auto it=First(fs); it!=std::end(Rules) && it->fs==fs; ++it)
        if (it->vs==vs && it->colors==colors && (!colors ||
            (format==it->format && src==it->src && dst==it->dst))) return true;
    return false;
}
// Only for the single-sample guest ABI. Replace reads of the sole sample
// index by zero. Keep branch predicates, texture accesses and demotes.
inline std::vector<U> Lower(std::span<const U> src) {
    if (src.size()<5 || src[0]!=spv::MagicNumber) return {};
    U id=0, type=0, zero=0;
    for (size_t i=5;i<src.size();) {
        U n=src[i]>>16, op=src[i]&65535;
        if (!n || n>src.size()-i) return {};
        if (op==71 && n==4 && src[i+2]==11 && src[i+3]==18) id=src[i+1];
        if (op==21 && n==4 && src[i+2]==32 && !src[i+3]) type=src[i+1];
        if (op==43 && n==4 && type && src[i+1]==type && !src[i+3]) zero=src[i+2];
        i+=n;
    }
    if (!id) return Shader::EldenGraphics::CenterSampleInterpolation(src, true);
    if (!zero) return {};
    std::vector<U> tmp(src.begin(),src.begin()+5);
    tmp.reserve(src.size());
    for(size_t i=5;i<src.size();) {
        U n=src[i]>>16, op=src[i]&65535;
        auto w=src.subspan(i,n);
        i+=n;
        if ((op==71 || op==5) && n>=2 && w[1]==id) continue;
        if (op==59 && n==4 && w[2]==id && w[3]==1) continue;
        if (op==15 && n>=6 && w[1]==4 && w[3]==0x6e69616d && !w[4]) {
            auto first=tmp.size();
            tmp.insert(tmp.end(),w.begin(),w.begin()+5);
            for (auto v:w.subspan(5)) if (v!=id) tmp.push_back(v);
            tmp[first]=U(tmp.size()-first)<<16|15;
        } else if (op==61 && n==4 && w[3]==id && w[1]==type) {
            tmp.insert(tmp.end(),{(4u<<16)|83u,type,w[2],zero});
        } else {
            tmp.insert(tmp.end(),w.begin(),w.end());
        }
    }
    return Shader::EldenGraphics::CenterSampleInterpolation(tmp, true);
}
}
