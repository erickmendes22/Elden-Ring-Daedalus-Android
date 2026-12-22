// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
namespace Vulkan {
constexpr bool EldenMaterial2x1(std::uint64_t hash) {
    switch (hash) {
    case 0x040a37a0u:
    case 0x13834554u:
    case 0x22cd426bu:
    case 0x25859823u:
    case 0x2f1c43e2u:
    case 0x2ff5efb5u:
    case 0x32e948a2u:
    case 0x3a7a1aa9u:
    case 0x3c73a41du:
    case 0x56208033u:
    case 0x6b2c002au:
    case 0x71bf81adu:
    case 0x73bc552bu:
    case 0x7910cdc9u:
    case 0x8e3152a3u:
    case 0xa2bcbd54u:
    case 0xbd48c38cu:
    case 0xc63b6a37u:
    case 0xe205f003u:
    case 0xf120cd06u:
    case 0xf13ddb15u:
        return true;
    default:
        return false;
    }
}
} // namespace Vulkan
