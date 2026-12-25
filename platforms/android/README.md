# OR2-Mod for Android

Experimental ARM64 target for Android 9 or newer with Vulkan 1.1. The client uses SDL2 and the shared Vulkan renderer. Use a physical controller. The current build omits the desktop FFmpeg and Vorbis libraries, so movie playback and streamed music remain unverified.

## Build

Use Linux x86-64, JDK 17, Gradle 8.13, Android SDK 35, NDK r27c, CMake, Ninja, Premake 5 beta 2, Python 3, glslangValidator, SPIR-V Tools and unzip. Set `ANDROID_HOME` and `ANDROID_NDK_HOME`.

```sh
premake5 --port=android package
```

The build compiles SDL2 from a pinned release and packages the native libraries in `work/deliver/android/OR2-Mod-debug.apk`. The APK uses a debug signing key.

## Game data

Launch once to create the app folder. Copy the contents of your Steam installation into `Android/data/org.or2mod.client/files/pc/` on the device, then relaunch. The app uses its own storage. Back up saves before uninstalling.

## Credits

- **dmillerzx** — Android build configuration and manifest
