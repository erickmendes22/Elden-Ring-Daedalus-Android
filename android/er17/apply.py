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
edit("er16_tiling.h","ER16 profile tiles=", "ER17 profile tiles=")
edit("package.py","ER16 profile tiles=", "ER17 profile tiles=")
edit("package.py",'packageVersion="ER16-profile"', 'packageVersion="ER17"')
edit("package.py","ER16 Profile G8","ER17 A7xx")
edit("package.py","Diagnostic for Daedalus 0.2.33. Mesa da3f9ea A8xx ER15 + exact tile reuse with per-thread counters. No performance target certified.",
     "Daedalus 0.1.1. Mesa da3f9ea. Exact GMEM and VSC layout reuse for A7xx. Profile counters enabled.")
edit("package.py","ER16-profile.zip","ER17_A7XX.zip")
