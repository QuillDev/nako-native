#!/usr/bin/env bash
# Stands in for clang and keeps every IR file Blood compiles in CAPTURE.
for a in "$@"; do case "$a" in *.ll) cp "$a" "$CAPTURE/${a##*/}" ;; esac; done
exec "$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/bin/clang" "$@"
