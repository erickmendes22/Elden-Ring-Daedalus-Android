"""Execute the exact new x86-64 replacement bytes against guarded fixtures.
No proprietary executable or device measurements are needed in CI.
Optional local SELF argument verifies the signatures of the actual owned game.
"""
import ctypes as c
import hashlib
import mmap
from pathlib import Path
import re
import sys

root=Path(__file__).resolve().parents[1]
source=(root/'android/scripts/g2/game_app/PatchRecipe.java').read_text()
def writes(effect):
    src=source.split('        '+effect+'(',1)[1].split(')),',1)[0]+'))'
    return [(int(a,16),bytes.fromhex(o),bytes.fromhex(n)) for a,o,n in
            re.findall(r'new EldenWrite\(0x([a-fA-F0-9]+), "([a-f0-9]+)", "([a-f0-9]+)"\)',src)]
motion=writes('MOTION_BLUR_OFF')
reflection=writes('REFLECTION_FLAGS_OFF')
volumetric=writes('VOLUMETRIC_FLAGS_OFF')
water=writes('WATER_INTERACTION_OFF')
assert len(motion)==4 and len(reflection)==1 and len(volumetric)==1 and len(water)==1
# All effects and resolution/FPS writes must be disjoint in the 1.00 recipe.
allwrites=[]
for effect in ('DOF','BLOOM','SSAO','DECALS','DYNAMIC_SHADOWS','MESH_LOD','MOTION_BLUR_OFF','REFLECTION_FLAGS_OFF','VOLUMETRIC_FLAGS_OFF','WATER_INTERACTION_OFF'):
    allwrites+=writes(effect)
allwrites.append((0x01f04054,bytes.fromhex('e8979b1601'),bytes.fromhex('b800080000')))
for a,o,n in allwrites:
    assert len(o)==len(n)
    assert all(a+len(n)<=b or b+len(m)<=a or a==b for b,_,m in allwrites)
assert len(set(a for a,_,_ in allwrites))==len(allwrites)
if len(sys.argv)>1:
    b=Path(sys.argv[1]).read_bytes()
    assert hashlib.sha256(b).hexdigest()=='1c47e284f20b449ecccf46f00f2dbf8501f922d802a72aa2768a92fa036a94ae'
    for a,o,_ in allwrites: assert b[a-0x3e2e50:a-0x3e2e50+len(o)]==o,hex(a)
    # Verify original consumers: selected quality flag, transfer into the
    # volumetric view and the engine's existing disabled condition.
    evidence = {
        0x02d70cab: 'c5f810843190020000', # reflection record -> active config
        0x02d70cc5: 'c5f8118088000000',
        0x02e6fc51: '80b9880000000074b0', # native reflection gate
        0x02cb3c04: '80ba88000000007409', # texture fallback
        0x02d70d3c: 'c5fc10849130030000',
        0x02d70d45: 'c5fc1180a8000000',
        0x02d82e9e: '8a89a80000008888d2010000',
        0x02cb1c70: '4180bed2010000000f84af000000',
        0x02cb4ee2: '80b8d2010000007421', # fallback resource
        0x02d70ce2: '8a94111c0300008890a4000000', # water quality -> active config
        0x02d49f42: '80b8a4000000000f840d030000',
        0x02d4a797: '80b8a4000000000f84df030000',
    }
    for a,o in evidence.items():
        o=bytes.fromhex(o); assert b[a-0x3e2e50:a-0x3e2e50+len(o)]==o,hex(a)
    print('PASS original signatures, owned 1.00 SELF')
def code(body,restype,*types):
    # Writable during construction, then RX (not RWX).
    mem=mmap.mmap(-1,4096,prot=mmap.PROT_READ|mmap.PROT_WRITE)
    mem.write(body+b'\xc3')
    addr=c.addressof(c.c_char.from_buffer(mem))
    libc=c.CDLL(None)
    libc.mprotect.argtypes=[c.c_void_p,c.c_size_t,c.c_int]
    assert libc.mprotect(addr,4096,mmap.PROT_READ|mmap.PROT_EXEC)==0
    return mem,c.CFUNCTYPE(restype,*types)(addr)
# Execute the exact writes independently and in the same sequence.
# For the volumetric block R15 points 35 bytes into the output.
# Save R15 (callee saved); RDI continues to point at input.
for group, indices, src_indices, prefix, suffix in [
    (motion, (0,1,2,16), (0,1,2,3), bytes.fromhex('4889fa'), b''),
    (reflection, (0,), (0,), bytes.fromhex('4889fa'), b''),
    (volumetric, (0,), (0,), bytes.fromhex('41574c8d7e23'), bytes.fromhex('415f')),
    (water, (0,), (0,), bytes.fromhex('4889f84889f731c9'), b''),
]:
    for use in (False,True):
        m,fn=code(prefix+b''.join(new if use else old for _,old,new in group)+suffix,
                  None,c.c_void_p,c.c_void_p)
        for bits in range(1<<len(indices)):
            src=(c.c_ubyte*64)(*([0]*64))
            for j,k in enumerate(src_indices): src[k]=255 if bits&(1<<j) else 0
            dst=(c.c_ubyte*64)(*([0xaa]*64))
            fn(src,dst)
            for j,k in enumerate(indices): assert dst[k]==(0 if use else bool(bits&(1<<j)))
            assert all(dst[k]==0xaa for k in range(64) if k not in indices)
        m.close()
m,fn=code(bytes.fromhex('b800080000'),c.c_uint32)
assert fn()==2048
m.close()
print('PASS native motion/reflection/volumetric/water flags, guarded output, unchanged grass')
