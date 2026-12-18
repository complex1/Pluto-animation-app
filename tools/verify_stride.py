"""Check the Stride rig, planted feet, scarf mesh, movie and optional reference PNGs."""
import argparse
import json
import math
from pathlib import Path

if __package__:
    from .verify_neon import FPS, HEIGHT, WIDTH, check, check_frames, check_movie
else:
    from verify_neon import FPS, HEIGHT, WIDTH, check, check_frames, check_movie


FRAMES = 144


def point(p):
    return len(p) == 2 and all(type(v) in (int, float) and abs(v) <= 131072 for v in p)


def positions(keys, name):
    """Sample Stride's linear two-component tracks independently of the app."""
    check(keys and keys[0][0] == 0 and keys[-1][0] == FRAMES - 1, f"Incomplete {name}")
    samples = []
    for frame, x, y, ease in keys:
        check(type(frame) is int and len(samples) <= frame < FRAMES and
              point((x, y)) and ease == 0, f"Invalid linear key in {name}")
        if samples:
            a, b = samples[-1]
            steps = frame - len(samples) + 1
            samples.extend((a + (x - a) * i / steps, b + (y - b) * i / steps)
                           for i in range(1, steps))
        samples.append((x, y))
    check(len(set(samples)) > 1, f"Static {name}")
    return samples


def check_skeleton(rig):
    bones = {b["id"]: b for b in rig["bones"]}
    check(1 <= len(bones) == len(rig["bones"]) <= 128, "Missing or duplicate bone IDs")
    rotations = translations = 0
    for ident, bone in bones.items():
        check(type(ident) is int and ident > 0 and bone["name"].strip() and
              point(bone["head"]) and point(bone["tail"]) and
              math.dist(bone["head"], bone["tail"]) >= .001, "Invalid rest geometry")
        seen = set()
        current = ident
        while current:
            check(current in bones and current not in seen, "Missing parent or cyclic hierarchy")
            seen.add(current)
            current = bones[current]["parent"]
        previous = -1
        for frame, degrees, easing, step in bone["rotation"]:
            check(type(frame) is int and previous < frame < FRAMES and
                  bone["minAngle"] <= degrees <= bone["maxAngle"] and
                  0 <= easing <= 10 and step >= 1, "Invalid rotation key")
            previous = frame
            rotations += 1
        if bone["translation"]:
            positions(bone["translation"], bone["name"])
            translations += len(bone["translation"])
    check(rotations and translations, "Expected keyed rotations and translations")

    driven = set()
    goals = 0
    planted = []
    check(len(rig["chains"]) == 2, "Expected two independent leg targets")
    for chain in rig["chains"]:
        check(chain["tip"] in bones and chain["count"] == 2 and point(chain["target"]) and
              1 <= chain["stretch"] <= 4 and type(chain["flip"]) is bool, "Invalid leg chain")
        shin = bones[chain["tip"]]
        check(shin["parent"] in bones, "Missing thigh")
        thigh = bones[shin["parent"]]
        check(thigh["parent"] in bones, "Missing hip root")
        hips = bones[thigh["parent"]]
        ids = {shin["id"], thigh["id"]}
        check(not driven.intersection(ids) and thigh["tail"] == shin["head"] and
              hips["parent"] == 0 and hips["head"] == thigh["head"], "Invalid leg hierarchy")
        driven.update(ids)
        targets = positions(chain["keys"], shin["name"] + " IK")
        goals += len(chain["keys"])
        walk = positions(hips["translation"], "hips")
        a, b = (math.dist(bone["head"], bone["tail"]) for bone in (thigh, shin))
        longest = run = 1
        for frame, ((dx, dy), target) in enumerate(zip(walk, targets)):
            pivot = (hips["head"][0] + dx, hips["head"][1] + dy)
            distance = math.dist(pivot, target)
            check(abs(a - b) - .04 <= distance <= (a + b) * chain["stretch"] + .04,
                  f"Unreachable {shin['name']} target on frame {frame + 1}")
            run = run + 1 if frame and target == targets[frame - 1] and walk[frame] != walk[frame - 1] else 1
            longest = max(longest, run)
        check(longest >= 19, f"Missing sustained foot contact on {shin['name']}")
        planted.append(longest)
    print(f"Rig · {len(bones)} bones · {rotations} rotation keys · {translations} translation keys")
    print(f"IK · {len(planted)} chains · {goals} target keys · longest contacts {planted} frames")
    return set(bones)


