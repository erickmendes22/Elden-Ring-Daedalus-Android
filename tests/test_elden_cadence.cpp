// SPDX-License-Identifier: GPL-2.0-or-later
#include "elden_cpu_sync.h"
#include "elden_cadence.h"
#include <cassert>
using namespace EldenCpu;
int main(){
    Cadence h{};
    GeometryDelivery f;
    h.Begin(800,1);
    assert(!h.Early(96,true,512,0));
    h.start=10;h.busy=60;h.free=70;h.cost=4;
    h.Begin(800,114);
    assert(h.Early(96,true,384,0));
    assert(!h.Early(63,true,384,0)&&!h.Early(192,true,384,0));
    assert(!h.Early(96,false,384,0)&&!h.Early(96,true,383,0)&&!h.Early(96,true,384,1));
    assert(h.Early(72,false,0,0,480)&&!h.Early(72,false,0,0,448));
    for(unsigned early:{0,1})for(unsigned step:{12,36,96})
    for(unsigned q=0;q<=3;++q)for(unsigned first:{96,148,192,245}){
        f.Begin(800);h.advanced=early;
        for(unsigned g=step;g<800;g+=step){
            assert(!h.Probe(f,g,first,false));
            if(!h.Probe(f,g,first,true))continue;
            unsigned last=f.sent?f.last:first;
            if(h.Commit(f,g,q,g)){
                assert(g>=last+128&&g<=768&&q<=1&&f.sent<=2);
                if(q&&!early)assert(f.sent==2&&g>=640);
            }
        }
    }
    h.Begin(425,200);
    assert(!h.credit);
}
