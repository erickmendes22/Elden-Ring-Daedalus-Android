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
assert 'er("On","Ligado"),er("Off","Desligado")' in a
assert a.count('erPatch(')==6  # exactly five visible groups plus helper
assert 'for(PatchRecipe.EldenEffect patch:patches)e.putBoolean(patch.preference,off)' in a
assert 'disabled==0?0:disabled==patches.length?1:-1' in a
assert 'er("Grass density","Densidade da grama")' in a
assert 'captureShaders' not in a and 'er_capture118' not in a
overlay=(d.parents[3]/'gpu/shim/bbport_overlay_android.cpp').read_text()
assert 'DrawerRow("Capture shaders"' not in overlay
assert 'DrawerRow("Return to main menu"' in overlay
assert 'runtime_mobile_action(3)' in overlay and 'runtime_mobile_action(1)' in overlay
assert 'action==3 ? "returnToLauncher"' in (d.parents[3]/'src/probe.c').read_text()
assert 'i.putExtra("return_launcher",true)' in b and '? Launcher.class : GameActivity.class' in b
assert 'boolean needsSetup=!access || problem!=null;' in a
assert 'setupPermission.setVisibility(access?View.GONE:View.VISIBLE)' in a
assert 'setupGame.setVisibility(access?View.VISIBLE:View.GONE)' in a
assert 'setupInstall=primaryButton(setupGame,er("Install PKG","Instalar PKG"),v->installPkg(0))' in a
assert 'setupFolder=button(setupGame,er("Choose folder","Escolher pasta"),v->chooseGameFolder())' in a
assert '"TURNIP ELDEN RING"' in a
assert 'name=EldenDriver.bundledDirectory(fallbackName' in a
assert 'bundled && !name.equals(fallbackName)' not in a
assert (d.parents[2]/'ELDEN_RING_VERSION').read_text().strip()=='0.1.1'
assert int((d.parents[2]/'ELDEN_RING_VERSION_CODE').read_text())>111125
print('PASS five grouped patches, grass, setup flow, return/exit, no capture UI, driver label and monotonic version')
