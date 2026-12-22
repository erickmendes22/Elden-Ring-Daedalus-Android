// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <cstdint>

namespace EldenDma148 {
// Enumerate live resident blocks, splitting at the *current* arena boundary,
// not the bounds of any old arena which might have been replaced.
template<class Ranges, class Lookup, class Emit>
bool Rebuild(const Ranges& ranges, unsigned shift, Lookup lookup, Emit emit) {
    for (const auto& range : ranges) {
        for (std::uint64_t block = range.start; block < range.end;) {
            const auto* arena = lookup(block);
            if (!arena || arena->cpu_addr > (block << shift)) return false;
            const auto limit = (arena->cpu_addr + arena->size_bytes) >> shift;
            const auto end = std::min<std::uint64_t>(range.end, limit);
            if (end <= block) return false;
            emit(arena, block, end);
            block = end;
        }
    }
    return true;
}
}
