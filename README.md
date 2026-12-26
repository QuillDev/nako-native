# Nako Native

Build desktop, mobile and WebAssembly apps in Blood. Use `nako.native` for windows and device services, and the UI packages for drawing. The application chooses layout and behavior by available space, input and features. The library chooses the native implementation.

This repository pins three independent projects:

- [Nako UI](https://github.com/QuillDev/nako-ui) in `ui/`: controls, the shared UI kit and gallery screens.
- [Nako Platform](https://github.com/QuillDev/nako-platform) in `platform/`: files, audio, playback, process operations and the tray.
- [Nako Renderer](https://github.com/QuillDev/nako-renderer) in `renderer/`: graphics backends and presentation.

`native/` is the app API. `desktop/` supplies dialogs, clipboard access and text measurement. `linux-host/`, `mac-host/` and `android-host/` connect the kit to the renderer. The Windows host lives in the renderer. `web-host/` connects WebAssembly to browser events and sends frames to the renderer.

## Use it

Pin this repository as one submodule and run `git submodule update --init --recursive`. Blood 0.0.24 requires workspace members to be listed in the outer workspace. Copy the non-gallery members from [workspace.blood](workspace.blood) with the submodule path prefixed. Depend on `nako.native` with `allow_ffi: true` alongside the UI packages you draw with. See [the gallery manifest](gallery-desktop/package.blood).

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

## WebAssembly

From this workspace, build the shared gallery as a static site:

```sh
scripts/build-wasm.sh gallery-wasm build/web
python3 -m http.server --bind 127.0.0.1 --directory build/web 8000
```

Open `http://127.0.0.1:8000` in a browser. Use HTTPS when serving elsewhere. The renderer prefers WebGPU and falls back to Canvas 2D when WebGPU is unavailable at startup. Some effects, such as glass and gradients, look different in Canvas 2D.

The browser supplies one full-page window, keyboard and pointer events, text, clipboard and file drops (with an app file handler). It exposes the kit’s semantic controls, focus and announcements to assistive technology. Drawing text alone does not create a semantic control. Desktop-only services such as the tray are not available in the browser.

For browser pictures, set `has_host_pictures: true` when constructing `nako.ui.Paper` and leave `has_host_marks` off. Use same-origin image URLs or servers that allow cross-origin image reads (CORS). The renderer draws pictures and stamps while the app still draws other marks.

[The WebAssembly entry point](gallery-wasm/window.blood) uses the same gallery state, drawing and messages as the desktop runner. Export `native_open(width, height)` to return a window handle and `native_turn(handle, width, height)` to advance it once, returning 0 to stop. Use `nako.native.Window` and `Runner.next` instead of a blocking loop. The [manifest](gallery-wasm/package.blood) lets the page supply the kit imports.

For your own app, run `path/to/nako-native/scripts/build-wasm.sh PACKAGE OUTPUT_DIR` from your workspace. Serve the whole output directory, including `abi.js`, `renderer.js`, `shaders.wgsl` and the dynamically loaded `canvas.js`. If you build WebAssembly separately, run `scripts/copy-web-host.sh OUTPUT_DIR` for the browser files. To supply your own page and exports, pass a custom module filename as the third argument, copy your HTML into the output, and import `createWindow` from `./native.js`. Pass `file`, any extra `imports`, `ready` (a promise for fonts or other assets), `addFiles` (browser files to virtual paths), `onError` and `transparent` (shows the page behind the canvas wherever the app draws nothing, such as a `<video>`). Use the returned `wasm` exports to open the app, call `run` with a callback that advances one turn, and `wake()` when asynchronous work completes. `stop()` removes input listeners and stops the loop.

## Host details

The kit keeps its window and input APIs. Each window submits its marks, images and shaped text together. Linux uses HarfBuzz and FreeType with Vulkan on X11 or Wayland, macOS uses CoreText with Metal, and Windows uses the renderer’s Win32 host. The Mac host draws emoji and file icons as shaded masks and accepts external pixel uploads, not raw texture handles. Use headless windows for pixel readback. Android uses the same text code with Vulkan, or the CPU without a working driver. Include `android-host`, `renderer/{android,android_vulkan,gfx,host,paint,presenter,recovery,vulkan}` and the kit in the workspace. Depend on `android_host` with `allow_ffi: true`, and link `android`, `dl` and the activity bridge. The bridge calls `android_host.window` and `android_host.event` with `android_host.Native`. It supplies `ui_android_on_*`, `ui_android_clipboard_*` and 256 zeroed bytes aligned to 8 at `ui_android_state` for the LP64 window. Link `ui/kit/ui/linux/text_linux.c` and `ui/kit/ui/linux/measure_linux.h`, including the cache hooks `ui_measure_note_face` and `ui_measure_forget_text`.
