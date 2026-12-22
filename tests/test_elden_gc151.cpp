// SPDX-License-Identifier: GPL-2.0-or-later
#include "bbport_gc_budget_policy.h"
#include <cassert>
#include <cstdio>
#include <random>
using namespace BbGcBudgetPolicy;
int main() {
  std::mt19937 rng{151};
  unsigned emergency=0, smoother=0;
  for (int i=0;i<1000000;++i) {
    u64 ceiling=(1024+rng()%3073)*MiB,current=(1024+rng()%(ceiling/MiB-1023))*MiB;
    u64 used=(rng()%4097)*MiB,avail=(rng()%4097)*MiB,swap=8192*MiB,free=(rng()%8193)*MiB;
    double psi=(rng()%200)/10.0;
    int steps=rng()%8, a=steps,b=steps;
    auto legacy=Step(current,ceiling,used,avail,swap,free,psi,a);
    auto smooth=StepSmoothed(current,ceiling,used,avail,swap,free,psi,b);
    assert(a==b && smooth.bytes<=ceiling);
    const bool critical=avail<512*MiB || double(swap-free)/swap>=0.8 || psi>=15;
    if(critical){assert(legacy.bytes==smooth.bytes);++emergency;}
    else {
      assert(smooth.bytes>=std::min(current,legacy.bytes)&&smooth.bytes<=std::max(current,legacy.bytes));
      assert(smooth.bytes>=current-128*MiB&&smooth.bytes<=current+64*MiB);
      smoother+=smooth.bytes!=legacy.bytes;
    }
  }
  std::printf("ER151 GC: 1000000 states, %u emergency identical, %u smoothed noncritical decisions\n",emergency,smoother);
}
