#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Pinned source compiler with Elden Ring lowering and Driveclub ABI 2 runtime.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$WORK/elden-bbr/src"
cd "$WORK/elden-bbr"
base="https://raw.githubusercontent.com/erickmendes22/driveclub-recomp-Arm64-Aot-/1d1ab4c541e59cfedd56e2ebd6ac465c98c41329"
for f in guest_state.h guest_cpu_atomics.h guest_cpu_native.h guest_cpu_aot_slots.h guest_cpu.h guest_cpu_aot.cpp guest_cpu_native.cpp host_call_arm64.S guest_cpu_cpuid.h guest_cpu_aot_hooks.inc; do
  path=cpu/aot
  case "$f" in guest_cpu.h|guest_cpu_aot_slots.h) path=src;; esac
  curl -fsSL --retry 3 "$base/$path/$f" -o "src/$f"
done
python3 "$here/adapt_bbr.py" "$PWD/src"
stage="$PWD/out/android-aot"
compiler=$PWD/compiler
bash "$here/aot/build_elden_compiler.sh" "$compiler"
mkdir -p "$stage/assets/aot" "$stage/jniLibs/arm64-v8a"
install -m755 "$compiler/libbbrecomp.so" "$stage/jniLibs/arm64-v8a/"
cp -r "$compiler"/{bundle,licenses,VERSION} "$stage/assets/aot/"
sha256sum "$compiler/libbbrecomp.so" | cut -d' ' -f1 > "$stage/assets/aot/upstream.sha256"
