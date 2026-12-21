// SPDX-License-Identifier: GPL-2.0-or-later
#include "video_core/renderer_vulkan/elden_overlap.h"
#include <cassert>
#include <cstdio>

int main() {
    using EldenOverlap::Window;
    unsigned frames = 0;
    for (unsigned previous : {0u, 699u, 700u, 915u, 1500u}) {
        for (unsigned mask = 0; mask < 256; ++mask) {
            for (unsigned stride : {1u, 14u, 64u, 200u, 1000u}) {
                Window w;
                w.draws = previous;
                w.Begin(!(mask & 1));
                unsigned polls = 0, attempts = 0, sent = 0;
                for (unsigned draw = 1; draw <= 915; ++draw) {
                    ++w.draws;
                    if (draw % stride != 0) continue;
                    for (unsigned packet = 0; packet < 3; ++packet) {
                        if (w.Offer([&] {
                            ++polls;
                            return polls <= ((mask >> 1) & 3) ? 2u : (mask >> 7);
                        }, [&] {
                            ++attempts;
                            return attempts > ((mask >> 3) & 7) && !(mask & 64);
                        })) {
                            assert(draw >= 352 && draw <= 704);
                            ++sent;
                        }
                    }
                }
                assert(sent <= 1 && sent == unsigned(w.sent));
                assert(polls <= 4 && attempts <= polls);
                if (previous < 700 || (mask & 1) || stride > 915) assert(!polls);
                if (previous >= 700 && stride <= 64 && mask == 0) assert(sent == 1);
                w.Begin(true);
                assert(!w.sent && w.target == 457 && !w.draws);
                ++frames;
            }
        }
    }
    using EldenOverlap::Trial;
    for (unsigned scenario = 0; scenario < 7; ++scenario) {
        Trial t;
        for (unsigned i = 0; i < 4 * (Trial::block + Trial::settle); ++i) {
            const bool b = t.Candidate();
            const unsigned work = b && scenario == 3 ? 1200 : 915;
            double ms = b ? 18.0 : 19.0;
            if (b && scenario == 1 && i % 50 == 0) ms = 28;
            if (b && scenario == 2) ms = 18.97;
            if (b && scenario == 4 && i == 640) ms = 1600;
            if (scenario == 5 && i > 250 && i < 270) {
                t.Add(ms, 0, false);
            } else {
                t.Add(ms, work, scenario != 6 && b);
            }
        }
        assert(t.finished == (scenario != 5));
        assert(t.accepted == (scenario == 0));
    }
    std::printf("PASS %u schedules, capped probes, closed scopes and queue rejection\n", frames);
}
