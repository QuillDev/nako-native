# Nako Native

Build native desktop, mobile, and WebAssembly apps in [Blood](https://github.com/anomalyco/blood) from one codebase. Your app decides its layout based on available space and input; Nako Native handles windows, GPU drawing, and OS services underneath.

## What's inside

Nako Native pins four independent building blocks into one ready-to-use workspace:

- **[Nako UI](https://github.com/QuillDev/nako-ui)** (`ui/`): shared controls, themes, and component gallery.
- **[Nako Platform](https://github.com/QuillDev/nako-platform)** (`platform/`): files, audio, media playback, processes, and system tray services.
- **[Nako TLS](https://github.com/QuillDev/nako-tls)** (`tls/`): optional HTTPS, secure WebSockets and minisign verification.
- **[Nako Renderer](https://github.com/QuillDev/nako-renderer)** (`renderer/`): GPU and CPU backends across Vulkan, Metal, WebGPU, Canvas 2D, and WebGL 2.

`window/` owns the desktop and Android windows, input, event loops and the adapters that connect them to a drawing surface. The renderer never creates a window. For lower-level examples, see the Windows counter and gallery and the Android touch app in `examples/`.

`nako.update` (`update/`) reads signed builds from a JSON release list or Git branch. Supply the release address, platform, key, expected signed name and install paths. Apps choose when to check, what to show and when to restart. Include `platform`, `tls` and `update` in the workspace.

For TLS 1.3, add `Dep { name: "tls", source: .Blood, caps: [.Fs] }` to the app, copy `grants` from [workspace.blood](workspace.blood) and provide `tls.Unaudited` once at the root, outside `http.tls.Live`. Run `python3 tls/tls_check/check.py` for the loopback checks.

On top of those, `nako.native` gives your app one clean API for Linux, macOS, Windows, Android, and browsers (WebAssembly).

On Windows, `win32.Floating` presents premultiplied RGBA frames in a transparent always-on-top window. Use `desktop_scale` before opening, `track` for clicks and drags, `present` for each frame and `Floating.close` on the opening thread.

## Setup

Requires Blood 0.0.27.

```sh
git submodule update --init --recursive
blood pkg fetch
blood check
```

Run the desktop component gallery:

```sh
blood build gallery.desktop.main -o build/gallery-desktop
./build/gallery-desktop
```

Or build and serve the WebAssembly gallery in a browser:

```sh
scripts/build-wasm.sh gallery-wasm build/web/gallery
scripts/build-wasm.sh examples/bill build/web/example
python3 -m http.server --bind 127.0.0.1 --directory build/web 8000
```

Open `/gallery/` or `/example/`. The two directories are standalone sites. Both use the optional `nako.web` package (`web-host/`, with `window/panels` in the workspace) for app gestures, shortcuts, field focus and saving preferences. Ordinary windows need only `native_open` and `native_turn`. Check the browser input and accessibility layout with `bun scripts/abi_check.js`.

To use Nako Native in your own app, add this repository as a submodule, include its workspace members from [workspace.blood](workspace.blood), and depend on `nako.native` (with `allow_ffi: true`) alongside `nako.ui`. See [gallery-desktop/package.blood](gallery-desktop/package.blood) for a working example.

In a browser, text is drawn in the Inter that comes with the modules. To use your own, add faces named `Inter-Regular`, `Inter-Medium` and `Inter-SemiBold` to the page, or load them in the `ready` promise passed to `createWindow`.

In a browser, pass `transparent: true` to `createWindow` to show the page behind the canvas, such as a `<video>`, wherever the app draws nothing.

For pixel art and single-line labels, opt in with `createWindow({ artwork: {} })` and provide the `native_artwork` export described in [the renderer guide](renderer/README.md#pixel-artwork). The host supplies the module and imports. Optional `load` and `resolve` callbacks handle custom sources. `window.artwork.snapshot(w, h, scale)` accepts offscreen UI lanes through `raster`; if `waiting` is set, await it and replay before calling `take()` for the bitmap.

## Browser extensions

An app can run in a browser extension's popup, side panel or tab. From the app workspace, build it into the folder that holds `manifest.json`:

```sh
scripts/build-extension.sh examples/extension examples/extension/page
```

Load that folder with **Load unpacked** in `chrome://extensions`. The manifest needs `'wasm-unsafe-eval'` in its `extension_pages` policy.

The page calls `openPanel({ onMessage })` from `blood/extension.js`, which adds the canvas and runs the app. Browser APIs stay in the page. The app exports `native_open`, `native_message` and `native_turn`, and imports `native_post`. Bytes go to the app with `panel.send(bytes)` and come back through `onMessage`, the way `BloodView` works on Android, so one app can use both. See [examples/extension](examples/extension).

## Images

Keep one `nako.native.Images {}` per window. `nako.native.decode_image(bytes)` returns an optional decoded raster image and can run on a worker. On the window thread, `images.upload(mut window, move decoded)` gives you a `nako.ui.Image`. Use `pic.draw(mut v, "photo", pic.fit(area))` for either stills or animated PNGs. Release the upload with `images.release(mut window, pic.id)`.

After each turn, call `images.step(mut window, mut scene)` with `nako.native.Window` provided. Use `images.wait_ms(limit)` for the runner’s idle timeout. Native playback follows visible textures. The browser host plays the original on a surface; set `allow_surface` to false to show the poster under an overlay. See [the gallery](gallery-wasm/window.blood).

## Android keyboard

Compile `android-host/kotlin/KeyboardSurfaceView.kt` with the activity. Extend `nako.android.KeyboardSurfaceView` and pass the host event callback `(kind, mods, a, b)`. Set `secret` before `field` for password inputs, set `multiline` for a multiline editor and call `tapped()` after a tap moves the caret. Set `shiftForNewline = true` only if the editor uses Shift+Enter for line breaks.

For Android's own Cut, Copy, Paste and Select all on held text fields, also compile `Fields.java` and `FieldMenu.java` from `android-view/src`. Pass what `ui_android_on_tree` receives to `Fields.apply` on the UI thread, then call `FieldMenu.moved()`. `Fingers.java` calls it and handles taps, scrolling, glides, swipes and pinches: pass it every touch event. Its `Host` picks whether a press lands at once or on lift. A field the app draws itself joins in with `View.describe_field`. `BloodView` in `android-view` already does this.

## Android window checks

| Android renderer | Vulkan | CPU |
|---|---|---|
| `transparent`: see-through fills over another surface | Tested in the emulator, software driver | Tested in the emulator |
| Redrawing only what changed | Not supported | Tested in the emulator, opaque window only |
