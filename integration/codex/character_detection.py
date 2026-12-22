"""On-device landmark suggestions for an upright, single character.

Coordinates inside this module are oriented working pixels. The public guides
are normalized to 0..1000 over the *uncropped* source. Left is screen left.
"""

import base64
import io
import json
import math
import subprocess
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageOps

SIDES = ("left", "right")
JOINTS = ("crown", "neck", "pelvis") + tuple(
    side + limb for side in SIDES for limb in ("Shoulder", "Elbow", "Wrist", "Hip", "Knee", "Ankle")
)
FEATURES = ("leftEye", "rightEye", "mouth", "leftBrow", "rightBrow")
PARTS = ("head", "torso") + tuple(
    side + limb for side in SIDES for limb in ("UpperArm", "Forearm", "Hand", "Thigh", "Shin", "Foot")
)


def png(image):
    out = io.BytesIO()
    image.save(out, "PNG", compress_level=3)
    return out.getvalue()


def read_image(data):
    with Image.open(io.BytesIO(data), formats=("PNG", "JPEG")) as file:
        if max(file.size) > 4096 or min(file.size) < 64:
            raise ValueError("Use a character drawing with each side between 64 and 4096 pixels.")
        if getattr(file, "is_animated", False):
            raise ValueError("Choose a single still drawing.")
        ImageOps.exif_transpose(file, in_place=True)
        original = file.size
        file.thumbnail((1280, 1280), Image.Resampling.LANCZOS)
        image = file.convert("RGBA")
        image.info.clear()
        return image, original


def vision(image, need_mask):
    helper = Path(__file__).with_name("vision_character")
    if sys.platform != "darwin" or not helper.is_file():
        return {}
    try:
        run = subprocess.run(
            [str(helper)] + (["--mask"] if need_mask else []),
            input=png(image),
            capture_output=True,
            timeout=15,
            check=True,
        )
        result = json.loads(run.stdout)
        return result if isinstance(result, dict) else {}
    except (OSError, ValueError, subprocess.SubprocessError):
        return {}


def _runs(row):
    return np.flatnonzero(np.diff(np.r_[False, row, False])).reshape(-1, 2)


def _components(binary):
    """Extract candidate ink islands as horizontal runs. Limit work on noisy scans."""
    groups, parents, previous = [], [], []

    def root(k):
        while parents[k] != k:
            parents[k] = parents[parents[k]]
            k = parents[k]
        return k

    for y, row in enumerate(binary):
        next_row = []
        i = 0
        for start, end in _runs(row):
            a, b = int(start), int(end)
            k = len(parents)
            if k > 45000:
                return []
            parents.append(k)
            while i < len(previous) and previous[i][1] < a:
                i += 1
            j = i
            while j < len(previous) and previous[j][0] <= b:
                parents[root(previous[j][2])] = k
                j += 1
            next_row.append((a, b, k))
            groups.append((a, b, y))
        previous = next_row
    boxes = {}
    for k, (a, b, y) in enumerate(groups):
        label = root(k)
        x0, y0, x1, _, weight = boxes.get(label, (a, y, b, y, 0))
        boxes[label] = (min(a, x0), y0, max(b, x1), y + 1, weight + b - a)
    return list(boxes.values())


def _flat_backdrop(image):
    """Remove a light or dark matte reachable from the border, preserving internal whites."""
    small = image.copy()
    small.thumbnail((512, 512))
    rgb = np.asarray(small.convert("RGB"), dtype=np.int16)
    edge = np.vstack([rgb[0], rgb[-1], rgb[:, 0], rgb[:, -1]])
    median = np.median(edge, axis=0)
    if (abs(edge - median).max(1) < 20).mean() < 0.88:
        return None
    distance = abs(rgb - median).max(2)
    # floodfill modifies pixels in place. A borrowed NumPy buffer is read-only.
    matte = Image.fromarray(np.pad((distance <= 28).astype("uint8"), 1, constant_values=1)).copy()
    ImageDraw.floodfill(matte, (0, 0), 2)
    reach = Image.fromarray((np.asarray(matte)[1:-1, 1:-1] == 2).astype("uint8") * 255)
    # Keep the source resolution for the edge, even if the connectivity pass ran smaller.
    radius = max(1, math.ceil(image.width / small.width))
    reach = reach.resize(image.size, Image.Resampling.NEAREST).filter(ImageFilter.MaxFilter(radius * 2 + 1))
    contrast = abs(np.asarray(image.convert("RGB"), dtype=np.int16) - median).max(2)
    alpha = np.where(np.asarray(reach) > 0, np.clip((contrast - 10) * 10, 0, 255), 255)
    if np.mean(alpha > 128) > 0.97:
        return None
    return Image.fromarray(alpha.astype("uint8"))


