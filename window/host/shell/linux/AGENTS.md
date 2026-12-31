# Drawing the UI kit on Linux

The windows are in `platform/window/linux_shell`. `native_linux.c` implements its drawing calls and the part of `WindowHost` that draws. `linux-host` prepares scenes for the renderer. `nako-text` places and draws ordinary text, HarfBuzz and FreeType the rest, and Fontconfig finds the fonts. Android also builds the text engine separately.

## Check

From the `nako-native` workspace root, build `blood build gallery.desktop.main -o /tmp/gallery` and run `/tmp/gallery --headless-render /tmp/gallery.png --frames 16`. Exercise a visible window under X11 and Wayland when available. Check `native_linux.c` and `text_linux.c` with clang `-std=c23 -Wall -Wextra -Wshadow -Werror` and `-Iwindow/host/shell -I/usr/include/freetype2 -I/usr/include/harfbuzz -I/usr/local/include`.

Keep the C declarations in sync with Blood's exported ABI.
