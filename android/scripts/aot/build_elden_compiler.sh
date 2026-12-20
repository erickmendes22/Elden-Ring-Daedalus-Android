#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Build bb-recomp and its runtime helpers as one unit. No game inputs.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
dest=$1
export BB_NDK=${NDK:?} BB_JOBS=${BB_JOBS:-4} BB_RECOMP_VERSION=1.3.0-elden2
key=$(cd "$here"; sha256sum build_elden_compiler.sh patch_elden.py elden_masked.h elden_tables.patch ../../../tests/test_elden_jump_tables.cpp ../../../tests/test_elden_pcmp.cpp "$BB_NDK/source.properties" | sha256sum | cut -d' ' -f1)
if [[ -f $dest/key && $(cat "$dest/key") == "$key" ]] &&
    (cd "$dest" && sha256sum -c checksums); then exit 0; fi
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT
cd "$build"
fetch() { curl -fsSL --retry 4 --connect-timeout 30 "$1" -o "$2"; }
pin=6ebb33b0c729a3942fddaa03965360c699d7d900
git init -q
git fetch -q --depth=1 https://github.com/ducvd89/Bloodborne-android-rebuild-tool.git "$pin"
git checkout -q --detach "$pin"
base=https://raw.githubusercontent.com/erickmendes22/tlou-remastered-android/5f1c98163a3bb159ad32a451136d1e71283d362b/android/aot
for f in patch_recompiler_tso.py patch_recompiler_vpcmpistrx.py bbr_vpcmpistrx.c; do fetch "$base/$f" "$f"; done
sha256sum -c - <<'HASH'
ecb34b5f88a12a677d994d5317ad92d01511c406b0ac96507a838ebf473aa78c  patch_recompiler_tso.py
f122c500ae3247859f1aa9eeef666f79577d29495d199d85baf94391fe6f894f  patch_recompiler_vpcmpistrx.py
ced6df7f26c4ad488f1380f8dadf6b44fe240812fdf74a92a790edb891b7824d  bbr_vpcmpistrx.c
HASH
python3 patch_recompiler_tso.py .
python3 patch_recompiler_vpcmpistrx.py .
python3 "$here/patch_elden.py" .
git apply "$here/elden_tables.patch"
g++ -O2 -std=c++20 -Isrc "$here/../../../tests/test_elden_jump_tables.cpp" src/jumptable.cpp -o test-tables
./test-tables
cc -O2 -ffp-contract=off -c helpers/bbr_x87_all.c -o helpers.o
g++ -O2 -std=c++17 -msse4.2 "$here/../../../tests/test_elden_pcmp.cpp" helpers.o -lm -o test-compare
./test-compare

export BB_X86_DEPS=$PWD/.local-deps BB_FEX_TREE=$PWD/out/recomp-fex
bash fetch-fex.sh
mkdir -p .local-deps/{llvm/{x,src},deps/dl,mimalloc}
cd .local-deps
url=https://github.com/llvm/llvm-project/releases/download/llvmorg-23.1.3
fetch "$url/LLVM-23.1.3-Linux-X64.tar.zst" tools.zst
fetch "$url/llvm-project-23.1.3.src.tar.xz" source.xz
sha256sum -c - <<'HASH'
14d2f701eb68fb799001bdea6231048f3990690fa2f406d563555ff8f744daba  tools.zst
c44186a7762ed28954be72e5ff6df9808e0779d4f1bf014ecc4e7e211d31ee34  source.xz
HASH
zstd -d --long=31 -c tools.zst | tar -x -C llvm/x --exclude='*.a' --exclude='*/include' --exclude='*/share'
tar -xf source.xz -C llvm/src
rm tools.zst source.xz
cp llvm/src/llvm-project-23.1.3.src/llvm/LICENSE.TXT llvm/LICENSE.TXT
fetch https://github.com/madler/zlib/releases/download/v1.3.1/zlib-1.3.1.tar.xz deps/dl/zlib-1.3.1.tar.xz
fetch https://github.com/facebook/zstd/releases/download/v1.5.7/zstd-1.5.7.tar.gz deps/dl/zstd-1.5.7.tar.gz
fetch https://github.com/microsoft/mimalloc/archive/refs/tags/v3.6.0.tar.gz mi.tar.gz
tar -xzf mi.tar.gz -C mimalloc
cd ..
bash arm64/build.sh android
BB_SKIP_BUILD=1 bash arm64/package-android.sh
mkdir -p "$dest"
cp -r out/android/{libbbrecomp.so,bundle,licenses,VERSION} "$dest/"
cd "$dest"
grep -aqF 7-elden-guards libbbrecomp.so
grep -aqF bbr_vpcmpestrx bundle/helpers-aarch64.o
sha256sum libbbrecomp.so bundle/* licenses/* VERSION > checksums
echo "$key" > key
