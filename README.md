# Nako Native

Build native desktop, mobile, and WebAssembly apps in [Blood](https://github.com/anomalyco/blood) from one codebase. Your app decides its layout based on available space and input; Nako Native handles windows, GPU drawing, and OS services underneath.

## What's inside

Nako Native pins four independent building blocks into one ready-to-use workspace:

- **[Nako UI](https://github.com/QuillDev/nako-ui)** (`ui/`): shared controls, themes, and component gallery.
- **[Nako Platform](https://github.com/QuillDev/nako-platform)** (`platform/`): windows, input, files, audio, media playback, processes, and system tray services.
- **[Nako TLS](https://github.com/QuillDev/nako-tls)** (`tls/`): optional HTTPS, secure WebSockets and minisign verification.
- **[Nako Renderer](https://github.com/QuillDev/nako-renderer)** (`renderer/`): GPU and CPU backends across Vulkan, Metal, WebGPU, Canvas 2D, and WebGL 2.

Each repository has one job:

- **Nako Platform** handles everything specific to an operating system or browser: windows, input, the keyboard, the clipboard, files, sound and other device services.
- **Nako Renderer** draws on whatever hardware is there.
- **Nako Native** builds apps from those two for any target. It holds the app API, the build scripts and the code that joins a window to a renderer.

Android and the standalone Windows and X11 windows are in `platform/window/`. So are the Windows and Linux windows the UI kit opens. The macOS ones are still here, in `window/host/shell/mac`, `window/appkit` and `mac-host`, as is the browser host in `web-host`. They move next. For lower-level examples, see the Windows counter and gallery and the Android touch app in `examples/`.

`nako.update` (`update/`) reads signed builds from a JSON release list or Git branch. Supply the release address, platform, key, expected signed name and install paths. Apps choose when to check, what to show and when to restart. Include `platform`, `tls` and `update` in the workspace.

For TLS 1.3, add `Dep { name: "tls", source: .Blood, caps: [.Fs] }` to the app, copy `grants` from [workspace.blood](workspace.blood) and provide `tls.Unaudited` once at the root, outside `http.tls.Live`. Run `python3 tls/tls_check/check.py` for the loopback checks.

On top of those, `nako.native` gives your app one clean API for Linux, macOS, Windows, Android, and browsers (WebAssembly).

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

## Android

`android-view` runs an app in Nako Platform's `BloodView`; see [its guide](android-view/README.md). An app with its own view uses `android-host` and the keyboard, field and touch classes in [platform/android/view](platform/android/view/README.md).

## Android window checks

| Android renderer | Vulkan | CPU |
|---|---|---|
| `transparent`: see-through fills over another surface | Tested in the emulator, software driver | Tested in the emulator |
| Redrawing only what changed | Not supported | Tested in the emulator, opaque window only |
