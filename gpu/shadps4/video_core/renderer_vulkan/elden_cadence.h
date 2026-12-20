// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <chrono>
#include <cstdint>
namespace EldenCpu {
// Owned by stage B. Reset only after the producer drains the draw pipe.
// Timing is a scheduling hint. It never participates in fence completion.
struct Cadence {
    using Time=std::int64_t;
    Time start{},busy{},free{},cost{};
    unsigned credit{},previous{};
    bool advanced{};
    static Time Now(){
        return std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
    }
    void Begin(unsigned draws,Time now){
        const Time span=now-start-cost;
        const bool stable=draws>=768 && previous>=768 &&
            draws<=previous+previous/8 && previous<=draws+draws/8;
        if(!stable || !start || span<=0)credit=0;
        else if(credit)--credit;
        else if(busy && busy+(free?free:span)>span)credit=15;
        previous=draws;start=busy=free=cost=0;advanced=false;
    }
    bool Early(unsigned g,bool draining,std::uint64_t remaining,std::uint64_t pending,
               unsigned watermark=0) const {
        if(!credit || pending || g<64 || g>=192)return false;
        return (draining && remaining>=384) ||
               (g<96 && watermark>g && watermark-g>=384);
    }
    template<class Feed>
    bool Probe(Feed& f,unsigned g,unsigned first,bool closed){
        if(!closed || !first || f.previous<512 || f.sent>=2 || g<f.next ||
           g>f.previous-32 || g<(f.sent?f.last:first)+128)return false;
        if(advanced && 10ull*g<(f.sent?8ull:5ull)*f.previous)return false;
        f.next=g+32;
        return true;
    }
    template<class Feed>
    bool Commit(Feed& f,unsigned g,std::uint64_t pending,Time now){
        if(!f.sent && !credit && start){
            if(pending)busy=now-start;
            else free=now-start;
        }
        if(!pending)return f.Commit(g,0);
        if(pending!=1 || (!advanced && (!f.sent || 10ull*g<8ull*f.previous)))return false;
        f.last=g;++f.sent;return true;
    }
};
}
