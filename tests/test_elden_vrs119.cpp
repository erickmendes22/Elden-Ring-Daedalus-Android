// SPDX-License-Identifier: GPL-2.0-or-later
#include "video_core/renderer_vulkan/elden_vrs119.h"
using Vulkan::EldenMaterial2x1;
static_assert(EldenMaterial2x1(0x7910cdc9u));
static_assert(EldenMaterial2x1(0xf120cd06u));
static_assert(EldenMaterial2x1(0x56208033u));
static_assert(!EldenMaterial2x1(0x17910cdc9ULL));
static_assert(!EldenMaterial2x1(0x9c0e8998u));
static_assert(!EldenMaterial2x1(0x8fb80459u));
static_assert(!EldenMaterial2x1(0));
int main() {}
