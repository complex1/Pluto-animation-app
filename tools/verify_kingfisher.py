"""Validate Kingfisher's pastel layers, animated hierarchy, soundtrack and H.264 frames."""
import argparse
from base64 import b64decode
from hashlib import sha256
import json
from pathlib import Path

if __package__:
    from .verify_lanterns import FRAMES, SAMPLES, SECONDS, animated, check_movie
    from .verify_neon import WIDTH, HEIGHT, FPS, OUT_FPS, check, decode
else:
    from verify_lanterns import FRAMES, SAMPLES, SECONDS, animated, check_movie
    from verify_neon import WIDTH, HEIGHT, FPS, OUT_FPS, check, decode


def check_project(folder):
    preset = json.loads((folder / "Kingfisher.celbrush").read_text())
    check(preset["format"] == "celstudio-brush" and preset["version"] == 1 and preset["width"] == 35,
          "Invalid pastel preset")
    for key in ("tip", "grain"):
        tex = preset["brush"][key]
        pixels = b64decode(tex["pixels"], validate=True)
        check(sha256(pixels).hexdigest() == tex["sha256"] and len(pixels) == tex["width"] * tex["height"],
              f"Damaged {key} texture")
    palette = json.loads((folder / "Kingfisher.celpalette").read_text())
    check(palette["format"] == "celstudio.palette" and palette["version"] == 1
          and len(palette["swatches"]) == 28 and ["#FF876A", "#FFE5A0"] in palette["swatches"],
          "Missing practice colors")
    root = folder / "Kingfisher.celproj"
    manifest = json.loads((root / "manifest.json").read_text(encoding="utf-8"))
    check(manifest["schema"] in (15, 16), "Expected project schema 15–16")
    scene = manifest["scenes"][manifest["activeScene"]]
    check((manifest["width"], manifest["height"], manifest["fps"], scene["length"]) ==
          (WIDTH, HEIGHT, FPS, FRAMES), "Unexpected dimensions or timing")
    rows = scene["layers"]
    check(all(row["visible"] for row in rows), "Unexpected hidden layer")
    top = rows[0]
    drawing, = top["drawings"]
    artwork, = drawing["artwork"]
    check(top["name"] == "Pastel · Try here" and (drawing["begin"], drawing["end"]) == (0, FRAMES)
          and not artwork["tiles"] and all(item["visible"] and not item["locked"] and
          not item["alphaLocked"] and item["opacity"] == 1 for item in (top, artwork)),
          "Practice layer must be empty, editable and held across all frames")

    def asset(digest, extension):
        data = (root / "objects" / (digest + extension)).read_bytes()
        check(sha256(data).hexdigest() == digest, f"Damaged asset {digest}")
        return data

    tiles = set()
    sheets = [row for row in rows[1:] if row["drawings"]]
    for sheet in sheets:
        drawing, = sheet["drawings"]
        art, = drawing["artwork"]
        check(art["tiles"] and (drawing["begin"], drawing["end"]) == (0, FRAMES),
              f"Incomplete painted sheet {sheet['name']}")
        for _, digest in art["tiles"]:
            check(asset(digest, ".png").startswith(b"\x89PNG\r\n\x1a\n"), "Expected a PNG tile")
            tiles.add(digest)
    check(len(sheets) == 9 and len(tiles) >= 45, "Missing textured artwork")
    paths = sum(len(row["vector"]["shapes"]) for row in rows if "vector" in row)
    check(paths >= 400, "Missing editable petals, pollen or moving reflections")

    camera, = [row for row in rows if row.get("camera")]
    zoom = [track["keys"] for track in camera["motion"] if track["channel"] in (3, 4)]
    check(len(zoom) == 2 and zoom[0] == zoom[1] and [k[1] for k in zoom[0]] == [97, 91],
          "Expected a uniform camera push")
    keys = sum(animated([t["base"], *t["keys"]], row["name"])
               for row in rows for t in row["motion"] if t["keys"])
    check(keys >= 140, "Missing motion tracks")
    parts = {row["name"].split(" · ")[0]: row for row in rows}
    for child, parent in (("Eye", "Crown"), ("Bill", "Crown"), ("Crown", "Breast"),
                          ("Wing", "Breast"), ("Tail", "Breast")):
        check(parts[child]["parent"] == parts[parent]["id"], f"Detached {child}")
    blink, = [t for t in parts["Eye"]["motion"] if t["channel"] == 4]
    check([k[0] for k in blink["keys"] if k[1] < 10] == [16, 56], "Missing blink animation")
    clip, = scene["audio"]
    check(len(asset(clip["source"], ".pcm")) == 2 * clip["count"] == 2 * SECONDS * 44100,
          "Unexpected soundtrack length")
    print(f"Kingfisher · {FRAMES} frames at {FPS} fps · {len(rows)} layers · {keys} motion keys")
    print(f"Artwork · {len(sheets)} painted sheets · {len(tiles)} PNG tiles · {paths} vector paths")


def check_plumage(rgb, src):
    # The camera moves slightly. These crops stay over the blue crown and orange breast.
    def pixels(left, top, w, h):
        for y in range(top, top + h):
            i = (y * WIDTH + left) * 3
            for x in range(i, i + w * 3, 3):
                yield rgb[x], rgb[x + 1], rgb[x + 2]

    cool = sum(b > r + 80 and g > r + 60 for r, g, b in pixels(465, 92, 224, 112))
    warm = sum(r > b + 90 and r > g + 30 for r, g, b in pixels(590, 326, 82, 87))
    check(cool > 5000 and warm > 3500, f"Lost plumage color at frame {src}")
    # Contrast on neighboring pixels distinguishes feather texture from a solid fill.
    detail = [g for _, g, _ in pixels(609, 340, 44, 48)]
    contrast = sum(abs(a - b) for a, b in zip(detail, detail[1:])) / len(detail)
    check(contrast > 7, f"Missing pastel texture at frame {src}")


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
        check_plumage(ref, src)
        frame = actual[i * size:(i + 1) * size]
        errors = bytes(abs(a - b) for a, b in zip(frame, ref))
        mean, severe = sum(errors) / size, sum(e > 40 for e in errors) / size
        print(f"Scene {src:3d} → MP4 {dst:3d} · mean RGB error {mean:.3f}/255 · above 40 {severe:.3%}")
        check(mean < 6 and severe < .025, f"Movie differs from reference at frame {src}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path, nargs="?", default=Path("dist/P6-sample"))
    parser.add_argument("reference", type=Path, nargs="?", help="Directory of zero-based PNGs")
    parser.add_argument("--renders", type=Path, help="Directory of zero-based PNGs")
    args = parser.parse_args()
    check_project(args.folder)
    path = args.folder / "Kingfisher.mp4"
    check_movie(path)
    if args.renders or args.reference:
        check_frames(path, args.renders or args.reference)
