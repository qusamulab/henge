# henge

[![CI](https://github.com/qusamulab/henge/actions/workflows/ci.yml/badge.svg)](https://github.com/qusamulab/henge/actions/workflows/ci.yml)

![henge](docs/images/hero.png)

An experimental project to run the native code of Android apps (APKs) on an iPhone alone.
No JIT, no debugger, no jailbreak: henge **converts the APK's `.so` files to Mach-O, signs them with your own certificate, and loads them** with a small linker.

> **Research project.** For learning and experimentation only. Do not use it for piracy, DRM circumvention, or distributing other people's apps. See [Disclaimer](#disclaimer).

## Approach

- **Ahead-of-time conversion (AOT)**: Android and iPhone are both ARM64, so machine code is not translated. Repacking the ELF as Mach-O and signing it is enough to run it as signed native code.
- **On-device**: Conversion, signing, and loading all happen inside a host app on the iPhone. Users do not need a Mac (development requires Xcode).
- **Container model**: Like LiveContainer, the host app `dlopen`s the converted dylibs. No per-app reinstall is needed.
- **Narrow scope**: Games whose heavy code is native. Pure NativeActivity apps run today; engines that start in a Java `Activity` (SDL2, Godot, ...) need their Java glue run by `henge-vm`, henge's own Dalvik interpreter, joined to the native code by JNI. The bridge and Java launcher host route are implemented; Android framework coverage and third-party engine compatibility are still limited.

## Status

Milestones **M1** to **M3** work for the samples: a `native_app_glue` NativeActivity APK (C or C++) is converted, signed with your own identity and run (`android_main`) entirely on an iPhone. It draws with OpenGL ES, reads touch input and assets, and plays sound. No third-party game runs yet: that needs a wider Android framework/shim surface and device validation described in [docs/roadmap.md](docs/roadmap.md).

| | macOS | iOS Simulator | iPhone |
| --- | --- | --- | --- |
| ELF → Mach-O conversion (`henge-convert`) | ✅ | ✅ | — |
| `dlopen` + mini linker (`henge_link`) | ✅ | ✅ | ✅ |
| Calls, globals via GOT, function-pointer tables, `init_array` | ✅ | ✅ | ✅ |
| bionic shim: pthread objects, errno, fd I/O, liblog, ALooper, AConfiguration | ✅ | — | ✅ |
| NativeActivity host (`android_main` lifecycle, touch input, keys and Back, `assets/`, stub JNI) | ✅ | — | ✅ |
| Java Activity on henge-vm (JNI, threads, a `SurfaceView` drawn by a native EGL thread, Back) | ✅ | ✅ | ✅ |
| Java's EGL API (`EGL10` / `EGL14`), `Canvas` drawing, basic views and layout | ✅ | ✅ | — |
| Game controllers (NativeActivity and Java) | ✅ | simulated controller | — |
| OpenGL ES drawing (EGL on EAGL, generated GLES ABI wrappers), AAudio sound | — | — | ✅ |
| APK → `.so` → Mach-O → signature with your identity → run, inside the app (`Convert & Run`) | — | — | ✅ |

The host app reads an APK, extracts `lib/arm64-v8a/*.so`, converts it to Mach-O, **signs it on the device** and loads it. iOS only loads a library from the app container if it is signed by the same developer team as the app, so import your own identity once: export your Apple Development certificate and private key from Keychain Access as a `.p12`, open the app's **Signing** tab and import it (the `.p12` and its password stay in the device's Keychain; nothing leaves the phone). Without an identity the library gets an ad hoc signature, which iOS rejects (`code signature invalid`). `henge-convert --sign-identity NAME` and `--p12 FILE` (password in `$HENGE_P12_PASSWORD`) do the same on the Mac.

A NativeActivity APK opens full screen after **Convert & Run**: EGL is implemented on EAGL (the app's window is a `CAEAGLLayer`), GLES calls use generated Android/Darwin ABI wrappers to iOS's OpenGL ES, touches arrive as Android motion events, `AAssetManager` reads the APK's `assets/`, and AAudio plays through an AudioUnit. Tap ✕ to close it or ‹ to send Android's Back key; the ● button records the screen with ReplayKit. Keys from an external keyboard reach the app as Android key events, and an unhandled Escape acts as Back. The screen closes by itself when the app finishes its activity.

Up to four game controllers with the extended layout reach the app as Android gamepads: buttons as key events, sticks, triggers and D-pad as joystick motion events (`AMotionEvent_getAxisValue`, `InputDevice`, `InputManager`). What the app leaves unhandled acts as on Android: B is Back, A is the D-pad's center, and the D-pad and left stick are arrow keys. **Diagnostics** lists the connected controllers and what they send. Rumble, motion sensors and lights are not supported.

<p><img src="docs/images/screenshots/game.png" width="240" alt="Catch, the sample game, running on an iPhone"></p>

`samples/libgame` is a small C game (NativeActivity + OpenGL ES 2 + touch + AAudio + `assets/game.cfg`): drag to move the paddle and catch the squares; it plays itself after 5 idle seconds. `make samples-apk` builds `build/samples/game.apk`. The iOS app supports both NativeActivity and Java launcher routes. `vm/` provides the Dalvik interpreter and JNI bridge; it is not ART or a complete Android framework. `make test-jni` tests native/Java round trips, GC roots and native thread callbacks. `make test-vm-jni-host` launches a Java Activity APK through JNI and Stop on macOS. `build/samples/surface.apk` (`samples/libsurface`) is a Java Activity whose `SurfaceView` is drawn by a native render thread, the way game engines do it; it runs in the simulator and on an iPhone 16.

Two more samples are Java only (`vm/tests/host`). `build/samples/egl.apk` sets up `EGL14` on its own render thread, with a second, shared context that uploads a texture; a finger or a controller moves the triangle. `build/samples/ui.apk` builds a screen from the standard views, a view that paints itself with `Canvas`, and a `SurfaceView` that a thread draws with `lockCanvas`.

<p>
  <img src="docs/images/screenshots/java-egl.png" width="200" alt="The Java EGL sample in the simulator">
  <img src="docs/images/screenshots/canvas-ui.png" width="200" alt="The Canvas and views sample in the simulator">
</p>

**Security notes.** Signing keys are your own, never part of this repository (`.gitignore` covers `*.p12` and `*.mobileprovision`; `app/Local.xcconfig` holds your team ID). The imported `.p12` and its password are stored in the device's Keychain (this device only, after first unlock), so anyone who can unlock the phone and run henge can sign with that identity; remove it from the Signing tab when you no longer need it, and delete the `.p12` you exported. henge signs the native code of whatever APK you run with your developer certificate, and that code runs with the app's full privileges inside the iOS sandbox, so only run APKs you trust. The app's `Documents` folder is visible in the Files app (used to import the `.p12`).

Platform probes for V1 / V2 / V6 (`TPIDR_EL0`, x18, memory budget) print with `-probe YES` at launch.

Run a library from the terminal without tapping (the APK must be in the app's `Application Support/henge/apks/`):

```sh
xcrun devicectl device process launch --device <UDID> --console <bundle id> -- -convertRun native.apk
```

Add `-display YES` to show the game screen, and `-backAfter SECONDS` to press Back on it.

<p>
  <img src="docs/images/screenshots/library-empty.png" width="170" alt="Library (empty)">
  <img src="docs/images/screenshots/library.png" width="170" alt="Library">
  <img src="docs/images/screenshots/compatibility.png" width="170" alt="APK details and compatibility report">
  <img src="docs/images/screenshots/diagnostics.png" width="170" alt="Diagnostics">
  <img src="docs/images/screenshots/diagnostics-dark.png" width="170" alt="Diagnostics (dark)">
</p>

In **Library**, search by app name, package or filename. Sort by import date, name or size. Swipe right on a row or tap the star in its details to mark a favorite, then select **Favorites** to filter the list. Favorites belong to individual imports and survive restarts. Removing an APK leaves saved app data intact; **APK Details** shows its size and can delete it.

Importing a batch shows the current file and progress. The app validates the archive and binary manifest, preserves existing files on name collisions, and reports all failures together. App names come from literal labels or default string resources in `resources.arsc` (up to 32 MiB, including local aliases). Unsupported or missing labels fall back to the filename.

Open **APK Details** to review the version, SDK requirements, architectures and launch checks. **Share Compatibility Report** exports text with metadata, missing libraries, unresolved symbols grouped by library, and the Java classes, methods and fields that neither the APK nor henge has. Missing Java references do not block a launch: the app may never reach them. The report omits local conversion errors, signing information, crash records and execution logs. Static checks cannot guarantee that an app will run. Java and Kotlin launchers use henge-vm and JNI. Execution logs are available separately on the APK that produced them.

In **Diagnostics**, tap **Run Self-Test** to check loading, symbol lookup and native calls with the bundled sample. You can copy or share the log when the test finishes.

The host allows **one guest per process**. After Stop, a load failure, or the native Diagnostics test, close henge from the app switcher and reopen it before the next run. Native code, JNI VM contexts and guest threads can remain alive until process exit; signing keys are not isolated from the guest.

Imports cache unsigned conversion by APK hash/converter/platform. Signed outputs have a separate certificate key and 24-hour reuse limit, with hashes checked on cache hits; saved app data is outside the cache. File-backed extraction, conversion and signing avoid whole-library heap copies. Android `dlopen` can also convert/sign an unconverted ELF on demand through a host hook; immediate and subsequent loads pass on macOS, while iPhone acceptance remains unverified.

The host persists signal crash records (image/registers and unsupported-function name), then displays/shares them after restart. This cannot capture SIGKILL or out-of-memory termination. Callable missing imports use signed abort stubs; unresolved data still blocks loading.

The app checks Java references in **APK Details**. To do the same from the command line, without executing the APK:

```sh
python3 scripts/check-dex.py path/to/app.apk          # exit 1 if references are missing
python3 scripts/check-dex.py --json path/to/app.apk   # classes, methods and fields
make test-generated                                # generated libc/GLES/JNI and scanner regressions
```

JNI DefineClass is explicitly unsupported. Java threads take turns on one interpreter lock (native code runs in parallel). Views are built in code only: XML layouts, `res/` resources, text input and most widgets are missing. Platform services are not implemented. Free Apple ID signing, automatic process relaunch/key isolation, ANGLE and third-party SDL2 execution are not validated or complete; see the detailed status in [the roadmap](docs/roadmap.md).

## Building

Requirements: macOS on Apple Silicon, Xcode, Android NDK r27+ (`NDK_ROOT`, defaults to `/opt/homebrew/share/android-ndk`), Android SDK build-tools + a platform `android.jar` for the sample APK (`ANDROID_HOME`, defaults to `~/android-sdk`), XcodeGen.

```sh
make help      # list targets and variables
make test      # run converter, runtime, APK and Java / Kotlin VM tests on macOS
make test-library # APK inspection, imports, search, favorites, saved data and compatibility reports
make app       # xcodegen + build the host app for the iOS Simulator (SIM="iPhone 17")
make app-run   # boot SIM, install, launch; fails unless the app logs "PASS: m1 (0 failures)"
```

The simulator build is signed ad hoc and needs no Apple account. To run on an iPhone, set up your own signing:

```sh
cp app/Local.xcconfig.example app/Local.xcconfig   # your DEVELOPMENT_TEAM and bundle ID prefix
cd app && xcodegen && open henge.xcodeproj
```

Each developer signs with their own Apple ID and certificate. `app/Local.xcconfig` is gitignored; never commit team IDs, certificates, or provisioning profiles.

CI ([.github/workflows/ci.yml](.github/workflows/ci.yml)) runs `make test` and builds the host app for the simulator on every pull request.

Build rules live in `mk/`: `config.mk` holds toolchain settings, `sources.mk` lists library sources,
and `libraries.mk`, `samples.mk`, `tests.mk`, and `app.mk` define their respective targets.
Compiler-generated dependencies rebuild only the C / assembly files affected by a header change.
Use a separate output directory when changing compiler flags, for example
`make B=build/debug CFLAGS='-O0 -g' test-vm test-vm-lifecycle`.
DEX rebuild scripts share the same `ANDROID_HOME` default as Make and stop on compiler failures.

## Repository layout

| Path | Contents |
| --- | --- |
| `include/henge/` | Public headers: `henge.h` (converter/runtime contract), `vm_host.h` (Java Activity host), `dex_check.h` (Java reference check), `jni.h` (JNI ABI), `elf64.h` (ELF64 definitions) |
| `convert/` | ELF → Mach-O converter library (C, no dependencies): ELF validation, instruction scan, patch island (`island.c`), Mach-O writer, manifest, ad-hoc and CMS signer |
| `convert/main.c` | `henge-convert` CLI (not part of the library) |
| `apk/` | APK reader and CLI. `apk.c` and `zip.c` handle archive access, `axml.c` reads manifests, and `resources.c` and `string_pool.c` resolve app names |
| `runtime/` | Process, thread and syscall support. `linker/` finds libraries and handles images and relocations, `android/` provides NDK services (one file per API: log, looper, input, touches, keys, gamepad, window, configuration, assets), `shim/` contains bionic adapters (`shim_pthread.c`, `shim_posix.c`, `shim_locale.c`, `shim_printf.c`) and `generated/` holds generated libc and GLES wrappers |
| `app/` | iOS host app (SwiftUI), generated by XcodeGen from `project.yml` |
| `app/HengeHost/` | `App/` (entry, tabs), `Features/{Library,Diagnostics,Signing}/`, `Features/Library/Data/` (catalog and storage), `Core/APK/` (metadata, preparation and compatibility), `Core/Launch/` (guest execution), `Platform/` (EGL on EAGL, AAudio on AudioUnit), `Shared/` |
| `vm/` | Dalvik interpreter. `lifecycle.c` owns the VM, `threads.c` runs threads and the interpreter lock, `monitors.c` implements monitors, `class_load.c` builds classes from DEX data, `class.c` resolves members and dispatches, `interp.c` / `arith.h` / `opcodes.h` execute bytecode, `jni/` is the JNI bridge, `host/` runs an Activity, `dex/` reads DEX files (`descriptors.c` interns signatures and registers methods, `dex_check.c` lists missing references), and `natives/` implements built-in methods (one file per topic). `core/` and `android/` contain class libraries and their DEX build scripts. `tests/` contains Java and Kotlin test code and its DEX build scripts |
| `samples/` | Test `.so` sources built with the NDK (`lib*/`), sample APK manifests (`apk*/`), `kcatch/` Kotlin sample game for henge-vm |
| `tests/` | Converter / runtime integration, APK parsing / indexed lookup, VM execution / lifecycle tests |
| `mk/` | Build configuration, library sources, samples, tests and iOS app targets |
| `scripts/` | Reviewed libc/GLES/JNI generators, DEX reference scanner, Xcode pre-build phase, simulator runner used by `make app-run`, dex embedding, shared JDK / SDK setup for the dex build scripts |
| `docs/` | Design docs and images |
| `research/` | Background research |

## Documents

| Path | Contents |
| --- | --- |
| [docs/architecture.md](docs/architecture.md) | Overall design, components, runtime flow |
| [docs/m1-elf-to-macho.md](docs/m1-elf-to-macho.md) | M1: ELF → Mach-O conversion and the mini linker |
| [docs/m2-patching.md](docs/m2-patching.md) | M2: instruction patching (`svc`, `tpidr_el0`, TLS) |
| [docs/roadmap.md](docs/roadmap.md) | Milestones, exit criteria, items to verify, current status |
| [research/abi-differences.md](research/abi-differences.md) | Android (AAPCS64 / bionic) vs Darwin arm64 differences and how to handle them |
| [research/prior-art.md](research/prior-art.md) | Prior projects and how henge differs |

## Disclaimer

henge is a **research project**. It exists to study how far Android native code can run on iOS within Apple's code-signing rules, and the docs and code are published for learning and discussion.

- **Use only software you have the right to run**: `.so` files you built yourself, or open-source / freely licensed APKs.
- **Do not use henge for piracy or abuse.** Do not distribute converted apps, bypass DRM, license checks, anti-cheat, or in-app purchases, or use it to violate any app's terms or anyone's rights.
- **Follow the rules that apply to you**: the licenses of the apps you run, Apple's and Google's terms, and the laws of your country. You are responsible for how you use henge.
- henge is **not affiliated with or endorsed by** Apple or Google. Android is a trademark of Google LLC; iPhone and iOS are trademarks of Apple Inc.
- henge is experimental and provided **as is, without warranty of any kind**. It may crash, lose data, or stop working with any iOS update.

If you find henge being used for abuse, or believe something here infringes your rights, please open an issue.

## Credits

- The Android robot in [the hero artwork](docs/images/hero.png) and [the Library illustration](app/HengeHost/Assets.xcassets/LibraryArt.imageset/library.jpg) is reproduced or modified from work created and shared by Google and used according to terms described in the [Creative Commons 3.0 Attribution License](https://creativecommons.org/licenses/by/3.0/).
