# Android view (arm64, API 29+)

Use this optional adapter with `android-host`. The app owns the Activity,
permissions, lifecycle, insets and any platform services. One `BloodView`
can be active per process. Its app thread survives Activity recreation.

1. Include `android-view` and `android-host` alongside the native kit packages
   in the app workspace. Depend on `android_view` and `nako.native` with
   `allow_ffi: true`. In the root package's `Ffi`, set:

   ```blood
   symbols: ["Java_moe_quill_nativeui_BloodView_*", "uname"]
   common: Link { libs: ["nako_native", "android", "log", "dl"], lib_dirs: ["build/lib/arm64-v8a"] }
   ```

2. Copy `exports.blood.in` into the root package as `exports.blood`, changing
   `YOUR_PACKAGE` to its namespace. Blood only exports root symbols
   from a cdylib. Implement `fn start() needs { std.Unsafe, android_view.Bridge, nako.native.Window }`.
   Between runner turns, drain `android_view.receive()` until `.None` and
   invalidate after changes. `android_view.send(bytes)` posts to the UI
   thread. Do not use the JNI bridge from forked tasks.
3. On Linux x86-64, set `ANDROID_NDK_HOME` (tested with NDK 29), fetch the
   workspace packages and run `android-view/build.sh PACKAGE PACKAGE_DIR/build/lib/arm64-v8a`
   from the app workspace. First use builds FreeType and HarfBuzz in
   `NAKO_ANDROID_DEPS` (default: `~/.cache/nako-android-deps`). Package both
   libraries by including `PACKAGE_DIR/build/lib` as a `jniLibs` root.
4. Include `platform/android/view/src` as a Java source root and keep
   `moe.quill.nativeui.BloodView` and its methods unrenamed if shrinking.
   Create `new BloodView(context, bytes -> { /* consume on main */ }, false)`
   and attach it as content. Call `view.send(bytes)` to queue input for
   Blood. On recreation send a fresh snapshot and reject stale responses.
   `true` draws over the app's other surfaces, such as a video, which show
   wherever the kit leaves the window uncovered. Keep it the same for every
   view in one process.
5. For an edge-to-edge activity, call `KeyboardRoom.follow(root, (keyboard, bar) -> ...)`
   on the view's parent and tell the app both heights, instead of padding for
   them. The window then keeps its size, so nothing stretches while the keyboard
   slides, and it runs behind the gesture bar. Lay pages out in the window
   without `bar`, and pass that, `keyboard` and `bar` to `Paper.phone_modal`.
