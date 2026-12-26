# Nako Native

Build desktop and mobile apps in Blood. Use `nako.native` for windows and device services, and the UI packages for drawing. The application chooses layout and behavior by available space, input and features. The library chooses the native implementation.

This repository pins three independent projects:

- [Nako UI](https://github.com/QuillDev/nako-ui) in `ui/`: controls, the shared UI kit and gallery screens.
- [Nako Platform](https://github.com/QuillDev/nako-platform) in `platform/`: files, audio, playback, process operations and the tray.
- [Nako Renderer](https://github.com/QuillDev/nako-renderer) in `renderer/`: graphics backends and presentation.

`native/` is the app API. `desktop/` supplies dialogs, clipboard access and text measurement. `linux-host/`, `mac-host/` and `android-host/` connect the kit to the renderer. The Windows host lives in the renderer.

## Use it

Pin this repository as one submodule and run `git submodule update --init --recursive`. Blood 0.0.23 requires workspace members to be listed in the outer workspace. Copy the non-gallery members from [workspace.blood](workspace.blood) with the submodule path prefixed. Depend on `nako.native` with `allow_ffi: true` alongside the UI packages you draw with. See [the gallery manifest](gallery-desktop/package.blood).

For just a window, [the desktop gallery](gallery-desktop/main.blood) uses `provide { nako.native.Window }` and `nako.native.text_sizes()`. For windows and device services, provide the host and shared devices together at the root:

```blood
provide { std.Unsafe } {
    provide { std.sys.Host, std.tasks.PoolTasks, nako.native.Host, nako.native.Devices, nako.native.Mobile.Absent } { start() }
}
```

On mobile, supply the activity's implementation of `nako.native.Mobile` instead of `Mobile.Absent`.

## Build the examples

```sh
git submodule update --init --recursive
blood pkg fetch
blood check
mkdir -p build
```

To exercise the kit runner, build `gallery-desktop`. On macOS it uses AppKit. Linux needs clang, HarfBuzz, FreeType, Fontconfig, Wayland, XCB, xkbcommon and D-Bus. Install a Vulkan driver for GPU presentation. Without Vulkan it copies CPU frames to the window:

```sh
blood build gallery.desktop.main -o build/gallery-desktop
scripts/desktop-shots.sh   # runs it on a spare X display and saves pictures in build/
```

To run the lower-level renderer example on macOS, Linux or Windows (use `gallery-run.exe` on Windows):

```sh
blood build gallery.native.main -o gallery-run
./gallery-run
./gallery-run --check
```

Run from the root so the gallery can read `gallery-native/inter.png`. This glyph mask comes from [Inter](gallery-native/inter-LICENSE.txt) and covers printable ASCII, × and … . Other characters display as `?`. The gallery has no full input method editor. Pictures show initials, loading bars don't shimmer, and clipboard, links and downloads aren't connected.

`--check` presents one frame at 1× and requires shapes, strokes, glyphs and the expected backend (Metal or Vulkan). It fails on renderer CPU fallback. A software Vulkan driver passes, so this doesn't prove hardware acceleration.

## Host details

The kit keeps its window and input APIs. Each window submits its marks, images and shaped text together. Linux uses HarfBuzz and FreeType with Vulkan on X11 or Wayland, macOS uses CoreText with Metal, and Windows uses the renderer’s Win32 host. The Mac host draws emoji and file icons as shaded masks and accepts external pixel uploads, not raw texture handles. Use headless windows for pixel readback. Android uses the same text code with Vulkan, or the CPU without a working driver. Include `android-host`, `renderer/{android,android_vulkan,gfx,host,paint,presenter,recovery,vulkan}` and the kit in the workspace. Depend on `android_host` with `allow_ffi: true`, and link `android`, `dl` and the activity bridge. The bridge calls `android_host.window` and `android_host.event` with `android_host.Native`. It supplies `ui_android_on_*`, `ui_android_clipboard_*` and 256 zeroed bytes aligned to 8 at `ui_android_state` for the LP64 window. Link `ui/kit/ui/linux/text_linux.c` and `ui/kit/ui/linux/measure_linux.h`, including the cache hooks `ui_measure_note_face` and `ui_measure_forget_text`.
