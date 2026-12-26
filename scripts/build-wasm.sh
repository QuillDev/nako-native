#!/bin/sh
# Run in the application's Blood workspace. The output directory is a static site.
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
package=${1:?usage: build-wasm.sh PACKAGE OUTPUT_DIR [WASM_FILENAME]}
out=${2:?missing output directory}
name=${3:-app.wasm}
mkdir -p "$out"
"${BLOOD:-blood}" build "$package" --target wasm32-unknown-unknown --emit cdylib -o "$out/$name"
cp "$root"/web-host/*.js "$root/ui/kit/web/js/abi.js" "$out/"
cp "$root/ui/kit/web/js/render.js" "$out/kit-render.js"
cp "$root/ui/kit/ui/linux/shaders.wgsl.inc" "$out/shaders.wgsl"
if [ "$name" = app.wasm ]; then cp "$root/web-host/index.html" "$out/"; fi
