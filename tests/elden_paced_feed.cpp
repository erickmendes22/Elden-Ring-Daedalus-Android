// SPDX-License-Identifier: GPL-2.0-or-later
#include "../gpu/shadps4/video_core/renderer_vulkan/elden_paced_feed.h"
#include <cassert>
int main() {
    EldenCpu::PacedFeed feed;
    feed.resume(192);
    assert(!feed.probe(335, true));
    assert(feed.probe(336, true));
    assert(!feed.accept(336, 2));
    assert(feed.probe(344, true) && feed.accept(344, 1));
    assert(!feed.probe(535, true));
    assert(feed.probe(536, true) && feed.accept(536, 0));
    assert(!feed.probe(704, true));
    for (unsigned frame = 0; frame < 4096; ++frame) {
        feed = {};
        for (unsigned g = 0; g < 1024; ++g) {
            const bool closed = (frame + g) % (1 + frame%97) == 0;
            const auto before = feed;
            if (!feed.probe(g, closed)) continue;
            assert(closed && g && g <= 704 && before.count < 4);
            unsigned pending = (frame + g) % 3;
            if (feed.accept(g, pending)) {
                assert(pending <= 1 && g > before.last && feed.count == before.count + 1);
                assert(feed.count > 1 || g <= 128);
            } else assert(feed.count == before.count);
        }
        assert(feed.count <= 4);
    }
}
