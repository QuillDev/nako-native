#!/usr/bin/env bash
# From the app workspace: build.sh PACKAGE LIB_DIR
set -euo pipefail
package=${1:?expected a package name}
mkdir -p "${2:?expected an output directory}"
out=$(realpath "$2")
root=$PWD
cd "$(dirname "$0")"
BLOOD=${BLOOD:-$HOME/.blood/toolchains/v0.0.24/blood}
sdk=${ANDROID_HOME:-$HOME/.local/share/android-toolchain/sdk}
export ANDROID_NDK_HOME=${ANDROID_NDK_HOME:-$(ls -1d "$sdk"/ndk/* | sort -V | tail -n 1)}
deps=${NAKO_ANDROID_DEPS:-$HOME/.cache/nako-android-deps}
api=29
bin=$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/bin
cc=("$bin/clang" "--target=aarch64-linux-android$api" -O2 -fPIC -fvisibility=hidden -Wall -Wextra)
[[ -f $deps/lib/libharfbuzz.a ]] || NAKO_ANDROID_DEPS=$deps bash deps.sh

obj=$(mktemp -d)
trap 'rm -rf "$obj"' EXIT
kit=(-std=gnu23 -Wno-sign-compare -Wno-unused-function -Iinc -I../ui/kit/ui -I../ui/kit/ui/linux -I../ui/kit/ui/mac -I"$deps/include" -I"$deps/include/freetype2" -I"$deps/include/harfbuzz")
"${cc[@]}" "${kit[@]}" -c ../ui/kit/ui/linux/text_linux.c -o "$obj"/text.o
# Build the shared font cache on its own, keeping its two file-local hooks for Blood.
"${cc[@]}" "${kit[@]}" -x c -Wno-pragma-once-outside-header \
  '-Dui_measure_note_face=__attribute__((used)) ui_measure_note_face' \
  '-Dui_measure_forget_text=__attribute__((used)) ui_measure_forget_text' \
  -c ../ui/kit/ui/linux/measure_linux.h -o "$obj"/measure.o
"$bin/llvm-objcopy" --globalize-symbol ui_measure_note_face --globalize-symbol ui_measure_forget_text "$obj"/measure.o
# Zero-initialized storage for the activity and the window, shared by all native threads.
printf '.comm nako_view_env,16,8\n.comm ui_android_state,256,8\n' | "$bin/clang" "--target=aarch64-linux-android$api" -x assembler -c - -o "$obj"/state.o
# The library shows only what the app calls. It leaves out the desktop libraries the text code asks Linux for.
printf '{ global: ui_text_*; ui_measure_*; ui_android_state; nako_*; local: *; };\n' > "$obj"/names
"$bin/llvm-objcopy" --remove-section=.deplibs "$obj"/measure.o
"$bin/llvm-objcopy" --remove-section=.deplibs "$obj"/text.o
for f in "$obj"/*.o; do "$bin/llvm-objcopy" --wildcard --set-symbol-visibility 'ui_*=default' --set-symbol-visibility 'nako_*=default' "$f"; done
"$bin/clang++" "--target=aarch64-linux-android$api" -shared -static-libstdc++ -Wl,-soname,libnako_native.so -Wl,-z,max-page-size=16384 -Wl,--gc-sections -Wl,--no-undefined -Wl,-s \
  -Wl,--version-script="$obj"/names "$obj"/*.o "$deps"/lib/lib{harfbuzz,freetype}.a -landroid -llog -ldl -lm -lz -o "$out/libnako_native.so"
cd "$root"
rm -f "$out/libnako_host.so"
"$BLOOD" build "$package" --target aarch64-linux-android --emit cdylib -o "$out/libnako_host.so"
