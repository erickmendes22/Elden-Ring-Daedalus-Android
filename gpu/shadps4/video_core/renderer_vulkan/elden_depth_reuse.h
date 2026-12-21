// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <vulkan/vulkan.hpp>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace Vulkan::EldenDepth {
// Device IDs from the Turnip logs. Also accept other revisions of those
// two models, without matching decimal prefixes of a different GPU.
constexpr bool NeedsSceneOrder(std::uint32_t vendor, std::uint32_t device,
                               std::string_view name) {
    if (vendor != 0x5143) return false;
    if (device == 0x43051401 || device == 0x44050001) return true;
    const auto pos = name.find("Adreno");
    if (pos == name.npos) return false;
    const auto first = name.find_first_of("0123456789", pos + 6);
    if (first == name.npos) return false;
    const auto digits = name.substr(first, name.find_first_not_of("0123456789", first) - first);
    return digits == "750" || digits == "830";
}

constexpr bool TrackScope(bool scene_order, bool shadow_order, bool color, vk::Format format) {
    if (format == vk::Format::eD16Unorm)
        return scene_order || (shadow_order && !color);
    return scene_order && (format == vk::Format::eD32SfloatS8Uint ||
                           format == vk::Format::eD32Sfloat);
}

// A transfer may end rendering after the attachment state was resolved.
// Track actual scope starts independently of the image layout cache.
template <typename Image>
class Stores {
public:
    bool Begin(Image image, bool store) {
        if (!image) return false;
        bool order = false;
        for (std::size_t i = 0; i < count; ++i) {
            if (pending[i] == image) {
                order = true;
                break;
            }
        }
        // On capacity pressure order all previous depth stores, never evict
        // one silently. The dependency is global for the depth stages.
        if (store && count == pending.size()) order = true;
        if (order) count = 0;
        if (store) pending[count++] = image;
        return order;
    }
private:
    std::array<Image, 16> pending{};
    std::size_t count{};
};

inline auto StoreDependency() {
    constexpr auto tests = vk::PipelineStageFlagBits2::eEarlyFragmentTests |
                           vk::PipelineStageFlagBits2::eLateFragmentTests;
    return vk::MemoryBarrier2{
        .srcStageMask = tests,
        .srcAccessMask = vk::AccessFlagBits2::eDepthStencilAttachmentWrite,
        .dstStageMask = tests,
        .dstAccessMask = vk::AccessFlagBits2::eDepthStencilAttachmentRead |
                         vk::AccessFlagBits2::eDepthStencilAttachmentWrite,
    };
}
} // namespace Vulkan::EldenDepth
