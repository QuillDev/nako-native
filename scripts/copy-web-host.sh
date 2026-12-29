#!/bin/sh
# Copy just the browser modules, for applications with their own WebAssembly build.
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
out=${1:?usage: copy-web-host.sh OUTPUT_DIR}
"$root/renderer/browser/copy.sh" "$out"
cp "$root"/web-host/*.js "$root/ui/kit/web/js/abi.js" "$root/platform/browser/stream.js" "$root/ui/web/page/inter.woff2" "$root/ui/web/page/inter-LICENSE.txt" "$out/"