def check_mesh(mesh):
    vertices = mesh["vertices"]
    triangles = mesh["triangles"]
    check(3 <= len(vertices) <= 4096 and all(map(point, vertices)) and
          1 <= len(triangles) <= 8192, "Invalid mesh dimensions")
    seen, used = set(), set()
    for triangle in triangles:
        check(len(triangle) == 3 and all(type(i) is int and 0 <= i < len(vertices) for i in triangle),
              "Invalid triangle reference")
        face = tuple(sorted(triangle))
        (x, y), (u, v), (a, b) = (vertices[i] for i in face)
        check(face not in seen and abs((u - x) * (b - y) - (v - y) * (a - x)) >= 1e-7,
              "Repeated or degenerate triangle")
        seen.add(face)
        used.update(face)
    tracks = set()
    count = 0
    for index, keys in mesh["offsets"]:
        check(type(index) is int and index in used and index not in tracks, "Invalid vertex track")
        positions(keys, f"vertex {index}")
        count += len(keys)
        tracks.add(index)
    check(0 < count <= 65536, "Expected keyed vertex deformation")
    print(f"Mesh · {len(vertices)} vertices · {len(triangles)} triangles · "
          f"{len(tracks)} animated vertices · {count} offset keys")


def check_project(folder):
    doc = json.loads((Path(folder) / "Stride.celproj" / "manifest.json").read_text(encoding="utf-8"))
    check(doc["schema"] in (14, 15, 16), "Expected project schema 14–16")
    scene = doc["scenes"][doc["activeScene"]]
    check((doc["width"], doc["height"], doc["fps"], scene["length"]) ==
          (WIDTH, HEIGHT, FPS, FRAMES), "Unexpected scene dimensions or timing")
    rows = scene["layers"]
    rigs = [i for i, row in enumerate(rows) if "skeleton" in row]
    check(len(rigs) == 1, "Expected one character rig")
    start = rigs[0]
    group = rows[start]
    check(group["stack"]["group"] and group["visible"] and group["opacity"] > 0,
          "Expected a visible character group")
    # The camera follow is animated on both the rig and the bridge. A
    # stationary target would still slide if the two tracks differed.
    follow = [track for track in group["motion"] if track["channel"] == 0]
    check(len(follow) == 1 and any(follow[0] in row["motion"] and row["visible"]
                                   for row in rows if "bridge" in row["name"].casefold()),
          "Rig and bridge motion do not match")
    keys = follow[0]["keys"]
    check(len(keys) == 2 and keys[0][0] == 0 and keys[1][0] == FRAMES - 1 and
          keys[0][1] != keys[1][1] and all(k[2:] == [0, 1] for k in keys),
          "Expected keyed horizontal camera follow")
    print(f"Stride · {FRAMES} frames at {FPS} fps · {len(rows)} layers")
    ids = check_skeleton(group["skeleton"])
    bound = set()
    rigid = smooth = meshes = 0
    inside = False
    for i, row in enumerate(rows):
        if row["stack"]["depth"] <= group["stack"]["depth"]:
            inside = i == start
        if i == start or (not inside and "binding" not in row and "mesh" not in row):
            continue
        binding = row.get("binding", {})
        refs = binding.get("bones", [])
        check(inside and row["visible"] and row["opacity"] > 0 and not row.get("referenceOnly") and
              row.get("vector", {}).get("shapes") and refs and all(type(j) is int for j in refs) and
              len(refs) == len(set(refs)) and set(refs) <= ids, f"Invalid binding on {row['name']}")
        bound.update(refs)
        if "mesh" in row:
            check(binding["mode"] in (0, 1, 2, 3), "Mesh disconnected from the skeleton")
            check_mesh(row["mesh"])
            meshes += 1
        elif binding["mode"] == 3 and len(refs) == 1:
            rigid += 1
        else:
            check(binding["mode"] == 1 and len(refs) > 1, "Invalid smooth binding")
            smooth += 1
    check(bound == ids and rigid and smooth >= 2 and meshes, "Missing bound artwork")
    print(f"Bindings · {rigid} rigid · {smooth} smooth · {meshes} mesh")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path, nargs="?", default=Path("dist/P5-sample"))
    parser.add_argument("reference", type=Path, nargs="?", help="Directory of zero-based PNG renders")
    parser.add_argument("--renders", type=Path, help="Directory of zero-based PNG renders")
    args = parser.parse_args()
    check_project(args.folder)
    path = args.folder / "Stride.mp4"
    check_movie(path)
    if args.renders or args.reference:
        check_frames(path, args.renders or args.reference)
