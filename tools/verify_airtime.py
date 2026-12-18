"""Check the packaged Airtime movie against its editable project using FFmpeg."""
from array import array
from bisect import bisect_right
from hashlib import sha256
import json
from math import log10, sqrt
from pathlib import Path
import subprocess
import sys


def check(ok, message):
    if not ok:
        raise ValueError(message)


def samples(raw):
    data = array("h", raw)
    if sys.byteorder == "big":
        data.byteswap()
    return data


def correlation(x, y):
    def dot(a, b):
        return sum(l * r for l, r in zip(a, b))
    return dot(x, y) / sqrt(dot(x, x) * dot(y, y))


def probe(path):
    return json.loads(subprocess.check_output([
        "ffprobe", "-v", "error", "-count_frames", "-show_streams", "-of", "json", str(path)
    ]))["streams"]


def verify(root):
    project = root / "Airtime.celproj"
    movie = root / "Airtime.mp4"
    doc = json.loads((project / "manifest.json").read_text(encoding="utf-8"))
    scene = doc["scenes"][0]
    by_id = {item["id"]: item["scene"] for item in doc["symbols"]}
    check(doc["fps"] == 24 and scene["length"] == 192, "Unexpected scene clock")
    guide = scene["layers"][0]
    pictures = by_id[guide["instance"]["source"]]["layers"][0]["videoFrames"]
    check(guide["referenceOnly"] and not guide["visible"] and len(pictures) == 48, "Guide mismatch")
    for digest in set(pictures):
        picture = (project / "objects" / (digest + ".jpg")).read_bytes()
        check(sha256(picture).hexdigest() == digest, "Damaged reference frame")
    stills, = probe(root / "Wave.mov")
    check(stills["r_frame_rate"] == "24/1" and stills["nb_read_frames"] == "48", "Guide clock mismatch")
    video, audio = probe(movie)
    check((video["codec_name"], video["width"], video["height"], video["nb_read_frames"],
           video["r_frame_rate"]) == ("h264", 1280, 720, "288", "36/1"), "Movie picture mismatch")
    check((audio["codec_name"], audio["channels"], audio["sample_rate"]) == ("aac", 1, "44100"),
          "Movie soundtrack mismatch")
    check(float(video["duration"]) == float(audio["duration"]) == 8, "Movie duration mismatch")
    print("Airtime 192 project frames, 288 exported frames, 8 seconds, 48 guide frames")
    pcm = samples(subprocess.check_output([
        "ffmpeg", "-v", "error", "-i", str(movie), "-vn", "-f", "s16le", "-"
    ]))
    total = 44100 * 8
    check(len(pcm) >= total, "Truncated audio")
    expected = [0.] * total
    dialogue = by_id["pip"]["audio"]
    check([c["start"] for c in dialogue] == [frame * 44100 // 24 for frame in (14, 66, 126)],
          "Dialogue placement mismatch")
    for clip in dialogue + scene["audio"]:
        raw = (project / "objects" / (clip["source"] + ".pcm")).read_bytes()
        check(sha256(raw).hexdigest() == clip["source"], "Damaged audio")
        sound = samples(raw)[clip["offset"]:clip["offset"] + clip["count"]]
        start = clip["start"]
        if clip in dialogue:
            score = correlation(sound, pcm[start:start + len(sound)])
            print(f'{clip["name"]}  Correlation at intended start {score:.4f}')
            check(score > .95, "Missing or misaligned dialogue")
        keys = clip.get("gainKeys", [[0, clip["gainDb"]]])
        indices = [pos for pos, _ in keys]
        for i, value in enumerate(sound):
            pos = i + clip["offset"]
            k = bisect_right(indices, pos)
            left, a = keys[max(0, k - 1)]
            right, b = keys[min(len(keys) - 1, k)]
            db = a if left == right else a + (b - a) * (pos - left) / (right - left)
            expected[start + i] += value * 10 ** (db / 20)
    score = correlation(expected, pcm[:total])
    print(f"Full mix correlation against independently evaluated gain keys {score:.5f}")
    print(f"Decoded peak {20 * log10(max(map(abs, pcm)) / 32768):.2f} dBFS")
    check(score > .98, "Unexpected mix or gain automation")


if __name__ == "__main__":
    verify(Path(sys.argv[1]) if len(sys.argv) > 1 else Path("dist/P3.5-sample"))
