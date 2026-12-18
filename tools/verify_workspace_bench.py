#!/usr/bin/env python3
"""Compare two workspace_bench runs. Timing changes never hide a pixel mismatch."""

import argparse
import json
from pathlib import Path

PHASES = ("first", "firstNavigator", "repeat", "repeatNavigator", "pan", "stroke")


def compare(before, after):
    for field in ("qt", "platform"):
        if before[field] != after[field]:
            raise ValueError(f"Different {field} in the two runs")
    if not before["runs"] or len(before["runs"]) != len(after["runs"]):
        raise ValueError("Missing scenes")
    checks = 0
    for old, new in zip(before["runs"], after["runs"]):
        for field in ("scene", "width", "height", "dpr", "fps"):
            if old[field] != new[field]:
                raise ValueError(f"Different {field} for {old['scene']}")
        print(f"\n{old['scene']} at {old['dpr']}x")
        print("Pass                 median ms before / after     p95 ms before / after")
        for phase in PHASES:
            a, b = old[phase], new[phase]
            if a["count"] != b["count"] or a["count"] <= 0:
                raise ValueError(f"Invalid sample count in {phase}")
            if not a["sha256"] or a["sha256"] != b["sha256"]:
                raise ValueError(f"Different pixels in {old['scene']} {phase}")
            print(f"{phase:<20} {a['medianMs']:10.3f} / {b['medianMs']:8.3f}"
                  f"      {a['p95Ms']:10.3f} / {b['p95Ms']:8.3f}")
            checks += b["count"]
        for result in (old, new):
            for suffix in ("", "Navigator"):
                if result["first" + suffix]["sha256"] != result["repeat" + suffix]["sha256"]:
                    raise ValueError(f"Repeat loop changed in {old['scene']} {suffix}")
    print(f"\nMatched all {checks} renders in the per-pass hashes.")
    if "peakProcessMiB" in before and "peakProcessMiB" in after:
        print(f"Peak process MiB before / after    {before['peakProcessMiB']:.1f} / "
              f"{after['peakProcessMiB']:.1f}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    args = parser.parse_args()
    try:
        compare(json.loads(args.before.read_text()), json.loads(args.after.read_text()))
    except (OSError, ValueError, KeyError) as error:
        parser.error(str(error))
