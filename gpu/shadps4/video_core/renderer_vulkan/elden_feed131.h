// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
namespace EldenFeed131 {
struct Window {
    unsigned packets{}, next{64}, last{}, sent{}, geometry{};
    bool open_used{};
    unsigned limit{3}, spacing{144}, tail_min{128};
    bool adaptive{};
    void Configure(unsigned first, unsigned gap, unsigned max, unsigned tail=128) noexcept {next=first;spacing=gap;limit=max;tail_min=tail;}
    bool Probe(bool g, bool draining, std::uint64_t left, bool closed, bool can_split) noexcept {
        ++packets;
        geometry += g;
        if (sent >= limit || packets < next || geometry > 704 ||
            (draining && left < tail_min)) return false;
        if (!closed && (!can_split || open_used || geometry < 96 || geometry > 608))
            return false;
        next = packets + 32;
        return true;
    }
    bool Accept(unsigned pending) const noexcept {
        return pending <= 1 && (!adaptive || !sent || pending == 0 || packets-last >= 160);
    }
    void Sent(bool open) noexcept {
        ++sent;
        last = packets;
        next = packets + spacing;
        open_used |= open;
    }
};
}
