// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <cstdio>
#include <map>
#include <mutex>
#include <span>
#include <vector>

namespace Vulkan::CaptureSpv {
using Key = std::pair<std::uint64_t, std::uint64_t>;
using Words = std::vector<std::uint32_t>;
struct Modules {
    std::mutex lock;
    std::map<Key, Words> saved;
    std::size_t bytes{};
    static constexpr std::size_t limit = 96u << 20;

    // Retain the pre-driver SPIR-V for both cache hits and new permutations.
    void Remember(Key key, std::span<const std::uint32_t> words) {
        if (!key.first || words.size()<5 || words.front()!=0x07230203u) return;
        std::lock_guard guard(lock);
        if (words.size_bytes()>limit-bytes || saved.contains(key)) return;
        saved.emplace(key, Words(words.begin(),words.end()));
        bytes+=words.size_bytes();
    }

    // The user-initiated frame export is the only destination. Copy the
    // references under lock, then release it before file I/O. Map entries
    // are immutable and never erased for the lifetime of the process.
    bool Write(std::FILE* file, Key key) {
        const Words* words{};
        {
            std::lock_guard guard(lock);
            auto it=saved.find(key);
            if (it!=saved.end()) words=&it->second;
        }
        std::fprintf(file,"SPV1 %016llx %016llx %zu\n",
            (unsigned long long)key.first,(unsigned long long)key.second,
            words ? words->size() : 0);
        if (!words) return false;
        static constexpr char hex[]="0123456789abcdef";
        char buf[513];
        unsigned used=0;
        for (auto word:*words) {
            for (int shift=28;shift>=0;shift-=4) buf[used++]=hex[(word>>shift)&15];
            if (used==512) {
                buf[used++]='\n';
                std::fwrite(buf,1,used,file);
                used=0;
            }
        }
        if (used) {
            buf[used++]='\n';
            std::fwrite(buf,1,used,file);
        }
        return !std::ferror(file);
    }
};
inline Modules modules;
} // namespace Vulkan::CaptureSpv