def isolate(image, outline, notes):
    alpha = image.getchannel("A")
    transparent = alpha.histogram()[0] > image.width * image.height * 0.015
    matte = None if transparent or outline else _flat_backdrop(image)
    result = image.copy()
    if outline:
        cut = Image.new("L", image.size)
        ImageDraw.Draw(cut).polygon(outline, 255)
        matte = ImageChops.multiply(cut, alpha)
        # Run pose detection on the chosen figure, excluding other people.
        result.putalpha(matte)
    info = vision(result, not (transparent or matte is not None))
    if outline:
        method = "guided outline"
    elif transparent:
        matte, method = alpha, "source alpha"
    elif matte is not None:
        method = "border matte"
    elif info.get("mask"):
        with Image.open(io.BytesIO(base64.b64decode(info["mask"])), formats=["PNG"]) as mask:
            if mask.size != image.size:
                raise ValueError("Foreground mask size mismatch. Provide an outline.")
            matte = mask.convert("L")
        method = "Apple Vision foreground"
        notes.append("Check the automatic background cutout, especially hair and loose clothing.")
    else:
        raise ValueError(
            "I could not isolate one figure. Use preview_asset to trace its outline or supply transparent art."
        )
    if info.get("people", 0) > 1 and not outline:
        raise ValueError("Multiple poses detected. Trace a single figure with an outline.")
    result.putalpha(matte)
    if outline and info.get("people", 0) > 1:
        info = {}
    return result, info, method


def _middle(b):
    return (b[0] + b[2]) / 2, (b[1] + b[3]) / 2


def _pair_features(image, bounds):
    """Score dark eye pairs and a smaller centered mouth independently of skin colour."""
    x0, y0, x1, y1 = bounds
    h = y1 - y0
    crop = image.crop((x0, y0, x1, y0 + round(h * 0.65)))
    size = crop.size
    crop.thumbnail((600, 600))
    sx, sy = size[0] / crop.width, size[1] / crop.height
    lum = np.asarray(crop.convert("L"))
    opaque = np.asarray(crop)[:, :, 3] > 180
    if not opaque.any():
        return {}
    ink, dark = np.percentile(lum[opaque], [2, 8])
    # Pupils may merge into the contour of bangs or eyelashes at the same
    # intensity that separates the lips. Take candidates from both levels.
    boxes = set()
    for threshold in (ink, min(145, max(52, dark + 32))):
        boxes.update(_components((lum < threshold) & opaque))
    eyes, mouths = [], []
    for l, t, r, b, weight in sorted(boxes):
        w, height = (r - l) * sx, (b - t) * sy
        if not (2 <= w <= h * 0.21 and 1 <= height <= h * 0.17 and weight >= 3):
            continue
        box = (x0 + l * sx, y0 + t * sy, x0 + r * sx, y0 + b * sy)
        cx, cy = _middle(box)
        if cy < y0 + 0.05 * h or weight < 0.06 * (r - l) * (b - t):
            continue
        if 0.33 <= w / height <= 2.7 and height > 0.009 * h:
            eyes.append((cx, cy, w, height, box))
        if w / height >= 0.9 and w > 0.01 * h:
            mouths.append((cx, cy, w, height, box))
    if len(eyes) > 150 or len(mouths) > 300:
        return {}
    best = None
    for lx, ly, lw, lh, left in eyes:
        for rx, ry, rw, rh, right in eyes:
            span = rx - lx
            if not (0.035 * h < span < 0.42 * h and abs(ly - ry) < 0.20 * span):
                continue
            if min(lh, rh) < 0.48 * max(lh, rh) or min(lw, rw) < 0.35 * max(lw, rw):
                continue
            if not (0.07 < (lh + rh) / (2 * span) < 0.95 and max(lw, rw) < 0.83 * span):
                continue
            for mx, my, mw, mh, mouth in mouths:
                dx = abs(mx - (rx + lx) * 0.5) / span
                dy = (my - (ly + ry) * 0.5) / span
                if dx > 0.31 or not (0.22 < dy < 1.38) or not (0.085 < mw / span < 1.05):
                    continue
                if my <= max(left[3], right[3]) or mh > 0.64 * span:
                    continue
                score = (
                    abs(ly - ry) * 4 / span
                    + abs(math.log(lh / rh))
                    + abs(math.log(lw / rw)) * 0.48
                    + 3.4 * dx
                    + abs(dy - 0.55)
                    + abs(mw / span - 0.46) * 0.7
                    - min(span / h, 0.2) * 4
                )
                if best is None or score < best[0]:
                    best = (score, {"leftEye": left, "rightEye": right, "mouth": mouth})
    if not best or best[0] >= 1.7:
        return {}
    features = best[1]
    for name, box in features.items():
        l, t, r, b = box
        w, height = r - l, b - t
        # Include lash tips and the lower iris below a dark pupil.
        xpad, up, down = (0.24, 0.17, 0.38) if name != "mouth" else (0.10, 0.25, 0.25)
        features[name] = [
            max(0, round(l - w * xpad)),
            max(0, round(t - height * up)),
            min(image.width, round(r + w * xpad)),
            min(image.height, round(b + height * down)),
        ]
    return features


