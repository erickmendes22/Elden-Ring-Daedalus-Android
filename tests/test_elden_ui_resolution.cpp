// SPDX-License-Identifier: GPL-2.0-or-later
#include "video_core/renderer_vulkan/elden_output.h"
#include <cassert>
#include <array>
using namespace EldenOutput;

int main() {
    constexpr std::array panels{Size{2400,1080}, Size{3120,1440}, Size{2560,1600},
                                Size{1920,1080}, Size{1600,720}};
    for (const auto preset : {"640x360","832x468","854x480","960x540","1280x720","1920x1080"}) {
        const auto game = Parse(preset);
        assert(game.w && game.h);
        const auto ui = Composition(game);
        assert(ui.h == (game.h < 720 ? 720 : game.h));
        assert(ui.w == (game.h == 480 ? 1282u : ui.h * 16 / 9));
        for (auto panel : panels) for (bool stretch : {true, false}) {
            auto out = Surface(ui, panel, stretch);
            assert(out.w >= ui.w && out.h >= ui.h);
            if (stretch) assert(out.w == ui.w && out.h == ui.h);
            if (game.h >= 720) {
                auto old = Surface(game, panel, stretch);
                assert(out.w == old.w && out.h == old.h);
            } else {
                // A scaled frame must use filtered sampling, not an exact texel fetch.
                for (U turn : {1u,3u})
                    assert(Transform(turn, game, out.h, 0, 0, out.h, out.w, true) == turn);
                if (game.h != 480) {
                    auto reference = Surface({1280,720}, panel, stretch);
                    assert(out.w == reference.w && out.h == reference.h);
                }
            }
        }
    }
    assert(!Composition(Parse(nullptr)).w);
    assert(!Composition(Parse("invalid")).h);
    assert(!Surface(Composition({640,360}), {1080,2400}, false).w);
}
