// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>

namespace EldenOverlap {
// Stage B owns this state. Reset only after the pipe is drained.
struct Window {
    unsigned draws{}, target{}, next{};
    bool sent{};
    void Begin(bool enable) {
        // Do not infer a long geometry pass from a menu or loading screen.
        target = enable && draws >= 700 ? std::clamp(draws / 2, 352u, 512u) : 0;
        next = target;
        draws = 0;
        sent = false;
    }
    bool Due() const {
        return target && !sent && draws >= next && draws <= target + 192;
    }
    template<class Pending, class Submit>
    bool Offer(Pending pending, Submit submit) {
        if (!Due()) return false;
        // Bound driver queries even when a long series of compute packets
        // leaves rendering closed. Never wait for backlog or queue ownership.
        next = draws + 64;
        if (pending() > 1) return false;
        sent = submit();
        return sent;
    }
};


// One writer on the video thread. Discard six pipeline-transition intervals
// per block, never trim stalls inside a block. A/B/B/A balances slow drift.
struct Trial {
    static constexpr unsigned block = 512, settle = 6, n = block * 2;
    std::array<double, n> base{}, test{};
    unsigned stage{}, count{}, work[2]{}, window_draws{}, light{}, hits{};
    double median[2]{}, tail[2]{}, mean[2]{};
    bool finished{}, accepted{};
    bool Candidate() const { return finished ? accepted : stage == 1 || stage == 2; }
    void Add(double ms, unsigned draws, bool sent) {
        if (finished) return;
        light = draws < 700 ? light + 1 : 0;
        if (light >= 8 || (light && !stage && !count)) {
            hits = stage = count = work[0] = work[1] = window_draws = 0;
            return;
        }
        if (count++ < settle) return;
        const unsigned b = Candidate();
        auto& values = b ? test : base;
        values[(stage >= 2 ? block : 0) + count - settle - 1] = ms;
        window_draws += draws;
        if (sent && b) ++hits;
        if (count < settle + block) return;
        count = 0;
        work[b] += window_draws;
        window_draws = 0;
        if (++stage < 4) return;
        for (unsigned i = 0; i < 2; ++i) {
            auto& data = i ? test : base;
            std::sort(data.begin(), data.end());
            for (double value : data) mean[i] += value / n;
            median[i] = (data[n/2 - 1] + data[n/2]) * .5;
            tail[i] = data[n * 99 / 100];
        }
        const bool matched = std::max(work[0], work[1]) <= 1.03 * std::min(work[0], work[1]);
        accepted = hits && matched && median[0] - median[1] >= .50 &&
                   mean[1] < mean[0] && tail[1] <= tail[0];
        finished = true;
    }
};
// Publish count and acceptance together so a flip sees one coherent sample.
inline std::atomic<unsigned> geometry{};
inline std::atomic<bool> use{};
inline void Flip() {
    using Clock = std::chrono::steady_clock;
    static Trial trial;
    if (trial.finished) return;
    const auto sample = geometry.load(std::memory_order_relaxed);
    const auto draws = sample >> 1;
    if (!draws && !trial.stage && !trial.count) return;
    static auto last = Clock::now();
    const auto now = Clock::now();
    trial.Add(std::chrono::duration<double, std::milli>(now - last).count(), draws, sample & 1);
    last = now;
    use.store(trial.Candidate(), std::memory_order_relaxed);
    if (trial.finished) {
        std::printf("Elden flip ABBA n=%u work=%u/%u mean=%.3f/%.3f median=%.3f/%.3f "
                    "p99=%.3f/%.3f hits=%u overlap=%u\n", Trial::n, trial.work[0], trial.work[1],
                    trial.mean[0], trial.mean[1], trial.median[0], trial.median[1],
                    trial.tail[0], trial.tail[1], trial.hits, unsigned(trial.accepted));
    }
}
}
