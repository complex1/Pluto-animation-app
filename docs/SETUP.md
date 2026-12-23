# Build and run Pluto

Pluto is a native C++20 and Qt Widgets application. Start in the source folder that contains `CMakeLists.txt`, `src/` and `assets/`. The commands below keep generated files under `build/dev`. Choose a fresh build directory if you change compiler, architecture, Qt kit or CMake generator.

[macOS](#macos) · [Windows](#windows) · [Linux](#linux) · [Media support](#media-support) · [Testing](#testing) · [Sample projects](#sample-projects) · [Troubleshooting](#troubleshooting)

## What to install

| Component | Purpose |
| --- | --- |
| CMake 3.22 or newer and a C++20 compiler | Configure and build the application. Use a recent Apple Clang, MSVC or GCC toolchain. |
| [Qt 6.5 or newer](https://doc.qt.io/qt-6/get-and-install-qt.html) | Use a **desktop** kit that includes Core, Gui and Widgets, the corresponding platform plugins and JPEG support. On macOS and Linux include **Qt Network** for the built-in Codex connection. Using the connection is optional. Qt OpenGL enables the optional GPU probe. |
| zlib development files | Required at build time. CMake looks for `ZLIB::ZLIB`. |
| Python 3.9 or newer | Run the sample extraction script and enable additional media tests. Install it before configuring CMake if you want those tests. |
| [FFmpeg tools](https://ffmpeg.org/download.html) | Enable media import, movie export and, on Windows and Linux, audio preview. These are separate runtime executables. |

### Current source and packaged preview

Build from `main` for [Home and project folders](handbook/essentials.md#open-save-and-recover), [Shapes](handbook/drawing.md#shapes), timeline FPS editing, Line Boil and the HD and 4K drawing improvements. The downloadable Mac preview is an earlier build. For optional chat-driven editing on macOS or Linux, follow [Connect Pluto to Codex](../integration/codex/README.md) after building the editor.

### Tested configurations for 1.31.0

| System | Toolchain | Result |
| --- | --- | --- |
| macOS 26.5.1 on Apple silicon | Apple Clang, Qt 6.12.1 | All 134 tests in a clean build passed at both 1× and 2×. |
| Windows Server 2022 x64 | MSVC 19.44, Qt 6.8.3, vcpkg zlib | Editor built and all four selected offscreen tests passed. |
| Ubuntu 24.04 x86-64 | GCC 13.3, Qt 6.8.3, system zlib | Editor built and all four selected offscreen tests passed. |

The [Windows and Linux checks](https://github.com/complex1/Pluto-animation-app/actions/workflows/desktop.yml) now exercise the Shapes workspace alongside motion, transforms, the brush picker and inspector drawers. They use the manual CMake commands. Native display, audio and physical pen behavior still need verification on those platforms. The Debian steps below are provided for users of distribution packages and have not been tested on a Debian desktop.

## Setup helper

After installing the dependencies for your platform, you can use the [setup helper](../setup.py) in place of the manual CMake build and smoke tests. Run it from the root of the checkout. The helper uses an existing compiler, CMake, desktop Qt kit and zlib. It never installs packages or changes your system settings.

On Linux or macOS run `python3 setup.py --samples`. If Qt is installed in a custom location, set `QTDIR` as shown below or pass `--qt /path/to/kit`. On Windows use `py -3 setup.py --samples` in Developer PowerShell with `QTDIR`, `VCPKG_ROOT` and the runtime paths configured below. Install zlib with vcpkg first. Omit `--samples` to skip extraction. Use `-j 2` to reduce peak memory. See `python3 setup.py --help` for all options.

## macOS

Install Xcode Command Line Tools if needed with `xcode-select --install`. Wait for the installer to finish. The macOS build compiles Objective-C++ sources and links Apple frameworks from the SDK. With [Homebrew](https://brew.sh/) installed, run these commands in Terminal.

```sh
brew install cmake ninja qtbase zlib python ffmpeg
export QTDIR="$(brew --prefix qtbase)"
cmake -S . -B build/dev -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON \
  -DCMAKE_PREFIX_PATH="$QTDIR" -DZLIB_ROOT="$(brew --prefix zlib)"
cmake --build build/dev --target Pluto --parallel 4
open build/dev/Pluto.app
```

For a Qt installer kit, set `QTDIR` to its `macos` directory instead of the [Homebrew Qt prefix](https://formulae.brew.sh/formula/qtbase). Use matching Apple silicon or Intel libraries throughout. The bundle built above uses the installed Qt libraries. For a separate deployment copy, see [Qt deployment on macOS](https://doc.qt.io/qt-6/macos-deployment.html).

If media works only from Terminal, run the executable directly from the shell that can find FFmpeg.

```sh
./build/dev/Pluto.app/Contents/MacOS/Pluto
```

## Windows

These steps use **x64 Developer PowerShell for Visual Studio 2022** and the Visual Studio generator. Install the **Desktop development with C++** workload with MSVC v143, a Windows SDK and CMake. Install Python 3 with the Windows launcher for the sample commands below.

1. Choose the matching [Qt desktop kit for MSVC 2022 x64](https://doc.qt.io/qt-6/windows.html). The MinGW kit uses a different compiler and libraries.
2. Follow the [standalone vcpkg setup](https://learn.microsoft.com/en-us/vcpkg/get_started/get-started) through the bootstrap step. Use a standalone checkout that supports classic mode for the zlib command below.
3. Extract a Windows FFmpeg build containing `ffmpeg.exe`, `ffprobe.exe` and `ffplay.exe`. Choose a build linked from [FFmpeg downloads](https://ffmpeg.org/download.html).
4. Open Developer PowerShell at the Pluto source root. Adjust the three example locations to match your installations. `QTDIR` should contain both `bin` and `lib\cmake\Qt6`.

```powershell
$env:QTDIR = 'C:\Qt\6.8.3\msvc2022_64'
$env:VCPKG_ROOT = 'C:\Tools\vcpkg'
$ffmpegBin = 'C:\Tools\ffmpeg\bin'
& "$env:VCPKG_ROOT\vcpkg.exe" install zlib:x64-windows
$env:Path = "$env:QTDIR\bin;$env:VCPKG_ROOT\installed\x64-windows\bin;$ffmpegBin;$env:Path"

cmake -S . -B build/dev -G "Visual Studio 17 2022" -A x64 `
  "-DCMAKE_PREFIX_PATH=$env:QTDIR" `
  "-DCMAKE_TOOLCHAIN_FILE=$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" `
  -DVCPKG_TARGET_TRIPLET=x64-windows -DBUILD_TESTING=ON
cmake --build build/dev --config Release --target Pluto --parallel 4
.\build\dev\Release\Pluto.exe
```

Keep the same shell for testing. A new PowerShell session needs those paths again. The [vcpkg toolchain](https://learn.microsoft.com/en-us/vcpkg/users/buildsystems/cmake-integration) must be supplied on the first configure of that build directory. For a standalone folder, use the matching [windeployqt](https://doc.qt.io/qt-6/windows-deployment.html) on a copy of the executable. Include the required zlib DLL and Visual C++ runtime, and check media tools separately.

## Linux

### Debian 13 desktop

Debian 13 supplies [Qt 6.8 development files](https://packages.debian.org/trixie/qt6-base-dev), [platform plugins](https://packages.debian.org/trixie/qt6-qpa-plugins) and [Wayland support](https://packages.debian.org/trixie/qt6-wayland). On a desktop installation, run the following in a terminal.

```sh
sudo apt update
sudo apt install build-essential cmake ninja-build zlib1g-dev python3 ffmpeg \
  qt6-base-dev qt6-qpa-plugins qt6-wayland libxcb-cursor0 fonts-dejavu-core

cmake -S . -B build/dev -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build/dev --target Pluto --parallel 4
./build/dev/Pluto
```

### Ubuntu or a separately installed Qt kit

Check `apt-cache policy qt6-base-dev`. If the candidate is at least 6.5, the Debian steps above are a starting point for Ubuntu. If the package is older, install a newer Linux desktop kit from the [Qt Online Installer](https://doc.qt.io/qt-6/get-and-install-qt.html). The example uses the GCC 64-bit kit. Adjust the Qt directory and use a clean build path.

```sh
sudo apt update
sudo apt install build-essential cmake ninja-build zlib1g-dev python3 ffmpeg \
  libgl-dev libopengl-dev libxkbcommon-x11-0 libxcb-cursor0 libxcb-icccm4 \
  libxcb-image0 libxcb-keysyms1 libxcb-render-util0 libxcb-xinerama0 \
  libxcb-xkb1 libfontconfig1 fonts-dejavu-core
export QTDIR="$HOME/Qt/6.8.3/gcc_64"
cmake -S . -B build/dev -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DCMAKE_PREFIX_PATH="$QTDIR"
cmake --build build/dev --target Pluto --parallel 4
./build/dev/Pluto
```

Run the interactive editor inside an X11 or Wayland desktop session. The installed Qt kit and its platform plugins must match. If the kit has no Wayland plugin, use XWayland with `QT_QPA_PLATFORM=xcb ./build/dev/Pluto`. Qt documents the [X11 library dependencies](https://doc.qt.io/qt-6/linux-requirements.html) for minimal installations.

## Media support

Check the actual tools visible to the editor. On macOS and Linux, run the following.

```sh
ffmpeg -version
ffprobe -version
ffmpeg -hide_banner -encoders 2>&1 | grep -E 'libx264| aac |prores_ks'
```

On Linux also run `ffplay -version`. On Windows use PowerShell.

```powershell
Get-Command ffmpeg, ffprobe, ffplay
ffmpeg -hide_banner -encoders 2>&1 | Select-String 'libx264| aac |prores_ks'
```

| Feature | Runtime requirements |
| --- | --- |
| Drawing, saving, PNG sequences and GIF | Available without the FFmpeg executables. |
| Audio import | `ffmpeg` with a decoder for the selected input. |
| Video import | `ffmpeg` and `ffprobe`. Put both in the same directory on `PATH`. |
| MP4 export | `libx264` and `aac`. Transparent areas are composited over white. |
| Transparent MOV | `prores_ks` with alpha support, plus `aac` for sound. PNG sequences also preserve alpha. |
| Preview audio | macOS uses native playback. Windows and Linux start `ffplay` and time playback using elapsed time. Check sync on the target device. |
| Voice recording | macOS uses the system microphone permission when you start a recording. On Windows or Linux, record externally and choose **Sound → Import sound**. |

Pluto searches `PATH` for FFmpeg. On macOS it also checks `/opt/homebrew/bin` and `/usr/local/bin`. The Python media checks use `PATH` on every platform.

## Testing

The quick build above compiles just the application and its dependencies. Run a small editor check first, then build all default targets before running the full suite. CTest runs the editor checks using Qt’s offscreen platform plugin.

The [stroke load benchmark](STROKE_PERFORMANCE.md) creates a dense, editable animation and checks drawing latency, onion skins, background recovery and pixel fidelity. When Python is available, CTest runs short checks for HD (`stroke_load`) and multilayer 4K with textured brushes and live effects (`stroke_load_4k`).

**macOS and Linux**

```sh
ctest --test-dir build/dev -R '^(editor_smoke|drawer_workspace)$' --output-on-failure
cmake --build build/dev --parallel 4
ctest --test-dir build/dev --output-on-failure
QT_SCALE_FACTOR=2 ctest --test-dir build/dev -R '^(editor_smoke|drawer_workspace)$' --output-on-failure
```

**Windows**

```powershell
ctest --test-dir build/dev -C Release -R '^(editor_smoke|drawer_workspace)$' --output-on-failure
cmake --build build/dev --config Release --parallel 4
ctest --test-dir build/dev -C Release --output-on-failure
```

Use `ctest --test-dir build/dev -N` to see which tests CMake registered. Add `-C Release` on Windows. Test counts vary with Python availability and optional recorded input fixtures. Media checks may skip unavailable codecs or exercise the PNG fallback. Offscreen tests cannot confirm tablet input, microphone access, speaker latency or the native window layout.

For a focused Shapes check after building the tests, run `ctest --test-dir build/dev -C Release -R '^figure_' --output-on-failure`. The four tests cover geometry, canvas input, raster painting and the full editor. The editor test draws an editable sunset, captures the arc preview in `build/dev/figure-workspace.png`, then checks Undo, Redo and reopening.

For a manual smoke test, create a project, draw with **B**, add a drawing with **A** at frame 7 and play with **Space**. Save a copy, reopen it and export a PNG. If using a pen, inspect a pressure-varying stroke in **Input monitor**. For sound, import a short clip and compare playback with an exported MP4.

## Sample projects

Samples are optional for building and running CTest. To extract the bundled sample archives into `dist/`, run the matching command from the source root.

```sh
python3 tools/unpack_samples.py
```

```powershell
py -3 tools\unpack_samples.py
```

In Pluto choose **File → Open folder** and select a complete `.celproj` directory, such as `dist/P2.1-sample/Golden hour.celproj`. Use **File → Save as** to make a working copy. Keep the manifest, artwork and any embedded media together when moving projects.

## Troubleshooting

| Symptom | What to check |
| --- | --- |
| CMake cannot find Qt or reports an old version | Check for `lib/cmake/Qt6/Qt6Config.cmake` inside the kit. Set `CMAKE_PREFIX_PATH` to that kit’s root and reconfigure in a fresh directory. |
| Missing zlib or unresolved zlib symbols | Install the development package. On Windows confirm the vcpkg toolchain, x64 triplet and DLL location match the build. On macOS check `ZLIB_ROOT` and architecture. |
| Compilation stops under memory pressure | Repeat the build with `--parallel 2` or `--parallel 1`. |
| Windows is missing a DLL or cannot load the Windows platform plugin | Launch from the configured Developer PowerShell. Check `Qt6Widgets.dll`, `platforms/qwindows.dll`, zlib and the Visual C++ runtime. Avoid mixing Debug and Release files. |
| The window is invisible or a platform plugin fails | Clear a stale `QT_QPA_PLATFORM=offscreen` before interactive use. Set `QT_DEBUG_PLUGINS=1` for loader diagnostics. On Linux, check `DISPLAY` or `WAYLAND_DISPLAY` and the dependencies of your kit’s `libqxcb.so`. |
| Tests report missing executables | Build the default targets first. Match the CTest configuration to the build. If tests are absent, configure again with `-DBUILD_TESTING=ON`. |
| Export fails at the last step | Use a fresh output name in a writable folder. Pluto refuses to replace an existing destination. Linux uses a no-replace rename when available. Try a local filesystem if a mounted share rejects that operation. |
| A title changes when moved across systems | Install the same font family used by the project on each computer. Projects keep the family name. |
