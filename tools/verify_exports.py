"""Decode the Firefly GIF and ProRes MOV independently and compare every frame to the RGBA sequence."""
import argparse
from fractions import Fraction
from importlib.metadata import version
import json
from pathlib import Path
import subprocess

import numpy as np
from PIL import Image

SIZE = (640, 360)
COUNT = 24
FPS = 12
CUTOFF = 128


def check(ok, message):
    if not ok:
        raise ValueError(message)


def run(*args):
    return subprocess.run(args, check=True, stdout=subprocess.PIPE, timeout=60).stdout


def load_sequence(folder):
    files = sorted((folder / "Firefly").glob("*.png"))
    check([p.name for p in files] == [f"Firefly-{i:04d}.png" for i in range(1, COUNT + 1)],
          "Expected exactly Firefly-0001.png through Firefly-0024.png")
    images = []
    for path in files:
        with Image.open(path) as image:
            check(image.format == "PNG" and image.mode == "RGBA" and image.size == SIZE,
                  f"Expected a 640 × 360 RGBA PNG at {path}")
            images.append(np.asarray(image))
    frames = np.stack(images)
    counts = np.bincount(frames[..., 3].ravel(), minlength=256)
    partial = counts[1:255].sum()
    check(counts[0] and partial and counts[255], "Reference lacks transparent, translucent or opaque pixels")
    check(np.any(frames[0] != frames[COUNT // 2]), "No movement between the first and middle frames")
    print(f"PNG · {COUNT} frames · {SIZE[0]} × {SIZE[1]} RGBA · {counts[0]} transparent · "
          f"{partial} translucent · {counts[255]} opaque pixels")
    return frames


def verify_gif(path, frames):
    elapsed = color_error = covered = 0
    delays = []
    with Image.open(path) as image:
        check(image.format == "GIF" and image.size == SIZE and image.n_frames == COUNT,
              "GIF type, dimensions or frame count changed")
        check(image.info.get("loop") == 0, "GIF is not set to loop forever")
        for i, reference in enumerate(frames):
            image.seek(i)
            delay = image.info["duration"]
            delays.append(delay)
            elapsed += delay
            # GIF delays are in centiseconds. Check the cumulative clock to
            # catch drift that a per-frame delay tolerance alone would miss.
            check(delay in (80, 90) and abs(elapsed * FPS - (i + 1) * 1000) <= 5 * FPS,
                  f"GIF timing drift at frame {i + 1}, elapsed {elapsed} ms")
            actual = np.asarray(image.convert("RGBA"))
            visible = reference[..., 3] >= CUTOFF
            wrong = np.count_nonzero(actual[..., 3] != np.where(visible, 255, 0))
            check(not wrong, f"GIF frame {i + 1} has {wrong} incorrect alpha values")
            covered += int(visible.sum())
            color_error += int(np.abs(actual[visible, :3].astype(np.int16) - reference[visible, :3]).sum())
    check(elapsed == 2000, f"GIF duration changed to {elapsed} ms")
    mean = color_error / (3 * covered)
    print(f"GIF · {COUNT} frames · infinite loop · {elapsed} ms · {delays.count(80)} × 80 ms + "
          f"{delays.count(90)} × 90 ms · cutoff {CUTOFF} · 0 mask errors in {frames[..., 3].size} pixels · "
          f"visible mean RGB error {mean:.3f}/255")
    check(mean <= 12, "GIF palette or frame correspondence differs from the reference")


def verify_mov(path, frames):
    fields = ("stream=codec_name,codec_tag_string,profile,width,height,pix_fmt,avg_frame_rate,duration:"
              "frame=best_effort_timestamp_time")
    info = json.loads(run("ffprobe", "-v", "error", "-show_entries", fields, "-of", "json", path))
    check(len(info["streams"]) == 1, "Expected a single MOV video stream without audio")
    video = info["streams"][0]
    check(video["codec_name"] == "prores" and video["profile"] == "4444" and
          video["codec_tag_string"] == "ap4h" and video["pix_fmt"].startswith("yuva444"),
          "Expected ProRes 4444 with alpha")
    check((video["width"], video["height"]) == SIZE and Fraction(video["avg_frame_rate"]) == FPS
          and abs(float(video["duration"]) - COUNT / FPS) < 0.00001, "Incorrect MOV dimensions or timing")
    check(len(info["frames"]) == COUNT, "Unexpected MOV frame count")
    for i, metadata in enumerate(info["frames"]):
        check(abs(float(metadata["best_effort_timestamp_time"]) - i / FPS) < 0.00001,
              f"MOV timestamp mismatch on frame {i + 1}")
    data = run("ffmpeg", "-v", "error", "-nostdin", "-i", path, "-an", "-fps_mode", "passthrough",
               "-pix_fmt", "rgba", "-f", "rawvideo", "-")
    check(len(data) == frames.nbytes, "Unexpected MOV decoded frame size or count")
    decoded = np.frombuffer(data, dtype=np.uint8).reshape(frames.shape)
    alpha = decoded[..., 3]
    partial = np.count_nonzero((alpha > 0) & (alpha < 255))
    errors = np.abs(alpha.astype(np.int16) - frames[..., 3])
    # Straight RGB is undefined in transparent areas. Weight the codec's color
    # error by reference coverage so fully transparent RGB cannot hide a matte.
    color_error = 0
    for actual, reference in zip(decoded, frames):
        delta = np.abs(actual[..., :3].astype(np.int32) - reference[..., :3])
        color_error += int((delta * reference[..., 3:]).sum())
    mean = color_error / (3 * int(frames[..., 3].sum()))
    print(f"MOV · ProRes 4444 · {video['pix_fmt']} · {COUNT} frames at {FPS} fps · 2 s · no audio · "
          f"{partial} translucent pixels · mean alpha error {errors.mean():.4f}/255 · "
          f"maximum alpha error {errors.max()}/255 · coverage-weighted mean RGB error {mean:.3f}/255")
    check(partial and errors.max() <= 2, "MOV alpha differs by more than two levels")
    check(mean <= 8, "MOV color or frame correspondence differs from the reference")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path, help="Folder containing Firefly.gif, Firefly.mov and Firefly/")
    sample = parser.parse_args().folder.resolve()
    print(f"Pillow {version('Pillow')} · NumPy {np.__version__} · "
          f"{run('ffmpeg', '-version').decode().split(' Copyright')[0]}")
    references = load_sequence(sample)
    verify_gif(sample / "Firefly.gif", references)
    verify_mov(sample / "Firefly.mov", references)
