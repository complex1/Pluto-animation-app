"""Check the original Stroll fixture's planted feet and exported audio."""
from array import array
import argparse
import json
import math
from pathlib import Path
import subprocess
import sys


def pcm(data):
    samples = array("h", data)
    if sys.byteorder == "big":
        samples.byteswap()
    return samples


def check_audio(project, scene):
    def sound(clip):
        key = clip["source"]
        if len(key) != 64 or not all(ch in "0123456789abcdef" for ch in key):
            raise ValueError("Invalid sound reference")
        if (clip["start"], clip["offset"], clip["count"], clip["muted"], clip["gainDb"]) != (0, 0, 352800, False, 0):
            raise ValueError("Expected the original eight-second untrimmed audio tracks")
        return pcm((project / "objects" / (key + ".pcm")).read_bytes())

    sources = [sound(clip) for clip in scene["audio"]]
    mixed = list(map(sum, zip(*sources)))
    actual = pcm(subprocess.check_output([
        "ffmpeg", "-v", "error", "-i", str(project.with_suffix(".mp4")), "-vn",
        "-ac", "1", "-ar", "44100", "-f", "s16le", "pipe:1"
    ]))
    if len(actual) != len(mixed) or len(actual) != 352800 or max(map(abs, mixed)) >= 32768:
        raise ValueError("Unexpected samples or clipping in the original mix")
    dot = sum(x*y for x, y in zip(actual, mixed))
    similarity = dot / math.sqrt(sum(x*x for x in actual) * sum(y*y for y in mixed))
    print(f"Audio at matching indices · {len(actual)} samples · similarity {similarity:.7f}")
    if similarity < .98:
        raise ValueError("Decoded AAC and source mix differ")


def check_walk(scene, walk):
    def keys(clip, name, channel):
        row = next(layer for layer in clip["layers"] if layer["name"] == name)
        return next(t["keys"] for t in row["motion"] if t["channel"] == channel)

    def speed(name):
        start, end = keys(scene, name, 0)
        if start[2] != 0 or end[0] != 191:
            raise ValueError("Expected linear travel over 192 frames")
        return (end[1] - start[1]) / (end[0] - start[0])

    stride = speed("June · Walk") - speed("Road · West")
    for side, offset in [("Right", 0), ("Left", 12)]:
        rotations = [keys(walk, side + " · " + name, 2) for name in ("Trouser", "Sock", "Boot")]
        height = keys(walk, side + " · Trouser", 1)
        error = 0.0
        for k in range(13):
            f = (k + offset) % 24
            upper, lower, boot = [math.radians(track[f][1]) for track in rotations]
            # The two 62 px links meet at the knee. Cancel the road's
            # travel to evaluate the planted foot in ground coordinates.
            x = -62 * (math.sin(upper) + math.sin(upper + lower))
            y = 99 + height[f % 12][1] + 62 * (math.cos(upper) + math.cos(upper + lower))
            error = max(error, abs(x + stride*k - 48), abs(y - 214), abs(upper + lower + boot))
        print(f"{side} foot · maximum contact error in pixels and radians · {error:.3g}")
        if error > 1e-9:
            raise ValueError("Foot slipped during the contact phase")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    project = parser.parse_args().folder / "Stroll.celproj"
    manifest = json.loads((project / "manifest.json").read_text())
    scene = manifest["scenes"][0]
    walk = next(s for s in manifest["symbols"] if s["scene"]["sceneName"] == "June · Walk")
    check_walk(scene, walk["scene"])
    check_audio(project, scene)
