from pathlib import Path
d=Path(__file__).resolve().parents[1]/'android/scripts/g2/game_app'
a=(d/'Launcher.java').read_text()
b=(d/'GameActivity.java').read_text()
names=['er_vrs119','er_direct118','er_paced134','er_rescue140','er_memo135',
       'er_overlap157','er_feed155','er_shader155','er_water155','er_tu155']
assert all(n not in a+b for n in names)
assert all(x in b for x in [
    'boolean sh155 = true;', 'boolean feed155 = baseGame;', 'boolean water155 = true;',
    'boolean tu155 = true;', 'boolean directCopy = true;', 'boolean paced134 = true;',
    'boolean overlap157 = baseGame && directCopy && paced134;',
    'boolean memo135 = true;', 'boolean rescue140 = paced134;', 'boolean vrs = true;'])
assert '"er_gpu_turbo", false' in a
assert 'BB_ELDEN_VRS=1' in a
assert 'BB_ELDEN_VRS_CUTOUT","0"' in b
print('PASS all 10 launcher preferences fixed, no force of GPU Turbo')