def _face(info):
    faces = info.get("faces", [])
    if len(faces) != 1:
        return {}
    face = faces[0]
    if not all(face.get(k) for k in FEATURES[:3]):
        return {}
    swap = face["leftEye"][0] > face["rightEye"][0]
    out = {"mouth": face["mouth"]}
    for side in SIDES:
        for key in ("Eye", "Brow"):
            other = ("right" if side == "left" else "left") if swap else side
            if other + key in face:
                out[side + key] = face[other + key]
    return out


def _joints(image, bounds, features, pose, guides):
    """Anchor a fallback skeleton to the face, feet and silhouette runs.

    With visible hands, use patches that match the cheeks as wrist evidence.
    Elbows and knees use the observed limb runs when separated from the body.
    """
    l, t, r, b = bounds
    height = b - t
    rgb = np.asarray(image)[:, :, :3].astype(np.int16)
    alpha = np.asarray(image)[:, :, 3] > 112
    left, right, mouth = (_middle(features[k]) for k in FEATURES[:3])
    gap = right[0] - left[0]
    chin = mouth[1] + max(0.46 * gap, 0.79 * (mouth[1] - (left[1] + right[1]) / 2))
    neck_y = guides.get("neck", (0, chin))[1]
    if not t + 0.05 * height < neck_y < b - height * 0.21:
        raise ValueError("Expected a full-body figure. Check the neck and mouth guides.")
    body = b - neck_y
    stylized = np.clip(((neck_y - t) / height - 0.23) / 0.29, 0, 1)
    hips_y = neck_y + (0.43 + 0.06 * stylized) * body
    shoulder_y = neck_y + (0.08 + 0.04 * stylized) * body
    ankle_y = b - (0.08 + 0.12 * stylized) * body
    knee_y = hips_y + 0.48 * (ankle_y - hips_y)

    def spans(y):
        return [
            (int(a), int(z))
            for a, z in _runs(alpha[int(np.clip(y, 0, image.height - 1))])
            if z - a >= max(2, height * 0.009)
        ]

    def center(y):
        runs = spans(y)
        return (runs[0][0] + runs[-1][1]) / 2 if runs else (l + r) / 2

    mid = np.median([center(y) for y in np.linspace(hips_y, b - 1, 11)])
    mid = (1 - 0.32 * stylized) * mid + 0.32 * stylized * center(t + 0.33 * (neck_y - t))
    left_bound, right_bound = (mid - body * 0.21, mid + body * 0.21)
    y = round(neck_y + 0.29 * body)
    main = next(((a, z) for a, z in spans(y) if a < mid < z), None)
    if main:
        half = np.clip(min(mid - main[0], main[1] - mid) * 0.62, 0.12 * body, 0.205 * body)
        left_bound, right_bound = mid - half, mid + half
    core = float(np.median([mid, center(t + 0.33 * (neck_y - t)), center(t + 0.5 * (neck_y - t))]))
    joints = {"pelvis": (mid, hips_y), "neck": (core, neck_y), "crown": (core, t + 2)}
    mx, my = map(round, mouth)
    swatch = rgb[
        max(0, my - round(0.26 * gap)) : my, max(0, mx - round(0.22 * gap)) : mx + round(0.22 * gap)
    ]
    hands = []
    if swatch.size:
        skin = np.median(swatch, axis=(0, 1))
        if np.ptp(skin) > 12:  # avoid selecting every white patch on uncoloured drawings
            match = (abs(rgb - skin).max(2) < 65) & alpha
            match[: round(neck_y + 0.14 * body)] = False
            match[round(hips_y + 0.23 * body) :] = False
            for a, c, z, d, area in _components(match):
                if (
                    0.0018 * body**2 < area < 0.043 * body**2
                    and 0.028 * body < min(z - a, d - c)
                    and area > 0.40 * (z - a) * (d - c)
                ):
                    hands.append(((a + z) / 2, (c + d) / 2))

    for sign, side, x in ((-1, "left", left_bound), (1, "right", right_bound)):

        def limb(y, expected, probe, max_width, sign=sign):
            candidates = [
                (a + z) / 2
                for a, z in spans(y)
                if z - a < max_width * body and ((a + z) / 2 - mid) * sign > 0
            ]
            if candidates:
                match = min(candidates, key=lambda position: abs(position - expected))
                if abs(match - expected) < probe * body:
                    return match
            return expected

        shoulder = (x, shoulder_y)
        hip_x = mid + sign * (right_bound - left_bound) * 0.19
        ankle_x = limb(ankle_y - 0.025 * body, mid + sign * 0.13 * body, 0.23, 0.35)
        knee_x = limb(knee_y, (hip_x + ankle_x) * 0.5, 0.15, 0.28)
        wx, wy = x + sign * 0.095 * body, hips_y + (0.04 - 0.14 * stylized) * body
        wx = limb(wy, wx, 0.25, 0.24)
        choices = [(u, v) for u, v in hands if (u - mid) * sign > abs(x - mid) * 0.83]
        if choices:
            hx, hy = min(choices, key=lambda p: math.dist(p, (wx, wy)))
            if math.dist((hx, hy), shoulder) > 0.17 * body:
                wx, wy = 0.84 * hx + 0.16 * x, 0.84 * hy + 0.16 * shoulder_y
        ey = (wy + shoulder_y) / 2
        ex = limb(ey, (wx + x) / 2 + sign * 0.018 * body, 0.16, 0.23)
        for key, point in (
            ("Shoulder", shoulder),
            ("Elbow", (ex, ey)),
            ("Wrist", (wx, wy)),
            ("Hip", (hip_x, hips_y)),
            ("Knee", (knee_x, knee_y)),
            ("Ankle", (ankle_x, ankle_y)),
        ):
            joints[side + key] = point

    detected = {k: (v[0], v[1]) for k, v in pose.items() if k in JOINTS and v[2] >= 0.38}
    pair = next(
        (name for name in ("Shoulder", "Hip") if all(side + name in detected for side in SIDES)), None
    )
    if pair and detected["left" + pair][0] > detected["right" + pair][0]:
        detected = {
            ("right" + k[4:] if k.startswith("left") else "left" + k[5:] if k.startswith("right") else k): v
            for k, v in detected.items()
        }
    if all(side + "Hip" in detected for side in SIDES):
        detected["pelvis"] = _middle((*detected["leftHip"], *detected["rightHip"]))
    # Long narrow figures can put estimated wrists outside the original
    # drawing. Keep all generated guides within the editable image.
    joints = {
        k: (max(0, min(image.width, x)), max(0, min(image.height, y))) for k, (x, y) in joints.items()
    }
    joints.update(detected)
    joints.update(guides)
    return {k: tuple(float(round(v, 1)) for v in point) for k, point in joints.items()}, len(detected)


