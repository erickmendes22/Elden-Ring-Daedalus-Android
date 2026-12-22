// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <cstdlib>

namespace Vulkan::EldenWater151 {
constexpr std::uint64_t Hash = 0x0709c795u;
inline bool Enabled() {
    static const bool on = [] {
        const auto* v = std::getenv("BB_ER150_VRS_WATER");
        return v && v[0] == '1' && v[1] == 0;
    }();
    return on;
}
struct State {
    bool enabled{}, allowed{}, hdr0{}, hdr1{}, bound0{}, bound1{};
    bool single0{}, single1{}, single_raster{}, single_depth{}, depth_stencil{};
    bool copy_logic{}, no_other_exports{};
};
constexpr bool Eligible(std::uint64_t hash, const State& s) {
    return hash == Hash && s.enabled && s.allowed && s.hdr0 && s.hdr1 &&
           s.bound0 && s.bound1 && s.single0 && s.single1 && s.single_raster &&
           s.single_depth && s.depth_stencil && s.copy_logic && s.no_other_exports;
}
constexpr bool MatchExports(std::uint32_t mask) { return mask == 3; }
} // namespace Vulkan::EldenWater151
