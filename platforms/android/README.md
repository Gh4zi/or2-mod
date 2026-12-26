# OR2-Mod for Android

Experimental ARM64 target for Android 9 or newer with Vulkan 1.1. The client uses SDL2 and the shared Vulkan renderer. Use a physical controller or the on-screen controls. The current build omits the desktop FFmpeg and Vorbis libraries, so movie playback and streamed music remain unverified.

## Build

Use Linux x86-64, JDK 17, Gradle 8.13, Android SDK 35, NDK r27c, Make, Premake 5 beta 2, Python 3, glslangValidator, SPIR-V Tools and unzip. Set `ANDROID_HOME` and `ANDROID_NDK_HOME`.

```sh
premake5 --port=android package
```

The build compiles SDL2 from a pinned release and packages the native libraries in `work/deliver/android/OR2-Mod-debug.apk`. The APK uses a debug signing key.

## Game data

Extract your Steam game into a subfolder such as `Downloads/OutRun2006`.
Tap **Select game folder**, open the folder containing `OR2006C2C.EXE`,
then tap **Use this folder** and **Allow**. Keep OR2-Mod open during import.
The app copies the folder into its own storage once, so leave room for a second copy.
Tap **Play** after import. **Change game folder** replaces the imported copy.
Changes in Downloads require a new import. Back up saves before uninstalling.

## Controls and downloads

With no gamepad connected, tap Edit Layout to drag or pinch controls, adjust opacity and save the layout. Connecting a gamepad hides the overlay. The power button opens the quit prompt.

In Enhancements, open Graphics > HD Pack and select a download. The Android client streams HTTPS downloads into the app's packs folder. It uses the shared BSD socket backend for networking. Online play still requires a compatible server.

On Mali GPUs the renderer skips the bundled pipeline warmup and creates pipelines serially. The first draw of a new effect may take longer.

## Credits

- **dmillerzx** — Android port, touch editor, Mali workaround and HD pack support
