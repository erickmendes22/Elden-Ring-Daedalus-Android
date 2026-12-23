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

recipe=(d/'PatchRecipe.java').read_text()
assert 'VOLUMETRIC_FLAGS_OFF' not in a+recipe
assert 'elden_patch_volumetric_flags_off' not in a+recipe
assert '0x01d06613' not in recipe
assert 'experimental)' not in a+recipe
assert 'prefs.getBoolean(patch.preference,false),off->prefs.edit().putBoolean(patch.preference,off).apply()' in a
assert 'er("On","Ligado"),er("Off","Desligado")' in a
assert a.count('erPatch(')==9  # eight independent effect rows plus the helper definition
overlay=(d.parents[3]/'gpu/shim/bbport_overlay_android.cpp').read_text()
assert overlay.index('Section("Diagnostics")') < overlay.index('DrawerRow("Capture shaders"')
print('PASS removed volumetric patch and compact effect rows; capture grouped with diagnostics')
