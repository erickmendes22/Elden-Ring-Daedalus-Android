// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "shader_recompiler/elden_spirv151_opt.h"
#include <array>

namespace Shader::EldenNativeCoord152 {
inline bool Enabled() {
    static const bool enabled = [] {
        const char* v = std::getenv("BB_ER152_NATIVE_FRAGCOORD");
        return v && v[0]=='1' && v[1]=='\0';
    }();
    return enabled;
}

// Requires the renderer to keep AuxData::scene_size == 0 for EVERY draw.
// The guest selects its own render resolution and Android presents it.
// Match only the translator's exact FragCoord scale idiom; do not alter
// shader-supplied divisions or any NoContraction decoration.
inline std::vector<uint32_t> Fold(std::span<const uint32_t> spv, unsigned* hits=nullptr) {
    using namespace EldenSpirv151;
    if (!HasValidStream(spv)) return {};
    struct I { size_t off; unsigned op,wc; };
    std::vector<I> ins;
    std::unordered_map<uint32_t,uint32_t> constants, pointers, variables, float_one;
    std::unordered_set<uint32_t> frag, scene_struct, decorated, u32types, f32types;
    for(size_t i=5;i<spv.size();) {
        unsigned wc=spv[i]>>16, op=spv[i]&65535u;
        ins.push_back({i,op,wc});
        const auto* w=spv.data()+i;
        if(op==21 && wc==4 && w[2]==32 && w[3]==0) u32types.insert(w[1]);
        if(op==22 && wc==3 && w[2]==32) f32types.insert(w[1]);
        if(op==43 && wc==4 && u32types.contains(w[1])) constants[w[2]]=w[3];
        if(op==43 && wc==4 && f32types.contains(w[1]) && w[3]==0x3f800000u)float_one.try_emplace(w[1],w[2]);
        if(op==32 && wc==4 && w[2]==9) pointers[w[1]]=w[3]; // PushConstant
        if(op==59 && wc==4 && w[3]==9) variables[w[2]]=w[1];
        if(op==71 && wc==4 && w[2]==11 && w[3]==15) frag.insert(w[1]); // FragCoord
        if(op==71 && wc>=3) decorated.insert(w[1]);
        if(op==72 && wc==5 && w[2]==12 && w[3]==35 && w[4]==124) scene_struct.insert(w[1]);
        if(op==74 || op==75) return {}; // unhandled decoration groups
        i+=wc;
    }
    auto c=[&](uint32_t id,uint32_t value){auto it=constants.find(id);return it!=constants.end()&&it->second==value;};
    auto pc=[&](uint32_t id){auto v=variables.find(id);if(v==variables.end())return false;auto p=pointers.find(v->second);return p!=pointers.end()&&scene_struct.contains(p->second);};
    // AccessChain, Load, AccessChain, Load, dimension, IEqual, Select,
    // ConvertUToF, ConvertUToF, FDiv, FMul. All dependencies are checked.
    constexpr std::array<unsigned,11> ops{65,61,65,61,0,170,169,112,112,136,133};
    constexpr std::array<unsigned,11> len{5,4,5,4,5,5,6,4,4,5,5};
    std::unordered_map<size_t,uint32_t> replace;
    std::unordered_set<size_t> remove;
    unsigned matched=0;
    for(size_t j=0;j+ops.size()<=ins.size();j++){
        bool ok=true;
        for(size_t k=0;k<ops.size();k++) if((ops[k]&&ins[j+k].op!=ops[k])||ins[j+k].wc!=len[k]){ok=false;break;}
        if(!ok)continue;
        auto w=[&](size_t k){return spv.data()+ins[j+k].off;};
        const auto *a=w(0),*b=w(1),*d=w(2),*e=w(3),*f=w(4),*g=w(5),*h=w(6),*i=w(7),*k=w(8),*l=w(9),*m=w(10);
        const bool x=c(a[4],0), y=c(a[4],1);
        if(!frag.contains(a[3])||(!x&&!y)||b[3]!=a[2]||!f32types.contains(b[1])||
           !pc(d[3])||!c(d[4],12)||e[3]!=d[2]||!u32types.contains(e[1]))continue;
        if(ins[j+4].op!=(x?199u:194u)||f[3]!=e[2]||!c(f[4],x?65535u:16u)||f[1]!=e[1])continue;
        if(g[3]!=f[2]||!c(g[4],0)||h[3]!=g[2]||!c(h[4],x?1920u:1080u)||h[5]!=f[2]||h[1]!=e[1])continue;
        if(i[3]!=h[4]||k[3]!=h[2]||i[1]!=b[1]||k[1]!=b[1]||l[1]!=b[1]||l[3]!=i[2]||l[4]!=k[2]||
           m[1]!=b[1]||m[3]!=b[2]||m[4]!=l[2]||decorated.contains(m[2]))continue;
        ++matched;
        replace.emplace(ins[j+10].off,b[2]);
        // The matched ratio itself is also exactly 1.0 (both operands are
        // the same positive, exactly representable native integer). If DCE
        // cannot prove a slice dead, still eliminate its expensive division.
        if(!decorated.contains(l[2])&&float_one.contains(l[1]))
            replace.emplace(ins[j+9].off,float_one.at(l[1]));
        // Remove the dead, side-effect-free push-constant arithmetic only if
        // no result ID is mentioned outside this exact idiom. Literal collisions
        // conservatively keep the slice; no arbitrary operand rewriting.
        std::unordered_set<uint32_t> dead;
        for(size_t q=2;q<=9;q++)dead.insert(w(q)[2]);
        bool escape=false;
        for(size_t q=0;q<ins.size()&&!escape;q++){
            if(q>=j+2&&q<=j+10)continue;
            const auto* z=spv.data()+ins[q].off;
            for(size_t k2=1;k2<ins[q].wc;k2++)if(dead.contains(z[k2])){escape=true;break;}
        }
        if(!escape)for(size_t q=2;q<=9;q++)remove.insert(ins[j+q].off);
    }
    if(replace.empty())return {};
    std::vector<uint32_t> out(spv.begin(),spv.begin()+5);out.reserve(spv.size());
    for(const auto& in:ins){if(remove.contains(in.off))continue;const auto* p=spv.data()+in.off;
        if(auto it=replace.find(in.off);it!=replace.end())out.insert(out.end(),{(4u<<16)|83u,p[1],p[2],it->second});
        else out.insert(out.end(),p,p+in.wc);
    }
    if(hits)*hits=matched;
    return out;
}
}
