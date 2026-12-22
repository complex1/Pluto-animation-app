"""Build independent acting and speech cels from a single character cutout.

Boxes use pixel edges in the untrimmed image. Left/right are the viewer's.
The first head plus the Rest overlay reassembles the source exactly.
"""

import math

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter

PoseSet = list[tuple[str, Image.Image]]
EXPRESSIONS = ("Original", "Blink", "Happy", "Sad", "Angry", "Surprised", "Wink")
VISEMES = ("Rest", "MBP", "FV", "TH", "L", "AI", "E", "O", "U", "WQ", "CH", "S")


def _box(head, features, name):
    values = features.get(name)
    if (
        not isinstance(values, (tuple, list))
        or len(values) != 4
        or any(not isinstance(v, (float, int)) or not math.isfinite(v) for v in values)
    ):
        raise ValueError(f"Need a {name} box [left, top, right, bottom] in image pixels.")
    x, y, r, b = map(round, values)
    if x < 0 or y < 0 or r > head.width or b > head.height or r - x < 3 or b - y < 2:
        raise ValueError(f"Invalid {name} box. Check size and image boundaries.")
    if head.crop((x, y, r, b)).getchannel("A").getextrema()[1] < 255:
        raise ValueError(f"The {name} box misses the opaque head. Check the landmarks.")
    return x, y, r, b


