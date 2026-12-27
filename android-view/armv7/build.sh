#!/usr/bin/env bash
# From the app workspace: build.sh PACKAGE LIB_DIR. Set BLOOD to a compiler that has the android-armv7 target.
set -euo pipefail
package=${1:?expected a package name}
mkdir -p "${2:?expected an output directory}"
out=$(realpath "$2")
root=$PWD
cd "$(dirname "$0")"
here=$PWD
: "${BLOOD:?Set BLOOD to a compiler with the android-armv7 target}"
sdk=${ANDROID_HOME:-$HOME/.local/share/android-toolchain/sdk}
export ANDROID_NDK_HOME=${ANDROID_NDK_HOME:-$(ls -1d "$sdk"/ndk/* | sort -V | tail -n 1)}
deps=${NAKO_ANDROID_DEPS:-$HOME/.cache/nako-android-deps-armv7}
api=30
bin=$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/bin
target=armv7a-linux-androideabi$api
cc=("$bin/clang" "--target=$target" -O2 -fPIC -fvisibility=hidden -Wall -Wextra)
[[ -f $deps/lib/libharfbuzz.a ]] || NAKO_ANDROID_TARGET=armv7a-linux-androideabi NAKO_ANDROID_DEPS=$deps bash ../deps.sh

obj=$(mktemp -d)
trap 'rm -rf "$obj"' EXIT
kitcopy=$obj/kit; mkdir -p "$kitcopy"; cp -r ../../ui/kit/ui "$kitcopy/ui"
# The text code never passes WindowHost slices, the only thing this one check protects.
sed -i '/WindowHost slice lengths require 64-bit size_t/d' "$kitcopy/ui/ui_host_abi_gen.h"
kit=(-std=gnu23 -Wno-sign-compare -Wno-unused-function -I../inc -I$kitcopy/ui -I$kitcopy/ui/linux -I$kitcopy/ui/mac -I"$deps/include" -I"$deps/include/freetype2" -I"$deps/include/harfbuzz")
"${cc[@]}" "${kit[@]}" -c $kitcopy/ui/linux/text_linux.c -o "$obj"/text.o
# Build the shared font cache on its own, keeping its two file-local hooks for Blood.
"${cc[@]}" "${kit[@]}" -x c -Wno-pragma-once-outside-header \
  '-Dui_measure_note_face=__attribute__((used)) ui_measure_note_face' \
  '-Dui_measure_forget_text=__attribute__((used)) ui_measure_forget_text' \
  -c $kitcopy/ui/linux/measure_linux.h -o "$obj"/measure.o
"$bin/llvm-objcopy" --globalize-symbol ui_measure_note_face --globalize-symbol ui_measure_forget_text "$obj"/measure.o
# Zero-initialized storage for the activity and the window, shared by all native threads.
printf '.comm nako_view_env,16,8\n.comm ui_android_state,256,8\n' | "$bin/clang" "--target=armv7a-linux-androideabi$api" -x assembler -c - -o "$obj"/state.o
# The library shows only what the app calls. It leaves out the desktop libraries the text code asks Linux for.
printf '{ global: ui_text_*; ui_measure_*; ui_android_state; nako_*; local: *; };\n' > "$obj"/names
"$bin/llvm-objcopy" --remove-section=.deplibs "$obj"/measure.o
"$bin/llvm-objcopy" --remove-section=.deplibs "$obj"/text.o
for f in "$obj"/*.o; do "$bin/llvm-objcopy" --wildcard --set-symbol-visibility 'ui_*=default' --set-symbol-visibility 'nako_*=default' "$f"; done
"$bin/clang++" "--target=armv7a-linux-androideabi$api" -shared -static-libstdc++ -Wl,-soname,libnako_native.so -Wl,--gc-sections -Wl,--no-undefined -Wl,-s \
  -Wl,--version-script="$obj"/names "$obj"/*.o "$deps"/lib/lib{harfbuzz,freetype}.a -landroid -llog -ldl -lm -lz -o "$out/libnako_native.so"

# Blood spells every address as 64 bits. Keep the IR it compiles, narrow its calls into C and link that.
# keep-ir.sh stores IR where Blood expects objects, so these builds have their own cache, one per compiler.
ir=$obj/ir
mkdir "$ir"
cd "$root"
key=$(cat "$(command -v "$BLOOD")" ${BLOOD_STD_STORE:+"$BLOOD_STD_STORE/sysroot.k2"} | sha256sum | cut -d' ' -f1)
cache=${XDG_CACHE_HOME:-$HOME/.cache}/nako-android-armv7/$key
mkdir -p "$cache"
XDG_CACHE_HOME=$cache "$BLOOD" pkg fetch >/dev/null
XDG_CACHE_HOME=$cache CAPTURE=$ir BLOOD_CC=$here/keep-ir.sh "$BLOOD" build "$package" --target android-armv7 --emit cdylib -o "$obj/unused.so" >"$obj/log" 2>&1 || { cat "$obj/log"; exit 1; }
for f in "$ir"/*.o; do mv "$f" "${f%.o}.ll"; done
python3 -I "$here/narrow.py" "$ir" >/dev/null
# Each file calls small functions in others for every pixel, so optimize them together.
lto=("$bin/clang" "--target=$target" -O2 -flto -fPIC)
printf '%s\0' "$ir"/*.ll | xargs -0 -P"$(nproc)" -I{} "${lto[@]}" -ffp-contract=off -ffunction-sections -fdata-sections -Wno-override-module -c {} -o {}.o
"${lto[@]}" -Wall -c "$here/libc32.c" -o "$obj/libc32.o"
"${lto[@]}" -Wall -c "$here/android32.c" -o "$obj/android32.o"
printf '{ global: Java_*; local: *; };\n' > "$obj/names"
"${lto[@]}" -shared -Wl,-soname,libnako_host.so -Wl,--gc-sections -Wl,--no-undefined -Wl,-s -Wl,--version-script="$obj/names" \
  -o "$out/libnako_host.so" "$ir"/*.o "$obj/libc32.o" "$obj/android32.o" -L"$out" -lnako_native -landroid -llog -ldl -lm
