// SPDX-License-Identifier: GPL-2.0-or-later
#include "video_core/renderer_vulkan/elden_capture_spv.h"
#include <cassert>
#include <cstring>
#include <thread>
using namespace Vulkan::CaptureSpv;
int main(){
    Modules m;
    Words data(131,0x11223344);
    data[0]=0x07230203;
    auto add=[&] { for(unsigned n=0;n<200;n++) m.Remember({7,11},data); };
    std::thread t(add);
    add();
    t.join();
    m.Remember({0,11},data);
    m.Remember({7,12},{});
    assert(m.bytes==data.size()*4);
    auto f=std::tmpfile();
    assert(f && m.Write(f,{7,11}));
    assert(!m.Write(f,{7,12}));
    std::rewind(f);
    char line[540];
    assert(std::fgets(line,sizeof(line),f));
    assert(!std::strcmp(line,"SPV1 0000000000000007 000000000000000b 131\n"));
    for(auto word:data){
        unsigned got;
        assert(std::fscanf(f,"%8x",&got)==1 && got==word);
    }
    assert(std::fgetc(f)=='\n' && std::fgets(line,sizeof(line),f));
    assert(!std::strcmp(line,"SPV1 0000000000000007 000000000000000c 0\n"));
    std::fclose(f);
}
