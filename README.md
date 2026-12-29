<div align="center">

<img src="assets/brand/pluto-mark.png" alt="Pluto" width="88">

# Pluto

**A desktop 2D animation studio for frame-by-frame drawing, character rigs and motion graphics.**

[![Desktop builds](https://github.com/complex1/Pluto-animation-app/actions/workflows/desktop.yml/badge.svg)](https://github.com/complex1/Pluto-animation-app/actions/workflows/desktop.yml)
![Version](https://img.shields.io/badge/Pluto-1.38.1-875bed)
![C++](https://img.shields.io/badge/C%2B%2B-20-5b68a4)
![Qt](https://img.shields.io/badge/Qt-6.5%2B-297650)

[Website](https://complex1.github.io/Pluto-animation-app/) · [Handbook](docs/README.md) · [Pluto University](https://complex1.github.io/Pluto-animation-app/#/university) · [Sample projects](https://complex1.github.io/Pluto-animation-app/#/projects)

[Download for Apple silicon](https://complex1.github.io/Pluto-animation-app/downloads/Pluto-1.38.1-mac-arm64.zip) · [macOS](docs/SETUP.md#macos) · [Windows](docs/SETUP.md#windows) · [Linux](docs/SETUP.md#linux)

<img src="docs/releases/1.38.1/onion-transform.png" alt="A paper plane in Transform on frame 8 of Between flights. The previous pose is red and the next pose is blue.">

</div>

## New in Pluto 1.38.1

**Line up a pose without losing the frames around it.** Turn on [onion skin](docs/handbook/timeline.md#onion-skin), select a drawing and press **⌘/Ctrl + T**. The previous and next poses stay fixed while you move or resize the drawing. Use **Apply** or **Cancel** below the box. [See the Transform controls](docs/handbook/layers.md#pixel-transform).

**Bring your projects into one library.** In **Home → Settings**, choose a folder on your computer or an external drive. Then open **Projects → Import folder…** and pick your existing collection. Pluto copies the saved projects into your library, recreates their folders inside the app and skips unchanged projects on a repeat import. [See how to import, organize and back up a library](docs/Project-Library.md).

![Pluto Home showing the Projects grid, a sequence folder and the Import folder button](docs/releases/1.38.1/projects.png)

## What you can make

- **Hand-drawn animation.** Sketch with textured brushes, trace nearby drawings with onion skin, adjust timing in the exposure sheet and plan holds with spacing guides.
- **Character animation.** Build a skeleton, bind artwork, pin a foot with inverse kinematics and deform a scarf with a mesh.
- **Motion graphics.** Animate vector paths, type, camera moves and nested symbols. Key individual effects and adjust easing alongside the canvas.
- **Finished shots.** Mix audio and render an image sequence, an animated GIF or a movie. Install FFmpeg and FFprobe for media workflows.

| Preview a brush | Key an effect |
| --- | --- |
| ![Brush menu with stroke samples above the layer stack](website/media/ui/docs/p8.4/brush-picker.webp) | ![Animated lighting adjustments in a lantern scene](website/media/ui/docs/p8.4/grade.webp) |

## Try Pluto

[Watch the showreel](https://complex1.github.io/Pluto-animation-app/media/reel.mp4) or start with one of the 29 [editable projects](docs/README.md#sample-projects). Unzip a download, choose **Home → Projects → Import copy…** and select the entire `.celproj` folder. Name your practice copy and choose its destination. **Open project…** opens the original in place.

| [Golden hour](https://complex1.github.io/Pluto-animation-app/#/projects/golden-hour) | [Stride](https://complex1.github.io/Pluto-animation-app/#/projects/stride) | [Afterglow](https://complex1.github.io/Pluto-animation-app/#/projects/afterglow) |
| --- | --- | --- |
| ![Paper plane at sunset](website/media/projects/golden-hour.jpg) | ![Hiker on a mountain bridge](website/media/projects/stride.jpg) | ![Lantern over a river](website/media/projects/afterglow.jpg) |
| [Draw your first glint](docs/university/animation.md#animate-your-first-glint) | [Build a two-bone rig](docs/university/rigging.md#draw-a-two-bone-arm-rig) | [Animate an effect](docs/handbook/effects.md) |

The [artist handbook](docs/README.md) contains **82 tool guides** and **22 practical lessons**. Learn to [reuse symbols](docs/university/symbols.md), [edit exposures](docs/handbook/timeline.md) or [sync a sound to a frame](docs/university/audio.md#sync-a-sound-to-a-frame).

## Install and build

**Mac preview** · [Download 1.38.1 for Apple silicon](https://complex1.github.io/Pluto-animation-app/downloads/Pluto-1.38.1-mac-arm64.zip) · [SHA-256 checksum](website/downloads/SHA256SUMS) · [Qt notices](website/licenses/qt/README.txt)

The preview requires macOS 26 or later. It is locally signed and has not been notarized by Apple, so macOS may block it. It includes the Qt runtime. Install FFmpeg separately for movie workflows.

Clone the repository and follow the instructions for your operating system. Building Pluto requires a C++20 compiler, CMake 3.22+, a Qt 6.5+ desktop kit, zlib and SQLite 3.16+. Include Qt Network on macOS and Linux.

```sh
git clone https://github.com/complex1/Pluto-animation-app.git
cd Pluto-animation-app
```

| Platform | Setup |
| --- | --- |
| [macOS](docs/SETUP.md#macos) | Download the preview for Apple silicon or build with Apple Clang. |
| [Windows x64](docs/SETUP.md#windows) | Build with Visual Studio 2022, Qt MSVC and vcpkg. |
| [Linux x86-64](docs/SETUP.md#linux) | Build with GCC, Qt Widgets, zlib and SQLite. |

Pluto 1.38.1 passed all 164 tests at both 1× and 2× on Apple silicon. See the [Windows and Linux build results](https://github.com/complex1/Pluto-animation-app/actions/workflows/desktop.yml) and [platform limitations](docs/SETUP.md#platform-checks).

### Setup helper

After [installing dependencies](docs/SETUP.md#what-to-install), run the included setup helper from the repository root. It builds the editor, runs three smoke tests covering the editor, drawers and Home, and optionally extracts the sample projects into `dist/`. It skips existing project folders.

```sh
# macOS or Linux
python3 setup.py --samples
```

```powershell
# Windows, in Developer PowerShell with QTDIR and VCPKG_ROOT set
py -3 setup.py --samples
```

For a custom Qt installation, pass `--qt` followed by the desktop kit directory. If you already have the app, extract only the projects you want with `python3 tools/unpack_samples.py golden-hour stride`.

## Development

[Connect Pluto to Codex](integration/codex/README.md) on macOS or Linux to preview frames and edit rigs and symbols on the live canvas. Changes support native Undo.

With [AI Character Preparation](integration/codex/README.md#ai-character-preparation), give Codex one full-body drawing to preview the cutouts and create an editable rig, seven expressions and twelve lip-sync poses in Pluto.

The editor and compositor are in [src](src). [Tests](tests) run through CTest. [Tools](tools) include sample generators, media checks and performance probes. See [build and test instructions](docs/SETUP.md#testing) for the full suite.

The [website source](website/README.md) uses HTML, CSS and JavaScript. Open `website/index.html` locally or use the [published site](https://complex1.github.io/Pluto-animation-app/). See [website maintenance](website/README.md#hosting) for checks and deployment.

### Earlier releases

[1.37 · Pen controls and palette](docs/P10.7-P10.11.md) · [1.36 · Canvas shortcuts](docs/P10.2-P10.6.md) · [1.35 · Timing and trimming](docs/P10.1.md) · [1.34 · Keyframes and export](docs/P10.md) · [1.32–1.33 · Artwork, PSD and brushes](docs/P9.md)

### Project and third-party terms

The repository does not currently grant an open-source license for Pluto or its original artwork. [Third-party notices](website/licenses/) cover the bundled fonts, icons and Qt components. The Mac preview uses Qt Base 6.12.1 under LGPLv3. See the [Qt runtime notice](website/licenses/qt/README.txt) for source and library replacement information.