def detect(image, guides, notes):
    def point(p):
        return p[0] * image.width / 1000, p[1] * image.height / 1000

    def box(values):
        return [round(v) for v in (*point(values[:2]), *point(values[2:]))]

    image, info, method = isolate(image, [point(p) for p in guides.get("outline", [])], notes)
    bounds = image.getchannel("A").point(lambda a: 255 if a > 110 else 0).getbbox()
    if not bounds or bounds[3] - bounds[1] < 100 or bounds[2] - bounds[0] < 36:
        raise ValueError("No distinct full-body silhouette. Use a larger, clearly separated figure.")
    features = _face(info)
    source = "Apple Vision" if features else "ink geometry"
    if not features:
        features = _pair_features(image, bounds)
    for key, vals in guides.get("features", {}).items():
        features[key] = box(vals)
        source = "guided"
    if not all(k in features for k in FEATURES[:3]):
        raise ValueError(
            "Face not resolved. Use preview_asset and supply tight leftEye, rightEye and mouth boxes in guides.features."
        )
    for k, (l, t, r, b) in features.items():
        if r - l < 3 or b - t < 2 or image.getpixel(((l + r) // 2, (t + b) // 2))[3] < 30:
            raise ValueError(f"Check the {k} guide. Each box must cover a visible feature.")
    lx, ly = _middle(features["leftEye"])
    rx, ry = _middle(features["rightEye"])
    mx, my = _middle(features["mouth"])
    if lx >= rx or my <= min(ly, ry) or not lx - (rx - lx) * 0.6 < mx < rx + (rx - lx) * 0.6:
        raise ValueError("Check face guides. Use viewer left and right, with the mouth below the eyes.")
    joints, count = _joints(
        image,
        bounds,
        features,
        info.get("joints", {}),
        {k: point(v) for k, v in guides.get("joints", {}).items()},
    )
    polygons = {name: [point(p) for p in points] for name, points in guides.get("polygons", {}).items()}
    if count < 8 and len(guides.get("joints", {})) < 8:
        notes.append("Pose estimated from the silhouette. Check elbows, wrists and knees before animating.")
    if source == "ink geometry":
        notes.append("Facial features estimated from ink. Check the expression and mouth previews.")
    return image, joints, features, polygons, {"background": method, "face": source, "visionJoints": count}
