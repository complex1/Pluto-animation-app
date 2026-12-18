"""Validate the layered Lanterns scene, camera depth, effect tracks, soundtrack and H.264 frames."""
from array import array
from fractions import Fraction
from hashlib import sha256
from pathlib import Path
import argparse
import json
import math
import subprocess
import sys

if __package__:
    from .verify_neon import WIDTH, HEIGHT, FPS, OUT_FPS, check, decode
else:
    from verify_neon import WIDTH, HEIGHT, FPS, OUT_FPS, check, decode


SECONDS = 4
FRAMES = SECONDS * FPS
SAMPLES = (0, 17, 32, 47, 72, 95)
BLUR, ADJUST, SHADOW, PARALLAX = 0, 1, 8, 14


def animated(track, name):
    base, *keys = track
    check(math.isfinite(base) and len(keys) >= 2 and keys[0][0] == 0 and keys[-1][0] == FRAMES - 1,
          f"Incomplete track for {name}")
    previous = -1
    for frame, value, easing, step in keys:
        check(type(frame) is int and previous < frame < FRAMES and math.isfinite(value) and
              0 <= easing <= 10 and step == 1, f"Invalid key for {name}")
        previous = frame
    check(len(set(k[1] for k in keys)) > 1, f"Static values for {name}")
    return len(keys)


def check_project(folder):
    root = folder / "Lanterns.celproj"
    manifest = json.loads((root / "manifest.json").read_text(encoding="utf-8"))
    check(manifest["schema"] in (15, 16), "Expected project schema 15–16")
    scene = manifest["scenes"][manifest["activeScene"]]
    check((manifest["width"], manifest["height"], manifest["fps"], scene["length"]) ==
          (WIDTH, HEIGHT, FPS, FRAMES), "Unexpected dimensions or timing")
    rows = scene["layers"]
    check(all(r["visible"] for r in rows), "Unexpected hidden layer")
    check(sum(r.get("camera", False) for r in rows) == 1 and rows[0]["camera"], "Missing camera")
    camera = {t["channel"]: t for t in rows[0]["motion"]}
    pan = []
    for axis in (0, 1):
        t = camera[axis]
        animated([t["base"], *t["keys"]], "camera pan")
        pan.append(t["keys"][-1][1] - t["keys"][0][1])
    check(pan == [144, -32], "Unexpected camera travel")
    hero = rows[1]
    check(hero["stack"]["group"] and all(r["stack"]["depth"] == 1 for r in rows[2:6]),
          "Expected a group with separate lantern artwork")
    check(rows[3]["stack"]["clipped"] and not rows[4]["stack"]["clipped"] and
          len(rows[4]["vector"]["shapes"]) == 1, "Missing silk clipping base")
    grade, shadow = hero["effects"]
    check((grade["type"], shadow["type"]) == (ADJUST, SHADOW) and shadow.get("color") == "#ffff6c29",
          "Expected a color grade followed by a warm shadow")
    keys = animated(grade["params"][0], "hue") + animated(grade["params"][2], "brightness")
    keys += animated(shadow["params"][3], "shadow opacity")
    effects = [e for row in rows for e in row.get("effects", [])]
    check(all(e["enabled"] for e in effects), "Effects must be visible")
    blur, = [e for e in effects if e["type"] == BLUR]
    keys += animated(blur["params"][0], "focus")
    planes = [e["params"] for e in effects if e["type"] == PARALLAX]
    depths = {d[0] for d, _ in planes}
    check(len(depths) >= 5 and 100 in depths and all(origin == [48] for _, origin in planes),
          "Expected distinct depths with a shared reset frame")
    check(rows[-1]["effects"][0]["params"][0] == [100], "Moon must remain stationary")
    paths = sum(len(r["vector"]["shapes"]) for r in rows if "vector" in r)
    check(paths > 2000, "Missing editable scenery")
    clip, = scene["audio"]
    source = (root / "objects" / (clip["source"] + ".pcm")).read_bytes()
    check(sha256(source).hexdigest() == clip["source"] and len(source) == 2 * clip["count"] ==
          2 * SECONDS * 44100, "Missing or damaged soundtrack")
    print(f"Lanterns · {FRAMES} frames at {FPS} fps · {len(rows)} layers · {paths:,} vector paths")
    print(f"Motion · pan {pan[0]} px horizontally and {pan[1]} px vertically · {len(depths)} depth settings")
    print(f"Stack · {len(effects)} effects · {keys} parameter keys · clipping mask intact")


