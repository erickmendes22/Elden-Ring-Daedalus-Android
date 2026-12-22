// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
namespace EldenTail124 {
struct Window {
    std::uint64_t next = ~std::uint64_t{0};
    unsigned probes = 0;
    unsigned next_geometry = 288;
    unsigned prefix_packets = 0, prefix_next = 160;
    unsigned second_geometry = 0, second_next = 192;
    bool second_pending = false;
    bool Second(bool geometry, bool draining, std::uint64_t left, bool closed) {
        if (!second_pending) return false;
        if (geometry) ++second_geometry;
        if (second_geometry < second_next || second_geometry > 608 || !closed ||
            (draining && left < 256)) return false;
        second_next = second_geometry + 64;
        return true;
    }
    bool Prefix(bool before_geometry, bool draining, std::uint64_t left, bool closed) {
        if (!before_geometry) return false;
        ++prefix_packets;
        if (prefix_packets < prefix_next || prefix_packets > 320 || !closed ||
            (draining && left < 256)) return false;
        prefix_next = prefix_packets + 64;
        return true;
    }
    bool Open(unsigned geometry, std::uint64_t left, bool draining, bool safe) {
        if (!safe || geometry < next_geometry || geometry > 608 ||
            (draining && left < 256))
            return false;
        next_geometry = geometry + 32;
        return true;
    }
    bool Probe(std::uint64_t left, unsigned geometry, bool safe) {
        if (!safe || geometry < 128 || left < 256 || left > next || probes >= 4)
            return false;
        next = left - 64;
        ++probes;
        return true;
    }
};
}
