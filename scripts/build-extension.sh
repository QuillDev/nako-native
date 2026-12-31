#!/bin/sh
# Run in the application's Blood workspace. Builds the app and its browser modules into EXTENSION_DIR/blood.
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
package=${1:?usage: build-extension.sh PACKAGE EXTENSION_DIR [BLOOD_BUILD_FLAGS]}
dir=${2:?missing extension directory}
shift 2
[ -f "$dir/manifest.json" ] || { echo "$dir has no manifest.json" >&2; exit 1; }
rm -rf "$dir/blood"
mkdir -p "$dir/blood"
"${BLOOD:-blood}" build "$package" "$@" --target wasm32-unknown-unknown --emit cdylib -o "$dir/blood/app.wasm"
"$root/scripts/copy-web-host.sh" "$dir/blood"
