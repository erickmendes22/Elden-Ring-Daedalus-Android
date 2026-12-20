// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <cstdint>

namespace EldenCpu {
// Internal scene resolution can differ from the swapchain (including FG).
// Only the recognized native MRT path is independent of display metadata.
constexpr bool NativeScope(unsigned w, unsigned h, unsigned colors, bool geometry,
                           int display_w, int display_h) {
    return colors && w && h && w<=65535 && h<=65535 &&
           ((colors>=3 && geometry) ||
            (display_w>0 && display_h>0 && w==unsigned(display_w) && h==unsigned(display_h)));
}
// Only for a complete, still unpublished LOAD pass. All of its scissors
// contribute. No clear, resolve, feedback, proxy, or layer remapping.
struct PassBounds {
    using U = std::uint32_t;
    U x0=~0u, y0=~0u, x1{}, y1{};
    bool stencil{}, sealed{}, partial{}, depth_writes{};
    // Accumulate across all draws of one unpublished LOAD-only rendering scope.
    template<class State, class Op>
    void ObserveWrites(const State& state, Op keep) {
        depth_writes |= state.depth_test_enabled && state.depth_write_enabled;
        const auto modifies = [keep](const auto& ops) {
            return ops.fail_op != keep || ops.pass_op != keep || ops.depth_fail_op != keep;
        };
        stencil |= state.stencil_test_enabled &&
                   (modifies(state.stencil_front_ops) || modifies(state.stencil_back_ops));
    }
    std::uint8_t written{};
    template<class Masks> void Track(const Masks& masks, U n) {
        if(n>8 || n>masks.size()){written=255;return;}
        for(U i=0;i<n;++i)if(bool(masks[i]))written|=1u<<i;
    }
    bool Keep(U i) const {
        return !sealed || i>=8 || (written & (1u<<i));
    }
    bool Include(int x, int y, U w, U h, U width, U height, bool test) {
        if (x < 0 || y < 0 || !w || !h || U(x) >= width || U(y) >= height ||
            w > width-U(x) || h > height-U(y)) return false;
        x0 = std::min(x0,U(x)); y0 = std::min(y0,U(y));
        x1 = std::max(x1,U(x)+w); y1 = std::max(y1,U(y)+h);
        stencil |= test;
        return true;
    }
    void Seal(U width, U height) {
        if (x1<=x0 || y1<=y0 || x1>width || y1>height ||
            width>65535 || height>65535) return;
        x0 &= ~31u; y0 &= ~31u;
        x1 = std::min(width,(x1+31u)&~31u);
        y1 = std::min(height,(y1+31u)&~31u);
        partial = std::uint64_t(x1-x0)*(y1-y0)*4 <= std::uint64_t(width)*height*3;
        sealed = true;
    }
};
}