def _repair(head, rect, skin_reference=None):
    """Estimate local skin shading from a narrow ring, rejecting hair and ink.

    The fit is evaluated over the feature only. Keeping the repair confined to
    fully opaque pixels means the source is an exact replacement in Rest.
    """
    x, y, r, b = rect
    w, h = r - x, b - y
    pad = max(3, round(min(w, h) * 0.26))
    rgba = np.asarray(head.crop((x - pad, y - pad, r + pad, b + pad)))
    rgb = rgba[..., :3].astype(np.float32)
    region = np.s_[pad:-pad, pad:-pad]
    ring = rgba[..., 3] > 240
    ring[region] = False
    if ring.sum() < 4:
        raise ValueError("A face landmark has too little surrounding artwork. Adjust the face boxes.")
    j, i = np.indices(ring.shape, dtype=np.float32)
    coords = np.stack((np.ones_like(i), (i - pad) / w - 0.5, (j - pad) / h - 0.5), axis=2)
    sample, design = rgb[ring], coords[ring]
    # A common seed from the bridge of the nose prevents a fringe or cheek
    # blush surrounding one eye from producing an asymmetric skin patch.
    center = np.median(sample, axis=0) if skin_reference is None else skin_reference
    delta = np.linalg.norm(sample - center, axis=1)
    for _ in range(4):
        keep = delta <= max(10, np.quantile(delta, 0.32) * 1.6)
        fit = np.linalg.lstsq(design[keep], sample[keep], rcond=None)[0]
        delta = np.linalg.norm(sample - design @ fit, axis=1)
    skin = (coords[region] @ fit).clip(0, 255)
    source = rgb[region]
    distance = np.linalg.norm(source - skin, axis=2)
    opaque = rgba[region][..., 3] == 255
    # Retain subtle source texture away from the outlines and highlights.
    weight = np.clip((distance - 5) / 12, 0, 1) * opaque
    if skin_reference is not None:
        # Feather low-contrast cheek texture into the correction at the rim.
        u, v = np.moveaxis(coords[region][..., 1:], 2, 0)
        fade = np.clip((0.5 - np.maximum(abs(u), abs(v))) * 6, 0, 1)
        outline = Image.fromarray((distance > 100).astype(np.uint8)).filter(ImageFilter.MaxFilter(3))
        weight *= np.maximum(fade, np.asarray(outline))
        # Avoid shaving off the hairline when an eye touches an upper corner.
        dark = distance > 70
        for step in (1, -1):
            corner = dark[:, ::step]
            if not corner[0, 0]:
                continue
            gx = min(np.argmax(np.append(~corner[0], True)), w * 0.54)
            gy = min(np.argmax(np.append(~corner[:, 0], True)), h * 0.42)
            yy, xx = np.indices(corner.shape)
            weight[:, ::step] *= np.clip((xx / gx + yy / gy - 0.79) * 5, 0, 1)
    tile = rgba[region].copy()
    tile[..., :3] = (source + weight[..., None] * (skin - source)).round().astype(np.uint8)
    repaired = Image.fromarray(tile)
    candidates = source[opaque & (distance > 20)]
    if len(candidates):
        ink = np.median(
            candidates[np.argsort(candidates.mean(axis=1))[: max(1, len(candidates) // 3)]], axis=0
        )
    else:
        ink = [47, 29, 45]
    return repaired, tuple(map(int, ink)), int((weight > 0.5).sum())


def _curve(start, control, end):
    """Sample a quadratic in local feature coordinates."""
    return [
        tuple((1 - t) ** 2 * a + 2 * t * (1 - t) * b + t * t * c for a, b, c in zip(start, control, end))
        for t in (i / 32 for i in range(33))
    ]


class _Pad:
    """Small supersampled overlay. Only the local feature needs antialiasing."""

    def __init__(self, rect):
        x, y, r, b = rect
        self.w, self.h = r - x, b - y
        self.pad = math.ceil(max(self.w, self.h) * 0.2)
        self.origin = (x - self.pad, y - self.pad)
        self.size = self.w + 2 * self.pad, self.h + 2 * self.pad
        self.scale = min(6, max(1, 1200 // max(self.size)))
        self.image = Image.new("RGBA", tuple(n * self.scale for n in self.size))
        self.draw = ImageDraw.Draw(self.image)

    def point(self, p):
        return tuple(round((v * a + self.pad) * self.scale) for v, a in zip(p, (self.w, self.h)))

    def stroke(self, points, color, thickness):
        line = [self.point(p) for p in points]
        width = max(1, round(thickness * self.scale))
        self.draw.line(line, color, width, joint="curve")
        radius = width // 2
        for x, y in (line[0], line[-1]):
            self.draw.ellipse((x - radius, y - radius, x + radius, y + radius), color)

    def place(self, canvas, alpha):
        tile = self.image.resize(self.size, Image.Resampling.LANCZOS)
        x, y = self.origin
        clip = alpha.crop((x, y, x + self.size[0], y + self.size[1]))
        tile.putalpha(ImageChops.multiply(clip, tile.getchannel("A")))
        canvas.alpha_composite(tile, dest=self.origin)


def _eye(canvas, alpha, rect, repair, name, left):
    skin, ink, _ = repair
    x, y = rect[:2]
    pad = _Pad(rect)
    w, h = pad.w, pad.h
    width = max(1, min(w * 0.125, h * 0.24))
    if name in ("Blink", "Happy", "Wink"):
        canvas.paste(skin, (x, y))
        closed = _curve((0.07, 0.53), (0.5, 0.10 if name == "Happy" else 0.80), (0.93, 0.53))
        pad.stroke(closed, ink, width * 1.15)
        if name != "Happy":
            pad.stroke(
                [(0.05, 0.65), (0.18, 0.59)] if left else [(0.82, 0.59), (0.95, 0.65)], ink, width * 0.56
            )
    elif name == "Surprised":
        # Keep the artist's iris and reflections, exposing a thin sclera.
        original = canvas.crop(rect)
        canvas.paste(skin, (x, y))
        pad.draw.ellipse(
            [pad.point((0.01, 0.01)), pad.point((0.99, 0.99))],
            fill=(255, 250, 235),
            outline=ink,
            width=max(1, round(width * 0.62 * pad.scale)),
        )
        size = int(w * 0.70 * pad.scale), int(h * 0.72 * pad.scale)
        mask = Image.new("L", size)
        ImageDraw.Draw(mask).ellipse((0, 0, size[0] - 1, size[1] - 1), 255)
        pad.image.paste(original.resize(size, Image.Resampling.LANCZOS), pad.point((0.15, 0.14)), mask)
    else:
        # Lower one side of the lid without redrawing the original pupil.
        outer, inner = (0.04, 0.48) if name == "Angry" else (0.49, 0.08)
        if not left:
            outer, inner = inner, outer
        lid = _curve((0.02, outer), (0.5, 0.18 if name == "Sad" else 0.33), (0.98, inner))
        area = Image.new("L", (w, h))
        ImageDraw.Draw(area).polygon(
            [(0, 0), (w, 0)] + [(round(u * w), round(v * h)) for u, v in reversed(lid)], 255
        )
        canvas.paste(skin, (x, y), area)
        pad.stroke(lid, ink, width * (1.1 if name == "Angry" else 0.85))
    pad.place(canvas, alpha)


def _brow(canvas, alpha, rect, repair, name, left):
    if name in ("Blink", "Wink"):
        return
    skin, ink, _ = repair
    canvas.paste(skin, rect[:2])
    pad = _Pad(rect)
    outside, middle, inside = {
        "Surprised": (0.43, -0.78, 0.38),
        "Angry": (0.07, 0.42, 1.18),
        "Sad": (0.95, 0.18, -0.08),
        "Happy": (0.64, -0.20, 0.72),
    }[name]
    if not left:
        outside, inside = inside, outside
    pad.stroke(_curve((0.04, outside), (0.5, middle), (0.96, inside)), ink, max(1, pad.w * 0.115))
    pad.place(canvas, alpha)


# Relative width, height and the upper/lower corner height for each sound.
# Tooth exposure and tongue position help distinguish the sounds.
_MOUTHS = {
    "MBP": (0.83, 0.22, 0.50),
    "FV": (0.85, 0.35, 0.35),
    "TH": (0.82, 0.45, 0.32),
    "L": (0.78, 0.59, 0.24),
    "AI": (0.96, 0.76, 0.20),
    "E": (1.06, 0.44, 0.14),
    "O": (0.69, 0.74, 0.50),
    "U": (0.51, 0.57, 0.50),
    "WQ": (0.39, 0.36, 0.50),
    "CH": (0.61, 0.49, 0.48),
    "S": (0.91, 0.32, 0.36),
}


def _mouth(size, alpha, rect, ink, name):
    canvas = Image.new("RGBA", size)
    x, y, r, b = rect
    cx, cy = (x + r) / 2, (y + b) / 2
    width, height, corner = _MOUTHS[name]
    unit = max(r - x, min(b - y, 1.5 * (r - x)))
    w, h = max(4, round(unit * width)), max(3, round(unit * height))
    origin = round(cx - w / 2), round(cy - h * 0.40)
    pad = _Pad((*origin, origin[0] + w, origin[1] + h))
    stroke = max(1, unit * 0.085)
    if name == "MBP":
        pad.stroke(_curve((0.03, 0.42), (0.47, 0.7), (0.97, 0.42)), ink, stroke)
    else:
        cavity = tuple(round(0.58 * c + 0.42 * d) for c, d in zip(ink, (137, 35, 59)))
        teeth, tongue = (255, 246, 220), (245, 124, 115)
        left, right = (0.02, corner), (0.98, corner)
        if name in ("O", "U", "WQ"):
            outline = [
                (0.50 + 0.48 * math.cos(i * math.pi / 32), 0.50 + 0.48 * math.sin(i * math.pi / 32))
                for i in range(65)
            ]
        else:
            outline = (
                _curve(left, (0.50, 0.25 - corner), right)
                + _curve(right, (0.88, 0.99), (0.50, 0.99))
                + _curve((0.50, 0.99), (0.12, 0.99), left)
            )
        pad.draw.polygon([pad.point(p) for p in outline], cavity)
        opening = pad.image.getchannel("A")
        if name not in ("O", "U", "WQ"):
            bottom = {"FV": 0.68, "S": 0.92, "CH": 0.84, "TH": 0.44}.get(name, 0.29)
            pad.draw.ellipse([pad.point((-0.20, -0.50)), pad.point((1.2, bottom))], teeth)
            if name in ("S", "CH"):
                pad.stroke(_curve((0.02, 0.44), (0.50, 0.64), (0.98, 0.44)), cavity, stroke * 0.45)
        if name not in ("WQ", "FV", "S", "CH"):
            tip = {"L": 0.25, "TH": 0.42, "U": 0.79, "E": 0.78}.get(name, 0.62)
            pad.draw.ellipse([pad.point((0.18, tip)), pad.point((0.82, 1.26))], tongue)
        pad.image.putalpha(opening)
        pad.stroke(outline, ink, stroke)
        if name == "TH":
            pad.draw.ellipse(
                [pad.point((0.24, 0.43)), pad.point((0.76, 1.12))],
                tongue,
                outline=ink,
                width=max(1, round(stroke * pad.scale * 0.64)),
            )
    pad.place(canvas, alpha)
    return canvas


def make_face(head: Image.Image, features: dict) -> tuple[PoseSet, PoseSet, list[str]]:
    """Return head cels, independent mouth cels and review notes, all at source registration."""
    if head.mode != "RGBA":
        raise ValueError("The face cutout must be RGBA.")
    boxes = {
        key: _box(head, features, key)
        for key in ("leftEye", "rightEye", "mouth", "leftBrow", "rightBrow")
        if not key.endswith("Brow") or features.get(key) is not None
    }
    mouth = boxes["mouth"]
    left, right = boxes["leftEye"], boxes["rightEye"]
    if left[2] > right[0] or mouth[1] < min(left[3], right[3]):
        raise ValueError("Check that the eye boxes are ordered left to right and sit above the mouth.")
    alpha = head.getchannel("A")
    cy = (left[1] + left[3] + right[1] + right[3]) // 4
    span = max(1, min(left[3] - left[1], right[3] - right[1]) // 4)
    bridge = np.asarray(head.crop((left[2], cy - span, right[0], cy + span)))
    samples = bridge[bridge[..., 3] == 255, :3]
    skin = np.median(samples, axis=0) if len(samples) else None
    repair = {k: _repair(head, v, skin if k.endswith("Eye") else None) for k, v in boxes.items()}
    notes = []
    if any(n < 4 for _, _, n in repair.values()):
        notes.append("Low contrast around a facial feature. Check eye and lip alignment.")
    if mouth[2] - mouth[0] < 12:
        notes.append("Small mouth in the source. Check speech poses at full size.")

    base = head.copy()
    clean, ink, _ = repair["mouth"]
    base.paste(clean, mouth)
    rest = Image.new("RGBA", head.size)
    original = head.crop(mouth)
    delta = np.any(np.asarray(clean) != np.asarray(original), axis=2)
    rest.paste(original, mouth, Image.fromarray(delta.astype(np.uint8) * 255))

    faces = [("Original", base)]
    for name in EXPRESSIONS[1:]:
        frame = base.copy()
        for side in ("left", "right"):
            if name == "Wink" and side == "right":
                continue
            eye, brow = side + "Eye", side + "Brow"
            if brow in boxes:
                _brow(frame, alpha, boxes[brow], repair[brow], name, side == "left")
            _eye(frame, alpha, boxes[eye], repair[eye], name, side == "left")
        faces.append((name, frame))
    lips = [("Rest", rest)]
    for name in VISEMES[1:]:
        lips.append((name, _mouth(head.size, alpha, mouth, ink, name)))
    return faces, lips, notes
