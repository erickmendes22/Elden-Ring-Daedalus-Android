#!/usr/bin/env bash
# Reuse ER163 APK; replace only the renderer containing the touch-routing fix.
set -euo pipefail
BASE=$(realpath "$1")
GPU=$(realpath "$2")
DIST=$(realpath -m "$3")
BT="$SDK/build-tools/35.0.1"
CERT=dee7320b7a2dcb0cba5048736456efbd9076f2f369a4d7bce91c3f94eaf318b1
printf '%s  %s\n' db2edce517967669bedae3dfef3b4aa17054d0f6e603214dfa38bb24604b0cce "$BASE" | sha256sum -c -
"$BT/apksigner" verify --print-certs "$BASE" | grep -F "Signer #1 certificate SHA-256 digest: $CERT"
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
mkdir -p "$DIST"
"$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip" -o "$W/libbbgpu.so" "$GPU"
python3 - "$BASE" "$W/libbbgpu.so" "$W/repacked.apk" <<'PY_REPACK'
import sys, zipfile
from pathlib import Path
target='lib/arm64-v8a/libbbgpu.so'
def signing(n):
    n=n.upper()
    return n=='META-INF/MANIFEST.MF' or (n.startswith('META-INF/') and n.endswith(('.SF','.RSA','.DSA','.EC')))
gpu=Path(sys.argv[2]).read_bytes()
with zipfile.ZipFile(sys.argv[1]) as src, zipfile.ZipFile(sys.argv[3],'w') as dst:
    assert gpu!=src.read(target)
    assert gpu[:4]==b'\x7fELF' and int.from_bytes(gpu[18:20],'little')==183
    for info in src.infolist():
        if not signing(info.filename):
            dst.writestr(info,gpu if info.filename==target else src.read(info.filename))
PY_REPACK
"$BT/zipalign" -f -P 16 4 "$W/repacked.apk" "$W/aligned.apk"
APK="$DIST/Elden-Ring-Daedalus-0.1.1-saida-corrigida.apk"
"$BT/apksigner" sign --ks "$KEYSTORE" --ks-pass "$KEYSTORE_PASS" --out "$APK" "$W/aligned.apk"
"$BT/apksigner" verify --verbose --print-certs "$APK" > "$DIST/signature.txt"
grep -F "Signer #1 certificate SHA-256 digest: $CERT" "$DIST/signature.txt"
"$BT/aapt2" dump badging "$APK" > "$DIST/package.txt"
grep -F "package: name='com.daedalus.eldenring' versionCode='111126' versionName='0.1.1'" "$DIST/package.txt"
"$BT/zipalign" -c -P 16 4 "$APK"
python3 - "$BASE" "$APK" <<'PY_VERIFY' > "$DIST/reuse-verification.txt"
import sys,zipfile,hashlib
target='lib/arm64-v8a/libbbgpu.so'
def signing(n):
    n=n.upper()
    return n=='META-INF/MANIFEST.MF' or (n.startswith('META-INF/') and n.endswith(('.SF','.RSA','.DSA','.EC')))
with zipfile.ZipFile(sys.argv[1]) as base,zipfile.ZipFile(sys.argv[2]) as fixed:
    assert {n for n in base.namelist() if not signing(n)}=={n for n in fixed.namelist() if not signing(n)}
    changed=[n for n in base.namelist() if not signing(n) and base.read(n)!=fixed.read(n)]
    assert changed==[target], changed
    assert fixed.testzip() is None
    print('PASS only libbbgpu.so changed; Java driver fix and all other payload preserved')
    for n in fixed.namelist():
        if n.startswith('lib/') or n.startswith('assets/drivers/'):
            print(hashlib.sha256(fixed.read(n)).hexdigest(),n)
PY_VERIFY
cat "$DIST/reuse-verification.txt"
python3 tests/test_elden_bundled_driver.py "$APK"
git rev-parse HEAD > "$DIST/source-commit.txt"
(cd "$DIST"; sha256sum "$(basename "$APK")" > SHA256SUMS)
