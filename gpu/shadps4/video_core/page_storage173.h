// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <cstdlib>
#include <memory>
#include <type_traits>

namespace VideoCore::PageWatchers {
// One stable dense address range for signal handlers. calloc gives trivial
// counters their zero representation without requiring an eager table walk.
// No allocation, map change, or lock is introduced in the fault handler.
template<class Counter, std::size_t Count>
class CounterTable {
    static_assert(std::is_trivial_v<Counter> && sizeof(Counter)==1);
    struct Free { void operator()(Counter* p) const noexcept { std::free(p); } };
    std::unique_ptr<Counter[],Free> data;
public:
    explicit CounterTable(bool demand)
        : data(static_cast<Counter*>(demand ? std::calloc(Count,sizeof(Counter))
                                            : std::malloc(Count*sizeof(Counter)))) {
        if (!data) std::abort();
        if (!demand) std::fill_n(data.get(),Count,Counter{});
    }
    Counter& operator[](std::size_t i) noexcept { return data[i]; }
    const Counter& operator[](std::size_t i) const noexcept { return data[i]; }
};
} // namespace VideoCore::PageWatchers
