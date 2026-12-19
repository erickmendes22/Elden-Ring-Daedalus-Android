// SPDX-License-Identifier: GPL-3.0-or-later
// Exercise bb-recomp's actual analyzer with synthetic decoded instructions.
#include "jumptable.h"
#include <cassert>
#include <map>
using namespace jt;
static Op reg(unsigned n) { Op r; r.k=Op::Reg; r.reg=n; return r; }
static Op imm(int n) { Op r; r.k=Op::Imm; r.imm=n; return r; }
static Op rip(int n) { Op r=imm(n); r.k=Op::Mem; r.rip=true; return r; }
int main() {
    std::map<uint64_t,int32_t> data;
    constexpr int table=0x8100;
    Env env{0x100,0x200,[&](uint64_t addr, int32_t& v) {
        auto it=data.find(addr);
        if(it==data.end()) return false;
        v=it->second; return true;
    }};
    std::vector<Ins> code;
    auto emit=[&](K k, Op dst={}, Op src={}) -> Ins& {
        Ins i{}; i.pc=env.lo+code.size()*4; i.size=4;
        i.kind=k; i.dst=dst; i.src=src;
        code.push_back(i); return code.back();
    };
    emit(K::Cmp,reg(2),imm(3));
    for(int n=0;n<11;++n) emit(K::NoWrite).flagSafe=true;
    emit(K::Jcc,{},imm(80)).cc=7;
    emit(K::Mov,reg(0),reg(2));
    auto lea=code.size();
    emit(K::Lea,reg(1),rip(table-0x100-int(lea+1)*4));
    Op m{}; m.k=Op::Mem; m.base=1; m.index=0; m.scale=4;
    emit(K::Movsxd,reg(0),m);
    emit(K::Add,reg(0),reg(1));
    int adjacent=emit(K::JmpInd,{},reg(0)).pc+4;
    data={{table,adjacent-table},{table+4,0x180-table},{table+8,0x180-table},
          {table+12,0x190-table},{table+16,0x194-table}};
    auto check=[&]() {
        auto results=analyze(code,env);
        assert(results.size()==1);
        return results.front();
    };
    auto j=check();
    assert(j.why==Why::Resolved && j.entries==4 && j.targets.size()==3);
    assert(j.targets.front()==unsigned(adjacent) && j.targets.back()==0x190);
    data[table+4]=0x200-table;
    assert(check().targets.empty()); // target at exclusive upper limit
    data[table+4]=0x180-table;
    data.erase(table+8);
    j=check();
    assert(j.why==Why::NoBound && j.entries==2);
    // Base comes from another block. Only a unique table with a case
    // immediately after the indirect jump may be used.
    code[lea].kind=K::NoWrite;
    auto later=code.back().pc+16;
    emit(K::Lea,reg(1),rip(table-int(later+4))).pc=later;
    j=check();
    assert(j.why==Why::NoBound && j.entries==2 && j.targets[0]==unsigned(adjacent));
    data[table]=0x170-table;
    assert(check().targets.empty());
    data[table]=adjacent-table;
    constexpr int other=table+64;
    later+=4;
    emit(K::Lea,reg(1),rip(other-int(later+4))).pc=later;
    data[other]=adjacent-other;
    data[other+4]=0x188-other;
    assert(check().targets.empty()); // two matching candidates are ambiguous
    data.clear();
    assert(check().targets.empty());
}
