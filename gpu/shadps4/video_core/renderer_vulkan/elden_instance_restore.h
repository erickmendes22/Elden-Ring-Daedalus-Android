// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "er239.h"

namespace ErRestore {
// Only called for renderer-validated d32275e0 jobs at EndRendering.
// A single or heterogeneous batch retains the original compute path.
template<class Entries>
constexpr bool TransferLast(const Entries& jobs, unsigned n, unsigned first, bool enabled) {
    if (!enabled || n<2 || n>jobs.size() || first!=n-1) return false;
    const auto& j=jobs[first];
    if (!j.source.buffer || !j.destination.buffer || !j.pipeline || !j.layout ||
        j.source.offset>~std::uint64_t{}-11520 || j.destination.offset>~std::uint64_t{}-11520)
        return false;
    return Er239::FirstRestore(jobs,n,true)==first;
}
}
