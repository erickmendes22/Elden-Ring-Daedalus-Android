// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <string_view>
namespace EldenOutput {
using U = std::uint32_t;
struct Size { U w{},h{}; };
constexpr Size Parse(const char* env) {
    if (!env) return {};
    const std::string_view s(env);
    if (s=="1920x1080") return {1920,1080};
    if (s=="1280x720") return {1280,720};
    if (s=="960x540") return {960,540};
    if (s=="832x468") return {832,468};
    if (s=="854x480") return {854,480};
    if (s=="640x360") return {640,360};
    return {};
}
// ImGui is blended into the presentation target after the game. Keep the
// same UI pixel density as the 720p preset even with a smaller game frame.
// This never changes GameExtent, the render targets or SDL input coordinates.
constexpr Size Composition(Size game) {
    if (!game.w || !game.h || game.h >= 720) return game;
    const auto width = (std::uint64_t(game.w) * 720 + game.h) / (2 * game.h) * 2;
    return {U(width), 720};
}
// Match the panel aspect using only black padding. Android maps the
// surface to the physical window. A stretched surface needs no padding.
constexpr Size Surface(Size game, Size panel, bool stretch) {
    if (!game.w || !game.h || !panel.h || panel.w<panel.h || panel.w>32768) return {};
    if (stretch) return game;
    const auto even=[](U a,U b,U d){return U((std::uint64_t(a)*b+d)/(2*d)*2);};
    if (std::uint64_t(panel.w)*game.h>=std::uint64_t(game.w)*panel.h)
        return {even(panel.w,game.h,panel.h),game.h};
    return {game.w,even(panel.h,game.w,panel.w)};
}
constexpr U Transform(U turn, Size frame, U surfaceWidth, int left, int top,
                      int right, int bottom, bool eligible) {
    if (!eligible || (turn!=1 && turn!=3) || !frame.w || !frame.h ||
        frame.w>8192 || frame.h>8192 || surfaceWidth!=frame.h || left!=0 ||
        top<0 || top>65535 || right!=int(frame.h) || bottom-top!=int(frame.w))
        return turn;
    return turn | 4u | (U(top)<<3) | (((turn==1 ? frame.h : frame.w)-1)<<19);
}
}
