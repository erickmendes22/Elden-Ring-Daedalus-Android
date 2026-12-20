// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
namespace EldenCpu {
// Stage B only. The producer resets this after draining. The prefix leaves
// the regular draw probes intact and never splits an open scope.
struct PacedFeed {
    unsigned count{}, last{}, next{1};
    void resume(unsigned g) {
        count = 2;
        last = g;
        next = g + 144;
    }
    bool probe(unsigned g, bool closed) {
        if (!closed || count >= 4 || g < next || g > 704 || (!count && g > 128))
            return false;
        next = g + 8;
        return true;
    }
    bool accept(unsigned g, unsigned long long pending) {
        if (pending > 1 || (count == 0 && g > 128)) return false;
        last = g;
        ++count;
        next = count == 1 ? g + 1 : g + (count == 2 ? 144 : 192);
        return true;
    }
};
} // namespace EldenCpu
