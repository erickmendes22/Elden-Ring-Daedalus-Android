// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstring>
#include <memory>
#include <type_traits>

namespace EldenCompact135 {
// Keep the same slot metadata, exact hash/sharp comparisons and resolved
// entries. The optional compact table changes storage only, not cache policy.
template<class Head, class Hash, class Sharp, class Entry, std::size_t Slots>
class Table {
    static constexpr unsigned Max=Head::MaxImages;
    static_assert(Max==16);
    struct Legacy : Head {
        std::array<Hash,Max> hashes{};
        std::array<Entry,Max> entries{};
        std::unique_ptr<std::array<Sharp,Max>> sharps;
    };
    template<unsigned N> struct Payload {
        std::array<Hash,N> hashes{};
        std::array<Sharp,N> sharps{};
        std::array<Entry,N> entries{};
    };
    struct Compact : Head {
        std::unique_ptr<Payload<4>> small;
        std::unique_ptr<Payload<Max>> large;
        bool exact{};
    };
    const bool compact;
    std::unique_ptr<Legacy[]> legacy;
    std::unique_ptr<Compact[]> packed;
public:
    explicit Table(bool use_compact)
        : compact(use_compact),
          legacy(compact ? nullptr : std::make_unique<Legacy[]>(Slots)),
          packed(compact ? std::make_unique<Compact[]>(Slots) : nullptr) {}
    static constexpr std::size_t size() noexcept {return Slots;}
    Head& operator[](std::size_t index) noexcept {
        assert(index<Slots);
        return compact ? static_cast<Head&>(packed[index]) : static_cast<Head&>(legacy[index]);
    }
    void Save(Head& head,unsigned n,const Hash* hashes,const Sharp* sharps,const Entry* entries) {
        assert(n>0 && n<=Max);
        if(!compact) {
            auto& a=static_cast<Legacy&>(head);
            std::copy_n(hashes,n,a.hashes.begin());
            std::copy_n(entries,n,a.entries.begin());
            if(sharps) {
                if(!a.sharps)a.sharps=std::make_unique<std::array<Sharp,Max>>();
                std::memcpy(a.sharps->data(),sharps,n*sizeof(Sharp));
            }
            return;
        }
        auto& a=static_cast<Compact&>(head);
        auto put=[&](auto& p) {
            if(!p)p=std::make_unique<typename std::remove_reference_t<decltype(p)>::element_type>();
            std::copy_n(hashes,n,p->hashes.begin());
            std::copy_n(entries,n,p->entries.begin());
            if(sharps)std::memcpy(p->sharps.data(),sharps,n*sizeof(Sharp));
        };
        if(n<=4){a.large.reset();put(a.small);}else{a.small.reset();put(a.large);}
        a.exact=sharps!=nullptr;
    }
    bool Equal(const Head& head,unsigned n,const Hash* hashes,const Sharp* sharps) const {
        assert(n>0 && n<=Max);
        if(!compact) {
            const auto& a=static_cast<const Legacy&>(head);
            return std::equal(a.hashes.begin(),a.hashes.begin()+n,hashes) &&
                (!sharps || (a.sharps && !std::memcmp(a.sharps->data(),sharps,n*sizeof(Sharp))));
        }
        const auto& a=static_cast<const Compact&>(head);
        auto check=[&](const auto& p) {
            return p && std::equal(p->hashes.begin(),p->hashes.begin()+n,hashes) &&
                (!sharps || (a.exact && !std::memcmp(p->sharps.data(),sharps,n*sizeof(Sharp))));
        };
        return n<=4?check(a.small):check(a.large);
    }
    const Entry* Data(const Head& head,unsigned n) const {
        assert(n>0 && n<=Max);
        if(!compact)return static_cast<const Legacy&>(head).entries.data();
        const auto& a=static_cast<const Compact&>(head);
        return n<=4?a.small->entries.data():a.large->entries.data();
    }
};
}
