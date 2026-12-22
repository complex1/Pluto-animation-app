# Stroke performance in the editor

Use this test to investigate a pen that begins to trail the cursor after several drawings. It opens the full editor offscreen, creates one HD or 4K raster drawing per frame and sends tablet events through the canvas. The timeline, layer thumbnails, brush controls, onion skins and Undo history stay active. The output contains an editable `Stroke load.celproj` folder and a machine-readable `report.json`.

![Pen-move latency from frames 1–30 with five onion skins](stroke-latency.svg)

## Repeat the test

Build a [Release version of Pluto](SETUP.md). Run each measurement separately on an otherwise idle machine. On macOS, run these commands from the repository root. On Linux, set `exe=build/dev/Pluto` instead.

```sh
exe=build/dev/Pluto.app/Contents/MacOS/Pluto
out=$(mktemp -d "$PWD/build/strokes-XXXXXX")
mkdir "$out/home"
run_stroke_test() {
  scale=$1
  name=$2
  shift 2
  env HOME="$out/home" CFFIXED_USER_HOME="$out/home" QT_QPA_PLATFORM=offscreen \
    QT_SCALE_FACTOR="$scale" "$exe" --self-test strokes "$out/$name" "$@"
}
run_stroke_test 1 measured 30 2000 5 40 6
python3 tools/verify_stroke_bench.py "$out/measured/report.json" --budget-ms 16.67

run_stroke_test 2 continuous 20 2000 5 1 6 --overlap
python3 tools/verify_stroke_bench.py "$out/continuous/report.json" --budget-ms 16.67

run_stroke_test 1 plain 20 2000 0 40 0
python3 tools/verify_stroke_bench.py "$out/plain/report.json" --budget-ms 16.67
```

The executable accepts `--self-test strokes NEW_DIR FRAMES STROKES GHOSTS STRIDE BACKUP_EVERY [--overlap] [--brushes-4k|--studio-4k]`. Use a new output directory for each run. The helper above supplies the scale and directory name first.

| Input | Meaning |
| --- | --- |
| Frames | 1–30 preallocated blank drawings at 24 fps. The default canvas is 1920 × 1080. |
| Strokes | 1–10,000 strokes per drawing, using a seeded sequence of short curves with changing pressure and tilt. The default brush uses 16 px ink. |
| Ghosts | Number of previous drawings to show, 0–8. Five brings the overlay to full load on frame 6. |
| Stride | Wait for a Qt repaint on every point of the first stroke, every Nth stroke from there, and the last stroke. Use 1 for every event. All strokes use the same input and history code. |
| Backup interval | Request recovery every N frames and at the end. Zero disables recovery. These explicit checkpoints replace the normal 30-second timer so both builds save at the same positions. |
| `--overlap` | Request recovery halfway through a checkpoint frame, keep drawing and verify the captured revision at the frame boundary. The default requests recovery after the last stroke on that frame. |
| `--brushes-4k` | Switch to a 3840 × 2160 three-layer project. Cycle the standard Dry pastel (54 px), Wet wash (58 px) and Dual bristle (56 px) presets across drawings. |
| `--studio-4k` | Use the same 4K artwork and brush sequence with live Gaussian blur and drop shadow on the middle layer. |

To compare builds, keep the Qt version, display scale, fixture and checkpoint schedule identical. The verifier checks the drawing hash, counts, metrics and damaged area. Choose a timing budget suited to the machine. The example allows one 60 Hz refresh interval for each frame’s p95 and for returning control after a recovery request. The short CTest check uses structural assertions without a timing limit.

```sh
python3 tools/verify_stroke_bench.py "$out/measured/report.json" --before path/to/earlier/report.json
ctest --test-dir build/dev -R '^(stroke_load|stroke_load_4k|onion_render|performance|production_playback)$' --output-on-failure
```

## Reading the report

Each stroke contains a press, six moves and a release. The test verifies pen classification, point count, a new history revision and ink on each drawing. It checks Undo and Redo at the end, fingerprints the raster tiles and exposure ranges, saves the project and checks the fingerprint again after reopening it.

