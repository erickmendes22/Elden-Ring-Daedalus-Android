// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
namespace EldenFeed131 {
struct Window {
    unsigned packets{}, next{64}, last{}, sent{}, geometry{};
    bool open_used{};
    unsigned last_geometry{};
    // Called after the copy packet has been stamped. A geometry prefix
    // may be delivered only once, including the later MRT fallback.
    bool CopyBoundary159(bool draining, std::uint64_t left, unsigned pending,
                         bool submitted, bool rescue) const noexcept {
        if (open_used || sent >= limit || pending > 2 || !submitted ||
            geometry - last_geometry < 128 || packets - last < 128 ||
            (draining && left < 128)) return false;
        if (!draining && geometry < 512) return false;
        if (pending == 2 && (!rescue || extra_sent >= extra_limit)) return false;
        return true;
    }
    // Keep one of the existing rescue slots for graphics. Never remove a
    // copy or a dependency. Only postpone a speculative submission.
    bool HoldCopy158(bool direct45, unsigned pending) const noexcept {
        return direct45 && pending >= 2 && sent && !open_used &&
               geometry == last_geometry;
    }
    bool Admit158(std::uint64_t pending, bool draining, bool submitted,
                  bool rescue) const noexcept {
        if (pending <= (draining ? 1u : 0u)) return true;
        return pending == 2 && draining && submitted && rescue &&
               extra_sent < extra_limit && sent < limit && !open_used;
    }
    // A previously recorded 720p G-buffer must end when the number of
    // attachments changes. Do not create an extra store/load mid-pass.
    bool Boundary157(unsigned from, unsigned to, bool draining,
                     std::uint64_t left) const noexcept {
        return from >= 3 && from <= 8 && to <= 8 && from != to &&
               (!draining || left >= 128) && !open_used && sent < limit &&
               packets - last >= 128 && geometry - last_geometry >= 128;
    }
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
        last_geometry = geometry;
        next = packets + spacing;
        open_used |= open;
    }
};
}
