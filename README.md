<div align="center">

<img src="assets/brand/pluto-mark.png" alt="Pluto" width="88">

# Pluto

**A desktop 2D animation studio for frame-by-frame drawing, character rigs and motion graphics.**

[![Desktop builds](https://github.com/complex1/Pluto-animation-app/actions/workflows/desktop.yml/badge.svg)](https://github.com/complex1/Pluto-animation-app/actions/workflows/desktop.yml)
![Version](https://img.shields.io/badge/Pluto-1.31.0-875bed)
![C++](https://img.shields.io/badge/C%2B%2B-20-5b68a4)
![Qt](https://img.shields.io/badge/Qt-6.5%2B-297650)

[macOS](docs/SETUP.md#macos) · [Windows](docs/SETUP.md#windows) · [Linux](docs/SETUP.md#linux) · [Troubleshooting](docs/SETUP.md#troubleshooting)

<img src="website/media/ui/docs/p8.4/ik.webp" alt="Pluto animating a character on a mountain bridge with IK controls, layers and the timeline visible">

</div>

## What you can make

- **Hand-drawn animation.** Sketch with textured brushes, trace nearby drawings with onion skin, adjust timing in the exposure sheet and plan holds with spacing guides.
- **Character animation.** Build a skeleton, bind artwork, pin a foot with inverse kinematics and deform a scarf with a mesh.
- **Motion graphics.** Animate vector paths, type, camera moves and nested symbols. Key individual effects and adjust easing alongside the canvas.
- **Finished shots.** Mix audio and render an image sequence, an animated GIF or a movie. Install FFmpeg and FFprobe for media workflows.

| Preview a brush | Key an effect |
| --- | --- |
| ![Brush menu with stroke samples above the layer stack](website/media/ui/docs/p8.4/brush-picker.webp) | ![Animated lighting adjustments in a lantern scene](website/media/ui/docs/p8.4/grade.webp) |

## Install and build

Clone the repository and follow the instructions for your operating system. Building Pluto requires a C++20 compiler, CMake 3.22+, a Qt 6.5+ desktop kit and zlib.

```sh
git clone https://github.com/complex1/Pluto-animation-app.git
cd Pluto-animation-app
```

| Platform | How to run | Compatibility |
| --- | --- | --- |
| [macOS](docs/SETUP.md#macos) | Apple Clang and Qt | Tested on Apple silicon, macOS 26.5.1 and Qt 6.12.1. Native audio output and microphone capture. |
| [Windows x64](docs/SETUP.md#windows) | Visual Studio 2022, Qt MSVC and vcpkg | Build from source. Audio preview uses ffplay. Microphone capture is unavailable. |
| [Linux x86-64](docs/SETUP.md#linux) | GCC, Qt Widgets and zlib | Build from source. Audio preview uses ffplay. Microphone capture is unavailable. |

[Desktop checks](https://github.com/complex1/Pluto-animation-app/actions/workflows/desktop.yml) build Windows and Linux configurations and run selected offscreen tests. Physical tablet, audio and native display behavior on these systems still need hands-on testing.

## Development

The editor and compositor are in [src](src). [Tests](tests) run through CTest. [Tools](tools) include sample generators, media checks and performance probes. See [build and test instructions](docs/SETUP.md#testing) for the full suite.
