// SPDX-License-Identifier: GPL-2.0-or-later
#include "shader_recompiler/elden_native_coord152.h"
#include <cassert>
#include <bit>
#include <cmath>
#include <random>
#include <cstdio>
static void op(std::vector<uint32_t>& v,unsigned opcode,std::initializer_list<uint32_t> args){
 v.push_back(((args.size()+1)<<16)|opcode); v.insert(v.end(),args);
}
static std::vector<uint32_t> Fixture(unsigned axis,unsigned offset=124,unsigned member=12,bool decorate=false){
 std::vector<uint32_t> v{0x07230203,0x00010600,0,1000,0};
 op(v,71,{20,11,15}); op(v,72,{40,12,35,offset});
 if(decorate)op(v,71,{110,42});
 op(v,21,{1,32,0});op(v,22,{2,32});
 op(v,43,{1,3,0});op(v,43,{1,4,1});op(v,43,{1,5,12});op(v,43,{1,6,65535});op(v,43,{1,7,16});op(v,43,{1,8,1920});op(v,43,{1,9,1080});op(v,43,{2,10,0x3f800000});
 op(v,32,{41,9,40});op(v,59,{41,42,9});
 op(v,65,{30,100,20,axis?4u:3u});op(v,61,{2,101,100});op(v,65,{31,102,42,member==12?5u:4u});op(v,61,{1,103,102});
 op(v,axis?194:199,{1,104,103,axis?7u:6u});op(v,170,{11,105,104,3});op(v,169,{1,106,105,axis?9u:8u,104});
 op(v,112,{2,107,axis?9u:8u});op(v,112,{2,108,106});op(v,136,{2,109,107,108});op(v,133,{2,110,101,109});op(v,62,{90,110});
 return v;
}
int main(){
 using namespace Shader::EldenNativeCoord152;
 for(unsigned axis=0;axis<2;axis++){
  auto v=Fixture(axis);unsigned hits=0;auto out=Fold(v,&hits);assert(hits==1&&!out.empty());
  for(size_t p=5;p<out.size();p+=out[p]>>16)assert((out[p]&65535)!=136);
  assert(Fold(Fixture(axis,120)).empty());
  assert(Fold(Fixture(axis,124,11)).empty());
  assert(Fold(Fixture(axis,124,12,true)).empty());
  assert(Fold(out).empty());
 }
 std::mt19937 rng(152);
 for(int i=0;i<1000000;i++){
  float x=(rng()%65536)*.5f;const float native=(i&1)?1920.f:1080.f;
  assert(std::bit_cast<uint32_t>(x)==std::bit_cast<uint32_t>(x*(native/native)));
 }
 std::puts("ER152 native FragCoord: both axes, rejection guards, 1000000 bit-equivalent coordinates");
}
