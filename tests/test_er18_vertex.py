"""Compile the ER18 A750 selector from a patched Mesa checkout, without Android."""
from pathlib import Path
import subprocess
import sys
import tempfile

source = (Path(sys.argv[1]) / "src/freedreno/vulkan/tu_pipeline.cc").read_text()
start = source.index("      if (builder->device->physical_device->info->chip == 7 && chip_id == 0x43051401")
end = source.index("      if (builder->device->physical_device->info->chip == 8 &&", start)
selector = source[start:end]
assert selector.count("keys[") == 1
assert "fs.er6_" not in selector
code = r"""
#include <cassert>
#include <cstdio>
enum { MESA_SHADER_VERTEX, MESA_SHADER_FRAGMENT, MESA_SHADER_TESS_CTRL,
       MESA_SHADER_TESS_EVAL, MESA_SHADER_GEOMETRY };
enum { MESA_VK_DYNAMIC_MS_RASTERIZATION_SAMPLES, MESA_VK_DYNAMIC_MS_SAMPLE_LOCATIONS_ENABLE,
       MESA_VK_DYNAMIC_MS_ALPHA_TO_COVERAGE_ENABLE, MESA_VK_DYNAMIC_FSR,
       MESA_VK_DYNAMIC_COLOR_ATTACHMENT_MAP };
constexpr int VK_GRAPHICS_PIPELINE_LIBRARY_FRAGMENT_OUTPUT_INTERFACE_BIT_EXT=1,
    VK_PIPELINE_CREATE_2_LIBRARY_BIT_KHR=1, VK_SAMPLE_COUNT_1_BIT=1, VK_FORMAT_D16_UNORM=124;
#define BITSET_TEST(v,n) ((v) & (1u<<(n)))
struct Info { int chip; };
struct Pdev { Info* info; };
struct Device { Pdev* physical_device; };
struct Builder { Device* device; int num_libraries,state,create_flags,rasterizer_discard,fragment_density_map; };
struct RP { unsigned color_attachment_count; int depth_attachment_format; bool known; };
struct MS { int rasterization_samples,alpha_to_coverage_enable,sample_locations_enable; };
struct State { MS* ms;RP* rp;bool* cal;bool* fsr;unsigned dynamic; };
struct Key { bool er11_vertex_opt=false,custom_resolve=false,emulate_alpha_to_coverage=false; };
bool vk_render_pass_state_has_attachment_info(RP* r){return r->known;}
bool vk_color_attachment_location_state_is_identity(bool* p){return *p;}
bool vk_fragment_shading_rate_is_disabled(bool* p){return *p;}
int main(){
 unsigned checked=0;
 for(unsigned chip:{0x43051401u,0x44050a31u,0x43050a01u})
 for(int family:{7,8}) for(unsigned n=0;n<=9;n++)
 for(unsigned stages=0;stages<32;stages++) for(unsigned dynamic=0;dynamic<32;dynamic++)
 for(unsigned failure=0;failure<17;failure++){
   Info info{family}; Pdev pd{&info}; Device dev{&pd};
   Builder b{&dev,failure==1,failure!=2,failure==3,failure==4,failure==5};
   Builder* builder=&b;
   unsigned chip_id=chip;
   bool stage_infos[5];for(int k=0;k<5;k++)stage_infos[k]=stages&(1u<<k);
   RP rp{n,failure==6?0:124,failure!=7};
   MS ms{failure==8?4:1,failure==9,failure==10};
   bool identity=failure!=11,disabled=failure!=12;
   State g{failure==13?nullptr:&ms,failure==14?nullptr:&rp,&identity,&disabled,dynamic};
   Key keys[5]{};auto& fs=keys[1];
   fs.custom_resolve=failure==15;fs.emulate_alpha_to_coverage=failure==16;
   SELECTOR
   bool d16=n==0&&failure!=6;
   bool color=n>=3&&n<=8&&failure!=11&&dynamic==0;
   bool ok=family==7&&chip==0x43051401u&&stages==3&&!(dynamic&15)&&
           (failure==0||failure==6||failure==11)&&(d16||color);
   assert(keys[0].er11_vertex_opt==ok);
   ++checked;
 }
 printf("PASS %u pipeline combinations\n",checked);
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / 'check'
    subprocess.run(['g++', '-O2', '-std=c++17', '-include', 'initializer_list',
                    '-x', 'c++', '-', '-o', str(exe)],
                   input=code.replace("SELECTOR", selector), text=True, check=True)
    subprocess.run([str(exe)], check=True)
