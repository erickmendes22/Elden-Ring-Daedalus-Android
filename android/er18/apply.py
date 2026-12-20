"""Specialize the pinned profile in a disposable checkout. ER16 stays intact."""
from pathlib import Path
import sys
root = Path(sys.argv[1])
def edit(name, old, new):
    path = root/name
    data = path.read_text()
    if data.count(old) != 1:
        raise ValueError((name, old))
    path.write_text(data.replace(old,new))

edit("er16-tiling.patch","info->chip != A8XX","info->chip != A7XX")
edit("test_er16_tiles.py","A8XX=8","A7XX=7,A8XX=8")
edit("test_er16_tiles.py","{8,32,16416","{7,32,16416")
edit("test_er16_tiles.py","c.info.chip=7","c.info.chip=8")
edit("er16_tiling.h","ER16 profile tiles=", "ER18 profile tiles=")
edit("package.py","ER16 profile tiles=", "ER18 profile tiles=")
edit("package.py",'packageVersion="ER16-profile"', 'packageVersion="ER18"')
edit("package.py","ER16 Profile G8","ER18 A7XX")
edit("package.py","Diagnostic for Daedalus 0.2.33. Mesa da3f9ea A8xx ER15 + exact tile reuse with per-thread counters. No performance target certified.",
     "Daedalus 0.1.3. Mesa da3f9ea. Exact GMEM and VSC layout reuse for A7xx. Profile counters enabled.")
edit("package.py","ER16-profile.zip","ER18_A7XX.zip")
# Reduce collisions between power-of-two pixel budgets. All fields still
# compare exactly. High-entropy workloads periodically retry after backoff.
edit("er16_tiling.h","(h ^ (h >> 11) ^ (h >> 22)) & 31",
     "(h ^ (full_pixels >> 12) ^ (full_pixels >> 17) ^ ((avoid_pixels >> 10) << 1) ^ (align_w >> 2) ^ (width >> 8) ^ (height >> 8)) & 31")
edit("er16-tiling.patch","@@ -545,6 +554,45 @@","@@ -545,6 +554,56 @@")
edit("er16-tiling.patch","+   if (cache.get(key, fb->tiling)) {", """+   static thread_local unsigned misses, bypass;
+   if (bypass) {
+      --bypass;
+      tu_framebuffer_init_tiling_config_uncached(fb, device, pass);
+      return;
+   }
+   if (cache.get(key, fb->tiling)) {
+      misses = 0;""")
edit("er16-tiling.patch","+   // Runtime debug flags", """+   if (++misses >= 24) {
+      misses = 0;
+      bypass = 509;
+   }
+   // Runtime debug flags""")
edit("package.py",'    assert z.testzip() is None\n    assert set(z.namelist())', '''    assert z.testzip() is None
    entry = json.loads(z.read("meta.json"))
    assert entry["name"].replace(" ", "_") + ".zip" == target.name
    assert entry["packageVersion"] == "ER18"
    assert entry["libraryName"] == "libvulkan_freedreno.so"
    assert set(z.namelist())''')

(root/"er18_gmem.py").write_text("from pathlib import Path\nimport textwrap\np=Path('src/freedreno/vulkan/tu_pass.cc')\ns=p.read_text()\na=s.index('   for (enum tu_gmem_layout layout =',s.index('tu_render_pass_gmem_config('))\nb=s.index('      /* log2(gmem_align',a)\nc=s.index('      /* TODO: this algorithm',b)\nassert s[a:c].count('cpp_total')==3\n# Attachment lifetimes, alignments and bytes per pixel are invariant.\n# The CCU layout has a separate budget and must still assign its own offsets.\nplan=textwrap.indent(textwrap.dedent(s[b:c]),'   ').replace('cpp_total','plan_cpp')\ns=s[:a]+'   // ER18: construct the attachment plan once for both CCU layouts.\\n'+plan+s[a:b]+'      uint32_t cpp_total = plan_cpp;\\n'+s[c:]\np.write_text(s)\n")
hook = '    git apply "$BOOST_ROOT/er16-tiling.patch"'
edit("build.sh", hook, hook + '\n    python3 -B "$BOOST_ROOT/er18_gmem.py"')

# ER18 only. Reuse the vertex pass and cache-key bit from the pinned compiler.
# Mirror the complete single-sample gate without enabling A8xx fragment paths.
(root / "er18_vertex.py").write_text('''from pathlib import Path
p = Path("src/freedreno/vulkan/tu_pipeline.cc")
s = p.read_text()
start = "      if (builder->device->physical_device->info->chip == 8 &&"
stop = "         fs.er6_single = true;"
if s.count(start) != 1 or s.count(stop) != 1:
    raise ValueError("unexpected ER18 pipeline guard")
a = s.index(start)
b = s.index(stop, a)
guard = s[a:b].replace("->chip == 8 &&", "->chip == 7 && chip_id == 0x43051401 &&")
if "vk_render_pass_state_has_attachment_info" not in guard or "VK_SAMPLE_COUNT_1_BIT" not in guard:
    raise ValueError("incomplete ER18 pipeline guard")
vertex = """         const unsigned n = g.rp->color_attachment_count;
         const bool shadow = n == 0 &&
            g.rp->depth_attachment_format == VK_FORMAT_D16_UNORM;
         const bool geometry = n >= 3 && n <= 8 && g.cal &&
            !BITSET_TEST(g.dynamic, MESA_VK_DYNAMIC_COLOR_ATTACHMENT_MAP) &&
            vk_color_attachment_location_state_is_identity(g.cal);
         keys[MESA_SHADER_VERTEX].er11_vertex_opt =
            (shadow || geometry) && stage_infos[MESA_SHADER_VERTEX] &&
            !stage_infos[MESA_SHADER_TESS_CTRL] &&
            !stage_infos[MESA_SHADER_TESS_EVAL] &&
            !stage_infos[MESA_SHADER_GEOMETRY];
      }
"""
p.write_text(s[:a] + guard + vertex + s[a:])
''')
edit("build.sh", hook, hook + '\n    python3 -B "$BOOST_ROOT/er18_vertex.py"')
