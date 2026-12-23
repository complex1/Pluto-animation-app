<div align="center">

<img src="assets/brand/pluto-mark.png" alt="Pluto" width="88">

# Pluto

**A desktop 2D animation studio for frame-by-frame drawing, character rigs and motion graphics.**

[![Desktop builds](https://github.com/complex1/Pluto-animation-app/actions/workflows/desktop.yml/badge.svg)](https://github.com/complex1/Pluto-animation-app/actions/workflows/desktop.yml)
![Version](https://img.shields.io/badge/Pluto-1.31.0-875bed)
![C++](https://img.shields.io/badge/C%2B%2B-20-5b68a4)
![Qt](https://img.shields.io/badge/Qt-6.5%2B-297650)

[Website](https://complex1.github.io/Pluto-animation-app/) · [Handbook](docs/README.md) · [Pluto University](https://complex1.github.io/Pluto-animation-app/#/university) · [Sample projects](https://complex1.github.io/Pluto-animation-app/#/projects)

[macOS](docs/SETUP.md#macos) · [Windows](docs/SETUP.md#windows) · [Linux](docs/SETUP.md#linux) · [Troubleshooting](docs/SETUP.md#troubleshooting)

<img src="website/media/ui/docs/p8.4/ik.webp" alt="Pluto animating a character on a mountain bridge with IK controls, layers and the timeline visible">

</div>

## New in the source build

Pluto opens on [Home](docs/handbook/essentials.md#open-save-and-recover). Search **Recent** or browse **Projects**. Choose **Change folder…** to set where new projects go. In **Projects**, open a folder or create one with **New folder**, then choose **New project** to save your shot there. Click the Pluto logo or choose **File → Home** to return. **Back to editor** resumes your work.

Press **Shift + S** or choose **Draw → Shapes**. Pick Line, Arc, Rectangle, Square, Ellipse, Circle, Triangle or Polygon. For an arc, drag between the endpoints, release and click where the curve should pass. Press **Esc** to cancel.

[Shapes guide](docs/handbook/drawing.md#shapes) · [Download the editable Sunset study](https://complex1.github.io/Pluto-animation-app/downloads/Sunset.zip) · [Build the current source](docs/SETUP.md)

![A three-point arc over the sun in the Sunset vector study](website/media/ui/docs/shapes/arc.webp)

- Click [FPS on the timeline](docs/handbook/timeline.md#change-fps-and-keep-sound-in-sync) to retime a project and keep audio aligned.
- Use [Line Boil](docs/handbook/effects.md#line-boil-pixelate-halftone-and-turbulence) on held drawings, or [merge and rasterize layers](docs/handbook/layers.md).
- See the [HD and 4K drawing benchmarks](docs/STROKE_PERFORMANCE.md) for brush, onion skin and save performance. Projects above 2,048 distinct image tiles and reference images need the updated reader. Keep a copy before sharing with earlier builds.

The **1.31.0 Mac preview** predates these changes. Build from `main` to use the new tools.

## What you can make

- **Hand-drawn animation.** Sketch with textured brushes, trace nearby drawings with onion skin, adjust timing in the exposure sheet and plan holds with spacing guides.
- **Character animation.** Build a skeleton, bind artwork, pin a foot with inverse kinematics and deform a scarf with a mesh.
- **Motion graphics.** Animate vector paths, type, camera moves and nested symbols. Key individual effects and adjust easing alongside the canvas.
- **Finished shots.** Mix audio and render an image sequence, an animated GIF or a movie. Install FFmpeg and FFprobe for media workflows.

| Preview a brush | Key an effect |
| --- | --- |
| ![Brush menu with stroke samples above the layer stack](website/media/ui/docs/p8.4/brush-picker.webp) | ![Animated lighting adjustments in a lantern scene](website/media/ui/docs/p8.4/grade.webp) |

## Try Pluto

[Watch the showreel](https://complex1.github.io/Pluto-animation-app/media/reel.mp4) or start with one of the 29 [editable projects](docs/README.md#sample-projects). Unzip a download, choose **Open project…** on Home or **File → Open folder** in the editor and select the entire `.celproj` folder. Save a working copy before experimenting.

| [Golden hour](https://complex1.github.io/Pluto-animation-app/#/projects/golden-hour) | [Stride](https://complex1.github.io/Pluto-animation-app/#/projects/stride) | [Afterglow](https://complex1.github.io/Pluto-animation-app/#/projects/afterglow) |
| --- | --- | --- |
| ![Paper plane at sunset](website/media/projects/golden-hour.jpg) | ![Hiker on a mountain bridge](website/media/projects/stride.jpg) | ![Lantern over a river](website/media/projects/afterglow.jpg) |
| [Draw your first glint](docs/university/animation.md#animate-your-first-glint) | [Build a two-bone rig](docs/university/rigging.md#draw-a-two-bone-arm-rig) | [Animate an effect](docs/handbook/effects.md) |

The [artist handbook](docs/README.md) contains **81 tool guides** and **22 practical lessons**. Learn to [reuse symbols](docs/university/symbols.md), [edit exposures](docs/handbook/timeline.md) or [sync a sound to a frame](docs/university/audio.md#sync-a-sound-to-a-frame).

## Install and build

**Mac preview** · [Download 1.31.0 for Apple silicon](https://complex1.github.io/Pluto-animation-app/downloads/Pluto-1.31.0-mac-arm64.zip) · [SHA-256 checksum](website/downloads/SHA256SUMS) · [Qt notices](website/licenses/qt/README.txt)

The preview requires macOS 26 or later. It is locally signed and has not been notarized by Apple, so macOS may block it. It includes the Qt runtime. Install FFmpeg separately for movie workflows.

Clone the repository and follow the instructions for your operating system. Building Pluto requires a C++20 compiler, CMake 3.22+, a Qt 6.5+ desktop kit and zlib. Include Qt Network on macOS and Linux.

```sh
git clone https://github.com/complex1/Pluto-animation-app.git
cd Pluto-animation-app
```

| Platform | How to run | Previously verified for 1.31.0 |
| --- | --- | --- |
| [macOS](docs/SETUP.md#macos) | Download the preview or build with Apple Clang | Apple silicon, macOS 26.5.1, Qt 6.12.1. All 134 tests passed at 1× and 2×. |
| [Windows x64](docs/SETUP.md#windows) | Build with Visual Studio 2022, Qt MSVC and vcpkg | Windows Server 2022, MSVC 19.44, Qt 6.8.3. Editor built and four offscreen tests passed. |
| [Linux x86-64](docs/SETUP.md#linux) | Build with GCC, Qt Widgets and zlib | Ubuntu 24.04, GCC 13.3, Qt 6.8.3. Editor built and four offscreen tests passed. |

On Apple silicon, the current source passed 148 local tests, including three checks that use private input recordings. A second run at 2× display scale passed all 44 selected tests. [Desktop checks](https://github.com/complex1/Pluto-animation-app/actions/workflows/desktop.yml) cover motion, transforms, the brush picker, Shapes and inspector drawers. Windows and Linux use `ffplay` for audio preview. Native microphone capture is available on macOS only. Physical tablet, audio and display behavior on Windows and Linux still need hands-on testing.

### Setup helper

After [installing dependencies](docs/SETUP.md#what-to-install), run the included setup helper from the repository root. It builds the editor, runs two smoke tests and optionally extracts the sample projects into `dist/`. It skips existing project folders.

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

For chat-driven editing, see [Connect Pluto to Codex](integration/codex/README.md). The source build adds a live canvas connection on macOS and Linux with frame previews, character rigs, symbols and native Undo. The packaged 1.31.0 download predates this feature.

With [AI Character Preparation](integration/codex/README.md#ai-character-preparation), give Codex one full-body drawing to preview the cutouts and create an editable rig, seven expressions and twelve lip-sync poses in Pluto.

The editor and compositor are in [src](src). [Tests](tests) run through CTest. [Tools](tools) include sample generators, media checks and performance probes. See [build and test instructions](docs/SETUP.md#testing) for the full suite.

The [website source](website/README.md) uses HTML, CSS and JavaScript. Open `website/index.html` locally or use the [published site](https://complex1.github.io/Pluto-animation-app/). See [website maintenance](website/README.md#hosting) for checks and deployment.

### Project and third-party terms

The repository does not currently grant an open-source license for Pluto or its original artwork. [Third-party notices](website/licenses/) cover the bundled fonts, icons and Qt components. The Mac preview uses Qt Base 6.12.1 under LGPLv3. See the [Qt runtime notice](website/licenses/qt/README.txt) for source and library replacement information.
