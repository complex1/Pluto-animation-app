"""Verify Neon’s editable scene, exported tracks and optional native PNG renders."""
import argparse
from array import array
from fractions import Fraction
import json
import math
from pathlib import Path
import subprocess
import sys
import xml.etree.ElementTree as ET


WIDTH, HEIGHT, FPS, OUT_FPS = 1280, 720, 24, 36
SAMPLES = (0, 12, 45, 71, 110, 143)  # Zero-based scene frames.


def check(ok, message):
    if not ok:
        raise ValueError(message)


def check_project(folder):
    doc = json.loads((folder / "Neon.celproj" / "manifest.json").read_text(encoding="utf-8"))
    check(doc["schema"] in (12, 13, 14, 15, 16), "Expected project schema 12–16")
    scene = doc["scenes"][doc["activeScene"]]
    check((doc["width"], doc["height"], doc["fps"], scene["length"]) ==
          (WIDTH, HEIGHT, FPS, 144), "Unexpected scene dimensions or timing")
    layers = [layer for layer in scene["layers"] if layer["visible"]]
    vectors = [layer for layer in layers if "vector" in layer]
    titles = [layer for layer in layers if "title" in layer]
    check(len(titles) == 2, "Expected two visible, editable text rows")
    for layer in titles:
        title = layer["title"]
        check(title["text"].strip() and title["family"] and title["size"] > 0 and
              min(title["box"][2:]) > 0, "Empty title or invalid typography")
    paths = gradients = reveals = 0
    for layer in vectors + titles:
        start, duration, reverse, smooth = layer["reveal"]
        check(0 <= start < 144 and duration >= 0 and isinstance(reverse, bool) and
              isinstance(smooth, bool), "Invalid reveal settings")
        if duration >= 2:
            reveals += 1
        for shape in layer.get("vector", {}).get("shapes", []):
            path = shape["path"]
            check(path and path[0][0] == 0 and any(cmd[0] in (1, 2) for cmd in path),
                  "Missing editable path geometry")
            for cmd in path:
                check(len(cmd) == {0: 3, 1: 3, 2: 7}.get(cmd[0]) and
                      all(math.isfinite(n) for n in cmd[1:]), "Invalid point or cubic controls")
            paths += 1
            if "gradient" in shape:
                radial, x, y, u, v, first, last = shape["gradient"]
                check(isinstance(radial, bool) and (x, y) != (u, v) and len(first) == len(last) == 4,
                      "Invalid gradient handles or colors")
                gradients += 1
    check(gradients and reveals, "Expected gradients and animated reveals")
    route = ET.parse(folder / "Route.svg").getroot()
    check(any(node.tag.split("}")[-1] == "path" and node.get("d") for node in route.iter()),
          "Missing SVG route path")
    check(any("route" in row["name"].casefold() and row["vector"]["shapes"] and row["reveal"][1] >= 2
              for row in vectors), "Expected an editable route with animated trim")
    print(f"Neon · 144 frames at {FPS} fps · {len(vectors)} vector rows · {paths} paths · "
          f"{gradients} gradients · {len(titles)} text rows · {reveals} animated reveals")


def decode(path, *options):
    return subprocess.check_output(["ffmpeg", "-nostdin", "-v", "error", "-i", str(path), *options, "pipe:1"])


def check_movie(movie):
    streams = json.loads(subprocess.check_output([
        "ffprobe", "-v", "error", "-count_frames", "-show_streams", "-of", "json", str(movie)
    ]))["streams"]
    video, = [s for s in streams if s["codec_type"] == "video"]
    audio, = [s for s in streams if s["codec_type"] == "audio"]
    check((video["codec_name"], video["width"], video["height"], int(video["nb_read_frames"]),
           Fraction(video["avg_frame_rate"])) == ("h264", WIDTH, HEIGHT, 216, OUT_FPS),
          "Expected 216 H.264 frames at 36 fps and 1280 × 720")
    check((audio["codec_name"], audio["channels"], int(audio["sample_rate"])) == ("aac", 1, 44100),
          "Expected mono 44.1 kHz AAC")
    check(all(abs(float(s["duration"]) - 6) < .001 for s in (video, audio)), "Unexpected track duration")
    pcm = array("h", decode(movie, "-vn", "-f", "s16le"))
    if sys.byteorder == "big":
        pcm.byteswap()
    check(len(pcm) >= 6 * 44100 and max(map(abs, pcm)) > 100, "Incomplete or silent soundtrack")
    peak = 20 * math.log10(max(map(abs, pcm)) / 32768)
    print(f"Movie · 216 frames at {OUT_FPS} fps · six seconds · AAC peak {peak:.2f} dBFS")


def check_frames(movie, renders):
    # The exporter rounds each source timestamp to the nearest output frame,
    # with half frames rounded up. Read the first copy of each held picture.
    indices = [(frame * OUT_FPS + FPS // 2) // FPS for frame in SAMPLES]
    selection = "+".join(f"eq(n\\,{index})" for index in indices)
    rgb = ("-pix_fmt", "rgb24", "-f", "rawvideo")
    actual = decode(movie, "-an", "-vf", "select=" + selection, "-fps_mode", "passthrough", *rgb)
    size = WIDTH * HEIGHT * 3
    check(len(actual) == len(indices) * size, "Missing decoded frame")
    for i, (src, dst) in enumerate(zip(SAMPLES, indices)):
        expected = decode(renders / f"{src}.png", "-frames:v", "1", *rgb)
        check(len(expected) == size, f"Unexpected PNG dimensions at frame {src}")
        frame = actual[i * size:(i + 1) * size]
        # 4:2:0 chroma subsampling can blur saturated edges locally. Test
        # whole-frame error and the fraction of severely changed channels.
        errors = bytes(abs(a - b) for a, b in zip(frame, expected))
        mean = sum(errors) / size
        severe = sum(e > 40 for e in errors) / size
        print(f"Scene {src:3d} → MP4 {dst:3d} · mean RGB error {mean:.3f}/255 · above 40 {severe:.3%}")
        check(mean < 6 and severe < .025, f"Export differs from the scene at frame {src}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path, nargs="?", default=Path("dist/P4-sample"))
    parser.add_argument("reference", type=Path, nargs="?", help="Directory of zero-based PNG renders")
    parser.add_argument("--renders", type=Path, help="Directory of zero-based PNG renders")
    args = parser.parse_args()
    check_project(args.folder)
    path = args.folder / "Neon.mp4"
    check_movie(path)
    if args.renders or args.reference:
        check_frames(path, args.renders or args.reference)
