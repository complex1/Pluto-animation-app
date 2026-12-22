#!/usr/bin/env python3
"""Check an editor stroke-load run, optionally against a matching baseline."""

import argparse
import json
import math
import os
from pathlib import Path
import subprocess
import tempfile

PHASES = ("downMs", "moveMs", "upMs")
PRESETS = (("Dry pastel", 54), ("Wet wash", 58), ("Dual bristle", 56))


def require(condition, message):
    if not condition:
        raise ValueError(message)


def inspect(path, baseline=False, budget=None):
    report = json.loads(path.read_text(encoding="utf-8"))
    frames, strokes, stride = (report[k] for k in ("frames", "strokesPerFrame", "stride"))
    n = (strokes - 1) // stride + 1 + int((strokes - 1) % stride != 0)
    samples = report["pointsPerStroke"]
    rows = report["framesMeasured"]
    period = report["backupEvery"]
    require(len(rows) == frames > 0 and len(report["sha256"]) == 64, "Incomplete run")
    profile = report.get("profile", "hd")
    require(profile in ("hd", "studio-4k", "brushes-4k"), "Unknown brush workload")
    if profile != "hd":
        require((report["width"], report["height"], report["layers"]) == (3840, 2160, 3),
                "Expected three UHD layers")
    for frame, row in enumerate(rows, 1):
        require(row["frame"] == frame and row["ghosts"] == min(frame-1, report["previous"]),
                f"Frame or onion-skin count mismatch on frame {frame}")
        require(row["tiles"] > 0 and row["paints"] >= n * samples, f"Missing ink or paint on frame {frame}")
        if profile != "hd":
            require((row["brush"], row["diameter"]) == PRESETS[(frame - 1) % len(PRESETS)],
                    f"Wrong brush or diameter on frame {frame}")
        for key, count in (("dispatchMs", strokes), ("downMs", n), ("moveMs", n*(samples-2)), ("upMs", n)):
            timing = row[key]
            require(timing["count"] == count and
                    0 <= timing["p50"] <= timing["p95"] <= timing["p99"] <= timing["max"] < math.inf,
                    f"Invalid {key} on frame {frame}")
            if budget and key in PHASES:
                require(timing["p95"] <= budget, f"{key} p95 exceeded {budget} ms on frame {frame}")
        if period and (frame % period == 0 or frame == frames):
            require(0 < row["backupCallMs"] <= row["backupTotalMs"], f"No recovery on frame {frame}")
            if report.get("overlap"):
                require(row["afterRequestMs"]["count"] > 0, f"No input after recovery request on frame {frame}")
            if budget:
                require(row["backupCallMs"] <= budget, f"Recovery request exceeded {budget} ms on frame {frame}")
        if not baseline:
            require(0 < row["meanCanvasPercent"] < 2, f"Excessive redraw on frame {frame}")
    return report


def compare(before, after):
    require(before.get("profile", "hd") == after.get("profile", "hd"), "Different workload profiles")
    for field in ("frames", "strokesPerFrame", "pointsPerStroke", "stride", "previous", "backupEvery",
                  "platform", "dpr", "canvasWidth", "canvasHeight", "sha256"):
        require(before[field] == after[field], f"Different {field} between runs")
    require(before.get("overlap", False) == after.get("overlap", False), "Different checkpoint schedules")
    if "qt" in before:
        require(before["qt"] == after["qt"], "Different Qt versions")
    print("All drawing hashes match.")


def summarize(report):
    rows = report["framesMeasured"]
    print(f'{len(rows)} frames, {len(rows)*report["strokesPerFrame"]:,} strokes, '
          f'{sum(r[k]["count"] for r in rows for k in PHASES):,} measured events')
    print("Frame  Brush           Pen down p95   Move p95   Pen up p95   Recovery call   Peak MiB")
    for i, r in enumerate(rows, 1):
        if i in (1, 2, 3, 5, 6, len(rows)) or r["backupCallMs"]:
            print(f'{i:5}  {r.get("brush","Solid"):14} {r["downMs"]["p95"]:13.3f} {r["moveMs"]["p95"]:10.3f} '
                  f'{r["upMs"]["p95"]:12.3f} {r["backupCallMs"]:15.3f} {r["peakMiB"]:10.1f}')
    print(f'Worst event {max(r[k]["max"] for r in rows for k in PHASES):.3f} ms, '
          f'{sum(r[k]["over25ms"] for r in rows for k in PHASES)} over 25 ms')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("report", type=Path, nargs="?")
    parser.add_argument("--before", type=Path)
    parser.add_argument("--budget-ms", type=float, help="Per-frame p95 and recovery request ceiling")
    parser.add_argument("--smoke", type=Path, help="Run a short isolated editor regression test")
    parser.add_argument("--studio-4k", action="store_true", help="Exercise three textured brushes with live effects")
    args = parser.parse_args()
    if args.smoke:
        with tempfile.TemporaryDirectory() as temp:
            output = Path(temp) / "load"
            env = dict(os.environ, QT_QPA_PLATFORM="offscreen", HOME=temp, CFFIXED_USER_HOME=temp)
            fixture = (["3", "8", "2", "1", "3", "--overlap", "--studio-4k"] if args.studio_4k else
                       ["6", "20", "5", "1", "6", "--overlap"])
            subprocess.run([str(args.smoke.resolve()), "--self-test", "strokes", str(output), *fixture],
                           env=env, check=True)
            report = inspect(output / "report.json")
            require(report["profile"] == ("studio-4k" if args.studio_4k else "hd"), "Unexpected smoke fixture")
            summarize(report)
        return
    if args.studio_4k:
        parser.error("--studio-4k requires --smoke")
    if not args.report:
        parser.error("Supply report.json or --smoke EXECUTABLE")
    after = inspect(args.report, budget=args.budget_ms)
    if args.before:
        before = inspect(args.before, baseline=True)
        compare(before, after)
        summarize(before)
    summarize(after)


if __name__ == "__main__":
    try:
        main()
    except (KeyError, OSError, ValueError) as error:
        raise SystemExit(str(error))
