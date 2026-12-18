"""Check Bloom’s editable morphs, gradient stops, soundtrack and optional reference frames."""
import argparse
import json
from pathlib import Path

# The two six-second samples share resolution, rates, reference frames and
# compression tolerances. Keep the movie checks identical for both releases.
if __package__:
    from .verify_neon import FPS, HEIGHT, WIDTH, check, check_frames, check_movie
else:
    from verify_neon import FPS, HEIGHT, WIDTH, check, check_frames, check_movie


def coordinate(value):
    return type(value) in (int, float) and abs(value) <= 131072


def element_count(commands):
    check(commands and commands[0][0] == 0 and any(cmd[0] in (1, 2) for cmd in commands),
          "Missing editable path geometry")
    count = 0
    for command in commands:
        check(len(command) == {0: 3, 1: 3, 2: 7}.get(command[0]) and
              all(coordinate(value) for value in command[1:]), "Invalid path coordinates")
        # A cubic occupies three QPainterPath elements, including both handles.
        count += 3 if command[0] == 2 else 1
    return count


def check_morph(layer, elements, length):
    seen = set()
    moving = total = 0
    for shape, point, keys in layer.get("morph", []):
        check(type(shape) is int and 0 <= shape < len(elements) and type(point) is int and
              0 <= point < elements[shape] and (shape, point) not in seen and keys,
              f"Invalid or duplicate point track in {layer['name']}")
        seen.add((shape, point))
        previous = -1
        positions = set()
        for frame, x, y, easing in keys:
            check(type(frame) is int and previous < frame < length and coordinate(x) and coordinate(y) and
                  type(easing) is int and 0 <= easing <= 10, f"Invalid point key in {layer['name']}")
            positions.add((x, y))
            previous = frame
        total += len(keys)
        moving += len(positions) > 1
    check(total <= 65536, "Point key limit exceeded")
    return moving, total


def check_gradient(values):
    check(len(values) in (7, 10), "Invalid gradient record")
    radial, x, y, u, v, first, last = values[:7]
    check(isinstance(radial, bool) and (x, y) != (u, v) and all(coordinate(n) for n in (x, y, u, v)),
          "Invalid gradient handles")
    stops, spread, conical = values[7:] if len(values) == 10 else ([], 0, False)
    check(isinstance(conical, bool) and spread in (0, 1, 2) and
          not (conical and (radial or spread)) and len(stops) <= 30, "Invalid gradient options")
    previous = 0
    colors = [first, last]
    for offset, color in stops:
        check(previous < offset < 1, "Gradient stops must be strictly ordered")
        previous = offset
        colors.append(color)
    for color in colors:
        check(len(color) == 4 and all(type(c) is int and 0 <= c <= 65535 for c in color),
              "Invalid 16-bit gradient color")
    return bool(stops) and any(c[3] for c in colors) and any(c != first for c in colors)


def check_project(folder):
    doc = json.loads((folder / "Bloom.celproj" / "manifest.json").read_text(encoding="utf-8"))
    check(doc["schema"] in (13, 14, 15, 16), "Expected project schema 13–16")
    scene = doc["scenes"][doc["activeScene"]]
    check((doc["width"], doc["height"], doc["fps"], scene["length"]) ==
          (WIDTH, HEIGHT, FPS, 144), "Unexpected scene dimensions or timing")
    layers = [row for row in scene["layers"] if row["visible"] and row["opacity"] > 0
              and not row.get("referenceOnly", False)]
    vectors = [row for row in layers if "vector" in row and row["vector"]["shapes"]]
    check(len(vectors) >= 2, "Expected multiple visible vector rows")
    paths = animated = tracks = keys = gradients = multi = 0
    for row in vectors:
        shapes = row["vector"]["shapes"]
        elements = [element_count(shape["path"]) for shape in shapes]
        paths += len(shapes)
        moving, total = check_morph(row, elements, scene["length"])
        animated += moving > 0
        tracks += moving
        keys += total
        for shape in shapes:
            if "gradient" in shape:
                gradients += 1
                multi += check_gradient(shape["gradient"])
    check(animated >= 2, "Expected at least two visible rows with moving path points")
    check(multi >= 2, "Expected at least two visible gradients with intermediate stops")
    print(f"Bloom · 144 frames at {FPS} fps · {len(vectors)} vector rows · {paths} paths · "
          f"{gradients} gradients · {multi} multi-stop gradients")
    print(f"Morphs · {animated} animated rows · {tracks} moving points · {keys} point keys")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path, nargs="?", default=Path("dist/P4.1-sample"))
    parser.add_argument("reference", type=Path, nargs="?", help="Directory of zero-based PNG renders")
    parser.add_argument("--renders", type=Path, help="Directory of zero-based PNG renders")
    args = parser.parse_args()
    check_project(args.folder)
    path = args.folder / "Bloom.mp4"
    check_movie(path)
    if args.renders or args.reference:
        check_frames(path, args.renders or args.reference)