- `downMs`, `moveMs` and `upMs` measure event delivery through Qt repaint completion for the sampled events. Pending work drains before each sampled stroke. `dispatchMs` sums only event delivery time for all eight points of each stroke.
- `drawMs` includes the batched work, and `seekMs` measures a frame switch with repaint. The synthetic timestamps advance six milliseconds per point. The harness submits events as quickly as the editor accepts them.
- `backupCallMs` measures time on the UI thread to request a recovery write. `backupTotalMs` measures elapsed time until verification at the frame boundary, including any overlapping drawing time. `afterRequestMs` covers sampled events after that request through the end of the frame, even if the worker finishes earlier.
- `meanCanvasPercent` uses each sampled paint event’s bounding rectangle. `peakMiB` is the process high-water mark at each frame boundary where available. `peakAfterReloadMiB` also covers the final save and reload, with both copies in memory. `pngObjects` counts distinct PNGs in the new folder after deduplication.
- Offscreen timing excludes tablet hardware, the driver, compositor scheduling and physical display scanout. Effects on the active ink, mesh deformation, large hierarchies, playback and other devices need separate measurements.

## Apple M2 measurements

The comparison used an 8 GB Apple M2 Mac, macOS 26.5.1, Qt 6.12.1 and a Release build with optimization enabled. The same 30 drawings contained 60,000 strokes and 480,000 tablet events. At 1×, stride 40 measured 12,240 events through repaint. Both runs reopened successfully with identical exposure and pixel hashes across all 1,176 tiles.

| Frame | Visible previous drawings | Pen down p95, ms | Move p95, ms | Lift p95, ms | Recovery request, ms |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 0 | 2.57 → 1.10 | 0.073 → 0.064 | 2.89 → 1.38 | — |
| 5 | 4 | 11.71 → 1.25 | 6.879 → 0.098 | 13.24 → 1.48 | — |
| 6 | 5 | 15.63 → 1.28 | 9.044 → 0.104 | 15.65 → 1.55 | 1,126.60 → 0.037 |
| 12 | 5 | 13.89 → 1.21 | 8.345 → 0.101 | 13.67 → 1.53 | 2,535.30 → 0.027 |
| 18 | 5 | 13.52 → 1.31 | 8.858 → 0.106 | 14.24 → 1.57 | 3,645.28 → 0.029 |
| 24 | 5 | 13.90 → 1.30 | 8.381 → 0.104 | 14.07 → 1.54 | 5,030.60 → 0.027 |
| 30 | 5 | 16.14 → 1.27 | 9.410 → 0.104 | 16.11 → 1.53 | 6,203.83 → 0.033 |

Five prior drawings caused a steep increase in repaint cost through frame 6. Each small update rebuilt all visible onion images, and both ends of each stroke requested another full canvas repaint. Limiting onion rendering to the damaged region and preserving small updates for ordinary raster drawings reduced the mean painted area from 25.04% to 0.047%. The worst sampled event fell from 36.19 ms to 3.04 ms. Four events exceeded 25 ms before the changes and zero did afterward.

Recovery now uses one background worker with a copy-on-write snapshot. At frame 30 the write and verification still took 5.99 seconds. New strokes can proceed during that work. Closing, switching projects or symbols, manually saving or undoing back to a clean project may wait for the pending checkpoint. The manual project save took 5.77 seconds. Peak process memory at the measured boundaries rose from 478 to 576 MiB.

### Continuous input at 2×

A separate run submitted 40,000 strokes over 20 drawings and waited for each of 320,000 events to repaint. Recovery started halfway through frames 6, 12, 18 and 20. The editor accepted another 1,000 strokes on each of those frames while the test checked for stale recovery state.

| Event | Highest frame p95 | Highest frame p99 | Slowest event | Events over 25 ms |
| --- | ---: | ---: | ---: | ---: |
| Pen down | 2.68 ms | 3.36 ms | 33.56 ms | 2 |
| Move | 0.11 ms | 0.13 ms | 5.31 ms | 0 |
| Lift | 4.04 ms | 5.38 ms | 25.21 ms | 1 |

The three outliers occurred on frames 12, 14 and 19. Of the 32,000 events measured after recovery requests, the slowest took 17.44 ms. The test cannot identify the cause of individual outliers or establish physical pen-to-display latency.

### Control with onion skins and recovery disabled

At 1×, the 20-frame control used the same 2,000 strokes per drawing and stride 40. In the original build, p95 movement took 0.073 ms on frame 1, 0.079 ms on frame 6 and 0.075 ms on frame 20. With the updates, the corresponding values were 0.064, 0.067 and 0.063 ms. Frame 6 pen-down time fell from 2.86 to 1.11 ms and release time fell from 3.51 to 1.42 ms. Both control runs and the 2× continuous run produced identical artwork.

The control isolates the effect of accumulating previous drawings in the overlay. Reproducing a particular artist's delay would also require their canvas dimensions, active brush, layer stack, effects and display setup.

