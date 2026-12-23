#!/usr/bin/env bash
# Build the Elden Ring Android app with SDL3 and the native runtime.
set -euo pipefail
HERE=$(cd -- "$(dirname -- "$0")" && pwd)
NDK=${NDK:-$HOME/android/android-ndk-r30}
SDK=${SDK:-$HOME/android/sdk}
BT=$SDK/build-tools/35.0.1
JAR=$SDK/platforms/android-35/android.jar
DEPS=${DEPS:-$HOME/src/android-deps/prefix}
BUILD=${BUILD:-$HOME/src/elden-ring-android-build}
SDLJAVA=${SDLJAVA:-$HOME/src/android-deps/src/sdl3/android-project/app/src/main/java}
W=${GAME_APP_DIR:-$HOME/src/game_app}
PUBLIC=1
APP_ID=com.daedalus.eldenring
ELDEN_RING=1
ASSETS_DIR=${ASSETS_DIR:-${PRESETS_DIR:-}}
KEYSTORE=${KEYSTORE:-$HOME/android/debug.keystore}
KEYSTORE_PASS=${KEYSTORE_PASS:-pass:android}
MANIFEST=$HERE/AndroidManifest-public.xml
VERSION_FILE="$HERE/../../../ELDEN_RING_VERSION"
VERSION=$(tr -d '[:space:]' < "$VERSION_FILE")
V1=${VERSION%%.*} V3=${VERSION##*.} V2=${VERSION#*.}
V2=${V2%.*}
VERSION_CODE=$(tr -d '[:space:]' < "$HERE/../../../ELDEN_RING_VERSION_CODE")
[[ "$VERSION_CODE" =~ ^[0-9]+$ ]]
LINK_EXTRA=(--version-name "$VERSION" --version-code "$VERSION_CODE" --replace-version)
rm -rf "$W"; mkdir -p "$W/classes" "$W/lib/arm64-v8a" "$W/assets"
cp "$HERE/../../../localization/strings.json" "$W/assets/translations.json"
mkdir -p "$W/res/drawable"
cp -r "$HERE/res/". "$W/res/"
if [ "$ELDEN_RING" = 1 ]; then
    cp "$HERE/elden_icon.webp" "$W/res/drawable/"
    cp "$HERE/elden_landscape.webp" "$W/assets/"
fi
if [ -n "$ASSETS_DIR" ]; then cp -r "$ASSETS_DIR"/. "$W/assets/"; fi
"$BT/aapt2" compile --dir "$W/res" -o "$W/resources.zip"
LINK_EXTRA+=(-A "$W/assets")
cd "$W"
javac -nowarn -source 11 -target 11 -classpath "$JAR" -d classes \
    $(find "$SDLJAVA" -name '*.java')  "$HERE"/{AppLanguage,EldenDriver,EldenFiles,EldenGrass,EldenPackage,ExpeditionIcon,GameActivity,GameLanguage,Launcher,LogExport,ShaderZip,PatchRecipe,PkgInstaller,UpscalePreset}.java
"$BT/d8" --release --min-api 33 --lib "$JAR" --output . $(find classes -name '*.class')
"$BT/aapt2" link -o base.apk -I "$JAR" --manifest "$MANIFEST" \
    --min-sdk-version 33 --target-sdk-version 35 "${LINK_EXTRA[@]}" "$W/resources.zip"
STRIP=$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip
# Pinned comparison package. A normal source build uses the same stable renderer sources.
if [ "$ELDEN_RING" = 1 ] && [ -n "${ER_BASE216_APK:-}" ]; then
    : "${ER_BASE216_APK:?Set ER_BASE216_APK to the original 0.2.16 Actions APK}"
    printf '%s  %s\n' 4de1ebb187c5bb0d1fcccffa3788e6b186984ea785a36d67df45a63fd23fe641 "$ER_BASE216_APK" | sha256sum -c -
    unzip -oq "$ER_BASE216_APK" 'lib/arm64-v8a/*.so'
else
for lib in "$BUILD/libmain.so" "$BUILD/libbbgpu.so" "$BUILD/libbbprepare.so" "$DEPS"/lib/{libSDL3,libavutil,libswresample,libswscale,libavcodec,libavformat}.so \
           "$NDK/toolchains/llvm/prebuilt/linux-x86_64/sysroot/usr/lib/aarch64-linux-android/libc++_shared.so"; do
    "$STRIP" -o "lib/arm64-v8a/$(basename "$lib")" "$lib"
done
# Diagnostics: EXTRA_LIBS=".../libVkLayer_khronos_validation.so" (the layer is looked up in the app's lib/;
# enabled by BB_VK_VALIDATION=1).
# Stripped as the others: the NDK's CMake toolchain builds with -g (debug info with the build's paths).
for extra in ${EXTRA_LIBS:-}; do
    "$STRIP" -o "lib/arm64-v8a/$(basename "$extra")" "$extra"
done
fi
if [ "$ELDEN_RING" = 1 ]; then
    # A reused native build directory must never reintroduce a second renderer.
    for so in lib/arm64-v8a/*.so; do
        case "$(basename "$so")" in
            libmain_aot.so|libbbcpu.so|libbbrecomp.so|liber[0-9]*.so) echo "Unexpected renderer variant: $so" >&2; exit 1 ;;
        esac
    done
fi
zip -q base.apk classes.dex
zip -q -0 -r base.apk lib
"$BT/zipalign" -f -P 16 4 base.apk aligned.apk
APK=elden-ring-android.apk
"$BT/apksigner" sign --ks "$KEYSTORE" --ks-pass "$KEYSTORE_PASS" --out "$APK" aligned.apk
ls -la "$APK"
