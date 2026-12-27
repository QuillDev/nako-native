#!/usr/bin/env bash
# Stands in for clang. Blood caches the IR as its objects, and linking copies the IR for this build into CAPTURE.
set -euo pipefail
out='' ir='' list='' last=''
for a in "$@"; do
  if [[ $last == -o ]]; then out=$a; fi
  case "$a" in *.ll) ir=$a ;; @*) list=${a#@} ;; esac
  last=$a
done
if [[ -n $ir ]]; then exec cp "$ir" "$out"; fi
if [[ -z $list ]]; then exec "$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/bin/clang" "$@"; fi
# Cached objects are read-only, and narrow.py edits its copies.
xargs -a "$list" cp --no-preserve=mode -t "$CAPTURE" --
echo linked >"$out"
