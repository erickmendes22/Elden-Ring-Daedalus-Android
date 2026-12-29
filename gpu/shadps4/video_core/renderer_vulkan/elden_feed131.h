// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <algorithm>
namespace EldenFeed131 {
struct History168 {
    // Arm the optional fallback only after a successful geometry handoff.
    // A permanently blocked queue then incurs no extra timeline queries.
    unsigned recent{};
    unsigned misses{}, delayed{};
    void Second169(bool attempted, bool success) noexcept {
        if (!attempted) return;
        if (delayed) { --delayed; return; }
        if (success) misses = 0;
        else if (++misses >= 5) { misses = 0; delayed = 16; }
    }
    bool Eligible() const noexcept { return recent != 0; }
    void Complete(bool delivered) noexcept {
        if (delivered) recent = 4;
        else if (recent) --recent;
    }
    static bool Compact(unsigned previous) noexcept {
        return previous >= 752 && previous <= 816;
    }
};
struct Window {
    bool compact168{};
    unsigned leadMin{96}, middleMin{}, tailMin{};
    void Scale169(unsigned previous) noexcept {
        // Bound the hint before arithmetic. Never postpone a legacy trigger.
        if (!previous) return;
        const unsigned n = std::min(previous, 1024u);
        leadMin = n < 744 ? std::max(n * 21 / 200, 48u) : 96u;
        middleMin = std::clamp(n / 2, 192u, 448u);
        tailMin = std::clamp(n * 7 / 8, 384u, 800u);
    }
    unsigned packets{}, next{64}, last{}, sent{}, geometry{};
    bool open_used{};
    unsigned last_geometry{};
    // One leading batch before the regular copy boundary. Keep an ordinary
    // feed slot available and never extend the pending/rescue budgets.
    bool lead166{};
    bool Lead166(bool draining, std::uint64_t pending, bool submitted, bool rescue) const noexcept {
        return !draining && !lead166 && !open_used && sent + 1 < limit &&
               submitted && pending <= 2 && (pending < 2 || (rescue && extra_sent < extra_limit)) &&
               geometry >= leadMin && geometry < 256 && geometry - last_geometry >= leadMin &&
               packets - last >= 96;
    }
    void SentLead166(unsigned pending) noexcept {
        Sent(false,pending);
        lead166 = true;
    }
    // Move the regular copy publication forward, but still require a substantial
    // prefix. Preserve the natural 3 -> 5 MRT transition for the last batch.
    bool Middle166(bool draining, std::uint64_t left, std::uint64_t pending,
                   bool submitted, bool rescue) const noexcept {
        return !open_used && sent < limit && geometry >= (middleMin ? middleMin : (compact168 ? 384u : 448u)) &&
               geometry - last_geometry >= 192 && packets - last >= 192 &&
               (!draining || left >= 128) && submitted && pending <= 2 &&
               (pending < 2 || (rescue && extra_sent < extra_limit));
    }
    static bool Dispatch167(std::uint64_t hash, unsigned x, unsigned y, unsigned z) noexcept {
        return z == 1 && ((hash == 0x23a45031ULL && x == 112 && y == 63) ||
                          (hash == 0xc066f397ULL && x == 80 && y == 45));
    }
    unsigned tailProbes169{};
    bool lateChecked169{}, delay169{}, secondSent169{};
    bool Dispatch169(bool adaptive, std::uint64_t hash, unsigned x, unsigned y, unsigned z) noexcept {
        if (!adaptive || !delay169) return Dispatch167(hash, x, y, z);
        // Two nearby dispatches are only five commands apart in both captures.
        // Prefer one immediate opportunity and one after more recording progress.
        if (tailProbes169 >= 2) return false;
        if (Dispatch167(hash, x, y, z)) return tailProbes169 == 0;
        if (lateChecked169 || hash != 0xc7b60a5aULL ||
            x != 40 || y != 23 || z != 1) return false;
        lateChecked169 = true;
        return true;
    }
    // Only a fully closed compute boundary can replace a missed MRT handoff.
    bool Tail167(bool draining, std::uint64_t left, std::uint64_t pending,
                 bool submitted, bool rescue) const noexcept {
        return draining && left >= 128 && geometry >= (tailMin ? tailMin : (compact168 ? 704u : 800u)) && sent < limit &&
               geometry - last_geometry >= 128 && packets - last >= 128 &&
               AllowFinish166(pending, submitted, rescue);
    }
    bool Finish166(unsigned from, unsigned to, bool draining, std::uint64_t left) const noexcept {
        return middle166 && open_used && from == 3 && to == 5 && draining && left >= 128 &&
               sent < limit && geometry - last_geometry >= 192 && packets - last >= 192;
    }
    bool AllowFinish166(std::uint64_t pending, bool submitted, bool rescue) const noexcept {
        return submitted && (pending <= 1 || (pending == 2 && rescue && extra_sent < extra_limit));
    }
    bool middle166{};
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
