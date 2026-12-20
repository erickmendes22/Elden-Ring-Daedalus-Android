// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <atomic>
namespace Er014 {
// Sole producer publishes committed G-buffer draws in blocks of 32.
// Begin is called by that producer only after DrainDrawPipe completed.
// The hint cannot authorize access to any packet or replace a semaphore.
struct Closed {
 unsigned produced{},next{},attempts{};
 std::atomic<unsigned> watermark{};
 void Begin(unsigned) {
    produced=next=attempts=0;
    watermark.store(0,std::memory_order_release);
 }
 void Published(){
    if((++produced & 31u)==0)watermark.store(produced,std::memory_order_release);
 }
 bool Probe(unsigned g,unsigned first,bool sent,bool safe) {
    if(!safe || attempts>=4 || g<next)return false;
    if(sent){
       if(!first || g<first || g-first<192)return false;
    } else if(g<=672)return false;
    const unsigned end=watermark.load(std::memory_order_acquire);
    if(end<=g || end-g<(sent?96u:192u))return false;
    ++attempts;
    next=g+((end-g)>192?(end-g)/2:48);
    return true;
 }
};
}
