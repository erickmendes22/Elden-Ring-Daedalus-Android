// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdlib>
namespace EldenReady {
enum Mode : unsigned { Off, Every, First, Geometry, Both, Phases };
inline Mode Select() {
    static const Mode mode = [] {
        auto* p = std::getenv("BB_ELDEN_READY");
        return p && p[0] >= '1' && p[0] <= '5' && !p[1] ?
            static_cast<Mode>(p[0] - '0') : Off;
    }();
    return mode;
}
struct State {
    bool started{}, geometry{}, sent{}, sent_geometry{};
    bool following{};
    bool Eligible(Mode mode, bool safe) const {
        if (!safe || !started || mode == Off) return false;
        if (mode == Every) return true;
        if (mode == Phases) return geometry && (!sent || (following && !sent_following));
        if (mode == Geometry) return geometry && !sent;
        return !sent || (mode == Both && geometry && !sent_geometry);
    }
    bool sent_following{};
    void Accepted() { sent_following |= following; sent = true; sent_geometry |= geometry; }
};
}
