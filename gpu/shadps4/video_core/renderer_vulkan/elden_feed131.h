// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
namespace EldenFeed131 {
struct Window {
    unsigned packets{}, next{64}, last{}, sent{}, geometry{};
    bool open_used{};
    unsigned extra_sent{}, task_next{};
    unsigned limit{3}, spacing{144}, tail_min{128};
    bool adaptive{};
    unsigned busy_gap{160};
    unsigned extra_pending_limit{1};
    unsigned extra_min_packets{128};
    unsigned extra_limit{1}, extra_gap{96};
    void Configure(unsigned first, unsigned gap, unsigned max, unsigned tail=128) noexcept {next=first;spacing=gap;limit=max;tail_min=tail;}
    bool Probe(bool g, bool draining, std::uint64_t left, bool closed, bool can_split) noexcept {
        ++packets;
        geometry += g;
        return ProbeBoundary(draining, left, closed, can_split);
    }
    bool ProbeBoundary(bool draining, std::uint64_t left, bool closed, bool can_split) noexcept {
        if (sent >= limit || packets < next || geometry > 704 ||
            (draining && left < tail_min)) return false;
        if (!closed && (!can_split || open_used || geometry < 96 || geometry > 608))
            return false;
        next = packets + 32;
        return true;
    }
    // A refused task-only probe must not delay the next ordinary draw probe.
    bool ProbeTask(bool draining, std::uint64_t left) noexcept {
        if (packets < task_next || packets < next || sent >= limit ||
            geometry > 704 || (draining && left < tail_min)) return false;
        task_next = packets + 32;
        return true;
    }
    // Only pull forward an existing rescue, never expand its queue budget.
    bool Early155(unsigned pending, bool closed, bool submitted) const noexcept {
        return closed && submitted && sent == 0 && pending == 2 &&
               packets >= 128 && packets < 256 && geometry <= 96;
    }
    bool Accept(unsigned pending) const noexcept {
        if (pending <= 1) return !adaptive || !sent || pending == 0 || packets-last >= busy_gap;
        // Bounded look-ahead. Refusal never grows the outstanding queue.
        return extra_sent < extra_limit && pending <= extra_pending_limit &&
            packets - last >= (sent ? extra_gap : extra_min_packets);
    }
    void Sent(bool open, unsigned pending=0) noexcept {
        extra_sent += pending > 1;
        ++sent;
        last = packets;
        next = packets + spacing;
        open_used |= open;
    }
};
}
