"""Generate numbered test signals and check decoded frame order and audio timing."""
import argparse
from array import array
import json
import math
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import wave
import zlib

FPS, RATE, W, H = 12, 48000, 320, 180
DIGITS = ("111101101101111", "010110010010111", "111001111100111", "111001111001111",
          "101101111001001", "111100111001111", "111100111101111", "111001001001001",
          "111101111101111", "111101111001111")


def chunk(tag, data):
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))


def pattern(idx, flash):
    # Eight-bit grayscale with a sync patch and a ten-bit code for automated checks.
    frame = bytearray([26]) * (W * H)

    def rectangle(x, y, w, h):
        for row in range(y, y+h):
            frame[row*W+x:row*W+x+w] = bytes([245]) * w

    if flash:
        rectangle(0, 0, 40, 40)
    for i, d in enumerate(f"{idx+1:03}"):
        for j, bit in enumerate(DIGITS[int(d)]):
            if bit == "1":
                rectangle(72+64*i+16*(j % 3), 42+16*(j//3), 16, 16)
    for bit in range(10):
        if idx & (1 << bit):
            rectangle(62+bit*20, 148, 14, 14)
    payload = b"".join(b"\x00" + frame[y*W:(y+1)*W] for y in range(H))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", W, H, 8, 0, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(payload)) + chunk(b"IEND", b""))


def run(*cmd):
    return subprocess.run([str(x) for x in cmd], check=True, stdout=subprocess.PIPE).stdout


def check(condition, what):
    if not condition:
        raise RuntimeError(what)


def probe(mode, path, seconds):
    path.mkdir(parents=True, exist_ok=True)
    count = FPS * seconds
    flashes = [FPS] if seconds == 3 else [FPS, count-FPS]
    for i in range(count):
        (path / f"frame-{i:04}.png").write_bytes(pattern(i, i in flashes))
    click = path / "sync.wav"
    pcm = bytearray(2*RATE*seconds)
    for f in flashes:
        for i in range(RATE//100):
            value = int(24000 * math.sin(2*math.pi*i*1000/RATE))
            struct.pack_into("<h", pcm, (f*RATE//FPS+i)*2, value)
    with wave.open(str(click), "wb") as out:
        out.setparams((1, 2, RATE, 0, "NONE", "uncompressed"))
        out.writeframes(pcm)

    info = {"fps": FPS, "pngFrames": count, "seconds": seconds, "flashFramesZeroBased": flashes,
            "status": "PNG + PCM only"}
    ffmpeg, ffprobe = shutil.which("ffmpeg"), shutil.which("ffprobe")
    if mode == "png" or not (ffmpeg and ffprobe):
        info["reason"] = "forced fallback" if mode == "png" else "FFmpeg or ffprobe unavailable"
        return info
    info["ffmpeg"] = run(ffmpeg, "-version").decode().splitlines()[0]
    listing = run(ffmpeg, "-hide_banner", "-encoders").decode()
    names = {r.split()[1] for r in listing.splitlines() if len(r.split()) >= 2 and len(r.split()[0]) == 6}
    info["listedEncoders"] = sorted(names.intersection(
        {"libx264", "h264_videotoolbox", "h264_nvenc", "hevc_videotoolbox", "libvpx-vp9",
         "ffv1", "aac", "pcm_s16le", "libopus", "prores_ks", "gif", "png", "apng"}))
    if not {"libx264", "aac"}.issubset(names):
        info["reason"] = "libx264 or AAC unavailable"
        return info
    movie = path / "sync.mp4"
    base = (ffmpeg, "-v", "error", "-nostdin")
    run(*base, "-y", "-framerate", FPS, "-start_number", 0, "-i", path / "frame-%04d.png",
        "-i", click, "-frames:v", count, "-c:v", "libx264", "-pix_fmt", "yuv420p",
        "-crf", 14, "-c:a", "aac", "-b:a", "128k", movie)
    meta = json.loads(run(ffprobe, "-v", "error", "-show_entries",
                          "stream=codec_name,duration,nb_frames:format=duration", "-of", "json", movie))
    info["streams"] = meta["streams"]
    info["decodedDuration"] = float(meta["format"]["duration"])
    check(abs(info["decodedDuration"]-seconds) < 1/FPS, "Duration differs by a frame or more")
    decoded = run(*base, "-i", movie, "-an", "-pix_fmt", "gray", "-f", "rawvideo", "-")
    check(len(decoded) == count*W*H, "Frame count mismatch")
    visual = []
    for i in range(count):
        offset = i*W*H
        code = sum(1 << bit for bit in range(10) if decoded[offset+155*W+69+20*bit] > 128)
        check(code == i, f"Expected frame {i}, got {code}")
        if decoded[offset+15*W+15] > 128:
            visual.append(i)
    check(visual == flashes, "Flash positions differ")
    audio = array("h", run(*base, "-i", movie, "-vn", "-ac", 1, "-ar", RATE, "-f", "s16le", "-"))
    if sys.byteorder != "little":
        audio.byteswap()
    check(abs(len(audio)-seconds*RATE) < RATE/FPS, "Decoded audio duration differs by a frame or more")
    offsets = []
    for f in visual:
        center = f*RATE//FPS
        index = next((k for k in range(center-RATE//4, center+RATE//4) if abs(audio[k]) > 5000), None)
        check(index is not None and abs(index-center) < RATE/FPS, "Audio onset outside frame")
        offsets.append(round(1000*(index-center)/RATE, 4))
    info.update(status="H.264 and AAC decoded", clickOffsetMs=offsets,
                decodedFrames=len(decoded)//(W*H), decodedSamples=len(audio))
    return info


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--mode", choices=["auto", "png"], default="auto")
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--seconds", type=int, default=3, choices=[3, 60])
    args = parser.parse_args()
    result = probe(args.mode, args.out, args.seconds)
    report = json.dumps(result, indent=2) + "\n"
    (args.out / "report.json").write_text(report, encoding="utf-8")
    print(report)