## Multilayer 4K tests

Use the `run_stroke_test` helper above. Each command creates a fresh project. The 4K runs draw on top of a held halo and sky. The edited layer has one exposure per frame. The short runs separate input processing, effects and drawing while recovery runs.

```sh
run_stroke_test 1 brushes 3 2000 2 20 0 --brushes-4k
run_stroke_test 1 effects 3 60 2 5 0 --studio-4k
run_stroke_test 2 retina 3 100 2 1 3 --overlap --studio-4k
run_stroke_test 1 studio 20 2000 5 40 10 --overlap --studio-4k
for run in brushes effects retina studio; do
  python3 tools/verify_stroke_bench.py "$out/$run/report.json" --budget-ms 16.67
done
```

### Brush and effect comparisons on the Apple M2

Each cell shows the original and updated times in milliseconds. The first column of timings covers all eight input events of a stroke with the filters off. The remaining columns use the short live-effects test with 13 fully measured strokes per brush. Movement and lift times include the Qt repaint. The small samples make these comparisons useful for spotting large stalls, with the longer run below providing more observations.

| Brush | Dispatch p95, filters off | Pen down p95, filters on | Move p95, filters on | Lift p95, filters on |
| --- | ---: | ---: | ---: | ---: |
| Dry pastel | 1.46 → 1.22 | 87.35 → 1.66 | 0.50 → 0.47 | 85.77 → 1.83 |
| Wet wash | 3.17 → 2.47 | 90.18 → 1.45 | 0.80 → 0.68 | 105.11 → 1.85 |
| Dual bristle | 2.10 → 1.87 | 99.75 → 1.47 | 0.70 → 0.59 | 96.13 → 1.96 |

The original editor recalculated the held layer’s blur and shadow on pen-down and release. It spent over 25 ms on 78 of 312 measured events. With the existing 64 MiB preview budget, Pluto can reuse the lower-layer pixels while the ink changes. All 312 events finished within 2 ms in the repeat run. Moving to the third frame took 17.7 ms, down from 95.1 ms. The cache drops a held result when the underlying drawing changes, parameters are animated or an effect varies with time. Grouped, transformed or rigged stacks retain the conservative redraw path.

Both comparisons produced matching hashes across all three layers and the effect settings before and after the changes. The 2× test measured all 2,400 input events through repaint, including another 50 strokes after the recovery request. The slowest event took 9.61 ms.

### Twenty drawings with five onion skins and live effects

![Stroke repaint times and frame changes with five previous drawings visible from frame six](stroke-4k.svg)

The 1× run sent 320,000 tablet events across 40,000 strokes. Of the 8,160 events timed through repaint, the slowest took 7.08 ms. The highest per-frame p95 was 1.95 ms on pen down, 0.89 ms on movement and 2.46 ms on release. Movement p95 was 0.75 ms on frame 5, 0.66 ms on frame 6 and 0.76 ms on frame 20. The three brushes rotate, so compare the same brush on frames 5 and 20. These times cover Qt rendering in a 1060 × 677 viewport. Physical tablet and display latency require hardware measurements.

| Operation | First 4K build | Updated build |
| --- | ---: | ---: |
| Slowest frame change | 185.86 ms | 74.14 ms |
| Recovery through verification on frame 10 | 26.80 s | 13.07 s |
| Recovery through verification on frame 20 | 61.07 s | 32.00 s |
| First manual save | 55.22 s | 25.68 s |
| Peak process footprint | 1.49 GiB | 1.50 GiB |

Both builds in this table include the brush fixes, reuse filtered pixels while drawing and support large projects. The updated build also reuses unchanged blur and shadow results across frame changes and compresses tiles with up to three low-priority workers. Both runs produced identical artwork and effect hashes after Undo, Redo and reopening. Peak footprint comes from macOS `/usr/bin/time -l`.

The two recovery requests returned to the editor within 0.032 ms each. Recovery time includes drawing the second half of the frame and waiting for the saved snapshot to pass validation. Manual save still blocks the editor, and reopening took 12.55 seconds. Switching frames with five previous drawings visible can also exceed a single display refresh.

The project contains 2,692 distinct PNGs. Older builds stop at 2,048 and cannot save the full workload. Pluto now supports up to 4,320 distinct image tiles and reference images, with identical images shared. Above 2,048 it writes project format 21, which requires an updated reader. Smaller projects keep their existing format. Keep a separate copy before expanding a project that must open on older versions.
