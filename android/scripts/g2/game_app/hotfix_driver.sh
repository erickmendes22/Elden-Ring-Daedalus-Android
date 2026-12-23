#!/usr/bin/env bash
# Java-only repair of the previously signed ER162 APK. Native code, resources,
# versionName and versionCode are preserved byte-for-byte.
set -euo pipefail
HERE=$(cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(cd "$HERE/../../../.." && pwd)
BASE=$(realpath "$1")
DIST=$(realpath -m "$2")
SDK=${SDK:?Android SDK required}
BT="$SDK/build-tools/35.0.1"
JAR="$SDK/platforms/android-35/android.jar"
KEYSTORE=${KEYSTORE:?Signing key required}
KEYSTORE_PASS=${KEYSTORE_PASS:?Signing password required}
EXPECTED_CERT=dee7320b7a2dcb0cba5048736456efbd9076f2f369a4d7bce91c3f94eaf318b1
printf '%s  %s\n' 12889342de84c261213682ac744873ea172da90ff1bbeaeb9ad36c07b9efc651 "$BASE" | sha256sum -c -
test "$(cat "$ROOT/android/ELDEN_RING_VERSION")" = 0.1.1
test "$(cat "$ROOT/android/ELDEN_RING_VERSION_CODE")" = 111126
"$BT/apksigner" verify --verbose --print-certs "$BASE" | grep -F "Signer #1 certificate SHA-256 digest: $EXPECTED_CERT"
"$BT/aapt2" dump badging "$BASE" | grep -F "versionCode='111126' versionName='0.1.1'"
python3 "$ROOT/tests/test_elden_bundled_driver.py" "$BASE"
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
mkdir -p "$W/classes" "$DIST"
# Only SDL's Java wrapper sources are needed. Use the exact release in android_deps.sh.
git clone --quiet --depth 1 --branch release-3.4.18 https://github.com/libsdl-org/SDL.git "$W/sdl"
SDLJAVA="$W/sdl/android-project/app/src/main/java"
javac -nowarn -source 11 -target 11 -classpath "$JAR" -d "$W/classes" \
    $(find "$SDLJAVA" -name '*.java') \
    "$HERE"/{AppLanguage,EldenDriver,EldenFiles,EldenGrass,EldenPackage,ExpeditionIcon,GameActivity,GameLanguage,Launcher,LogExport,ShaderZip,PatchRecipe,PkgInstaller,UpscalePreset}.java
"$BT/d8" --release --min-api 33 --lib "$JAR" --output "$W" $(find "$W/classes" -name '*.class')
test -f "$W/classes.dex"
python3 - "$BASE" "$W/classes.dex" "$W/repacked.apk" <<'PY_REPACK'
import sys, zipfile
from pathlib import Path
with zipfile.ZipFile(sys.argv[1]) as src, zipfile.ZipFile(sys.argv[3], 'w') as dst:
    assert [n for n in src.namelist() if n.endswith('.dex')]==['classes.dex']
    # Remove only old signing records; V3's signing block is outside ZIP members.
    def signing_entry(name):
        n=name.upper()
        return n=='META-INF/MANIFEST.MF' or (n.startswith('META-INF/') and n.endswith(('.SF','.RSA','.DSA','.EC')))
    dex=Path(sys.argv[2]).read_bytes()
    assert dex != src.read('classes.dex')
    for info in src.infolist():
        if signing_entry(info.filename):
            continue
        dst.writestr(info, dex if info.filename=='classes.dex' else src.read(info.filename))
PY_REPACK
"$BT/zipalign" -f -P 16 4 "$W/repacked.apk" "$W/aligned.apk"
APK="$DIST/Elden-Ring-Daedalus-0.1.1-corrigido.apk"
"$BT/apksigner" sign --ks "$KEYSTORE" --ks-pass "$KEYSTORE_PASS" --out "$APK" "$W/aligned.apk"
"$BT/apksigner" verify --verbose --print-certs "$APK" > "$DIST/signature.txt"
grep -F "Signer #1 certificate SHA-256 digest: $EXPECTED_CERT" "$DIST/signature.txt"
"$BT/aapt2" dump badging "$APK" > "$DIST/package.txt"
grep -F "package: name='com.daedalus.eldenring' versionCode='111126' versionName='0.1.1'" "$DIST/package.txt"
"$BT/zipalign" -c -P 16 4 "$APK"
python3 - "$BASE" "$APK" <<'PY_VERIFY' > "$DIST/reuse-verification.txt"
import hashlib, sys, zipfile
with zipfile.ZipFile(sys.argv[1]) as base, zipfile.ZipFile(sys.argv[2]) as hotfix:
    def signing_entry(name):
        n=name.upper()
        return n=='META-INF/MANIFEST.MF' or (n.startswith('META-INF/') and n.endswith(('.SF','.RSA','.DSA','.EC')))
    assert {n for n in base.namelist() if not signing_entry(n)}=={n for n in hotfix.namelist() if not signing_entry(n)}
    assert base.read('classes.dex')!=hotfix.read('classes.dex')
    for name in base.namelist():
        if name=='classes.dex' or signing_entry(name):
            continue
        assert base.read(name)==hotfix.read(name), name
        if name.startswith('lib/') or name.startswith('assets/drivers/'):
            print(hashlib.sha256(hotfix.read(name)).hexdigest(), name)
    assert hotfix.testzip() is None
    print('PASS all APK payload entries except classes.dex are byte-identical; manifest and driver preserved')
PY_VERIFY
cat "$DIST/reuse-verification.txt"
python3 "$ROOT/tests/test_elden_bundled_driver.py" "$APK"
git -C "$ROOT" rev-parse HEAD > "$DIST/source-commit.txt"
(cd "$DIST"; sha256sum "$(basename "$APK")" > SHA256SUMS)