def check_movie(movie):
    metadata = subprocess.check_output(["ffprobe", "-v", "error", "-count_frames", "-show_streams",
                                        "-of", "json", movie])
    streams = json.loads(metadata)["streams"]
    video, = [s for s in streams if s["codec_type"] == "video"]
    audio, = [s for s in streams if s["codec_type"] == "audio"]
    count = int(video["nb_read_frames"])
    check((video["codec_name"], video["width"], video["height"], count, Fraction(video["avg_frame_rate"])) ==
          ("h264", WIDTH, HEIGHT, SECONDS * OUT_FPS, OUT_FPS), "Wrong H.264 resolution, frame count or rate")
    check((audio["codec_name"], audio["channels"], int(audio["sample_rate"])) == ("aac", 1, 44100),
          "Expected mono 44.1 kHz AAC")
    check(all(abs(float(s["duration"]) - SECONDS) < .001 for s in (video, audio)), "Track duration drift")
    pcm = array("h", decode(movie, "-vn", "-f", "s16le"))
    if sys.byteorder == "big":
        pcm.byteswap()
    check(len(pcm) >= SECONDS * 44100 and max(map(abs, pcm)) > 100, "Silent or incomplete movie audio")
    peak = 20 * math.log10(max(map(abs, pcm)) / 32768)
    print(f"Movie · {count} frames at {OUT_FPS} fps · {SECONDS} seconds · AAC peak {peak:.2f} dBFS")


def check_frames(movie, renders):
    indices = [(f * OUT_FPS + FPS // 2) // FPS for f in SAMPLES]
    selection = "+".join(f"eq(n\\,{i})" for i in indices)
    rgb = ("-pix_fmt", "rgb24", "-f", "rawvideo")
    actual = decode(movie, "-an", "-vf", "select=" + selection, "-fps_mode", "passthrough", *rgb)
    size = WIDTH * HEIGHT * 3
    check(len(actual) == size * len(SAMPLES), "Incomplete decoded frames")
    for i, (src, dst) in enumerate(zip(SAMPLES, indices)):
        ref = decode(renders / f"{src}.png", "-frames:v", "1", *rgb)
        check(len(ref) == size, f"Unexpected PNG dimensions at frame {src}")
        # The 100% depth plane should cancel translation from the camera.
        # Measure both edges of the moon on a scanline above the cloud bank.
        lit = [x for x in range(813, 1023) if ref[(152 * WIDTH + x) * 3 + 1] > 225]
        check(lit and abs(lit[0] - 839) <= 2 and abs(lit[-1] - 1000) <= 2,
              f"Moon moved or scaled with the camera at frame {src}")
        frame = actual[i * size:(i + 1) * size]
        errors = bytes(abs(a - b) for a, b in zip(frame, ref))
        mean, severe = sum(errors) / size, sum(e > 40 for e in errors) / size
        print(f"Scene {src:3d} → MP4 {dst:3d} · mean RGB error {mean:.3f}/255 · above 40 {severe:.3%}")
        check(mean < 6 and severe < .025, f"Movie differs from reference at frame {src}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path, nargs="?", default=Path("dist/P5.1-sample"))
    parser.add_argument("reference", type=Path, nargs="?", help="Directory of zero-based PNGs")
    parser.add_argument("--renders", type=Path, help="Directory of zero-based PNGs")
    args = parser.parse_args()
    check_project(args.folder)
    path = args.folder / "Lanterns.mp4"
    check_movie(path)
    if args.renders or args.reference:
        check_frames(path, args.renders or args.reference)
