"""Turn an isolated illustration into one atomic batch of native Pluto edits."""

import base64
import hashlib
import math
from dataclasses import dataclass
from typing import Annotated, Literal

from character_detection import FEATURES, JOINTS, PARTS, SIDES, detect, png, read_image
from character_face import EXPRESSIONS, VISEMES, make_face
from character_parts import PARTS as BODY_ORDER
from character_parts import SEGMENTS, split_parts
from PIL import Image, ImageDraw, ImageFont, ImageOps
from pydantic import BaseModel, ConfigDict, Field, model_validator

Unit = Annotated[float, Field(ge=0, le=1000)]
Point = Annotated[list[Unit], Field(min_length=2, max_length=2)]
Box = Annotated[list[Unit], Field(min_length=4, max_length=4)]
Contour = Annotated[list[Point], Field(min_length=3, max_length=256)]
IKMode = Literal["legs", "all", "off"]
Actor = Annotated[str, Field(min_length=1, max_length=36)]
# Preserve the overlap order used for cutouts. The independent lip track goes on top.
ORDER = BODY_ORDER + ("mouth",)


class Guides(BaseModel):
    """Optional corrections supplied by Codex after looking at the character, in 0..1000 coordinates."""

    model_config = ConfigDict(extra="forbid", strict=True, allow_inf_nan=False)
    joints: dict[str, Point] = Field(
        default_factory=dict, description="Override any point by its name from analyze_character."
    )
    features: dict[str, Box] = Field(
        default_factory=dict,
        description="Tight [left,top,right,bottom] for leftEye, rightEye, mouth and optional leftBrow, rightBrow.",
    )
    polygons: dict[str, Contour] = Field(
        default_factory=dict,
        description="Optional full part outlines keyed by part name. Later polygons take priority.",
    )
    outline: Contour | None = Field(
        default=None, description="Optional outer contour of one subject to isolate."
    )

    @model_validator(mode="after")
    def check_names(self):
        for group, keys in ((self.joints, JOINTS), (self.features, FEATURES), (self.polygons, PARTS)):
            if group.keys() - set(keys):
                raise ValueError("Available names: " + ", ".join(keys))
        for x, y, r, b in self.features.values():
            if x >= r or y >= b:
                raise ValueError("Face boxes must go from top left to bottom right.")
        return self


class Cue(BaseModel):
    """Set either or both independent pose tracks at a one-based character frame."""

    model_config = ConfigDict(extra="forbid", strict=True)
    frame: int = Field(ge=1, le=100000)
    expression: Literal[*EXPRESSIONS] | None = None
    mouth: Literal[*VISEMES] | None = None


Cues = Annotated[list[Cue], Field(min_length=1, max_length=96)]


def cues(name, changes, source=None):
    result, seen = [], set()
    for cue in changes:
        if not (cue.expression or cue.mouth):
            raise ValueError("Set an expression or a mouth shape with each frame.")
        for suffix, pose in (("Expression", cue.expression), ("Mouth", cue.mouth)):
            if pose:
                if (suffix, cue.frame) in seen:
                    raise ValueError(f"Duplicate {suffix} cue at frame {cue.frame}.")
                seen.add((suffix, cue.frame))
                entry = {"op": "set_pose", "layer": f"{name} · {suffix}", "frame": cue.frame, "pose": pose}
                if source:
                    entry["source"] = source
                result.append(entry)
    if len(result) > 128:
        raise ValueError("Pluto accepts at most 128 pose changes per edit.")
    return result


def _label(part):
    if part == "head":
        return "Expression"
    return (
        part.replace("UpperArm", " upper arm")
        .replace("Forearm", " forearm")
        .replace("Thigh", " thigh")
        .replace("Shin", " shin")
        .replace("Foot", " foot")
        .replace("Hand", " hand")
        .capitalize()
    )


def _skeleton(joints, layers, mode):
    positions, chains, ids = [], [], {}

    def add(key, start, end, parent=0):
        if math.dist(start, end) < 1:
            raise ValueError(f"Check the joints for {key}. The bone has no length.")
        number = len(positions) + 1
        ids[key] = number
        label = "Head" if key == "head" else _label(key)
        positions.append(
            {"id": number, "name": label, "parent": parent, "head": list(start), "tail": list(end)}
        )
        return number

    root = add("torso", joints["pelvis"], joints["neck"])
    ids["mouth"] = add("head", joints["neck"], joints["crown"], root)
    for side in SIDES:
        for limb, joint_names in (
            (SEGMENTS[:3], ("Shoulder", "Elbow", "Wrist")),
            (SEGMENTS[3:], ("Hip", "Knee", "Ankle")),
        ):
            names = [side + key for key in limb]
            a, b, c = [joints[side + key] for key in joint_names]
            first = add(names[0], a, b, root)
            tip = add(names[1], b, c, first)
            if names[2] in layers:
                x, y, r, d = layers[names[2]][0][1].getbbox()
                end = ((x + r) / 2, (y + d) / 2)
                if math.dist(c, end) < 2:
                    end = (c[0] + 0.4 * (c[0] - b[0]), c[1] + 0.4 * (c[1] - b[1]))
                add(names[2], c, end, tip)
            if (mode == "all" or (mode == "legs" and limb[0] == "Thigh")) and all(
                k in layers for k in names[:2]
            ):
                chains.append({"tip": tip, "count": 2, "target": list(c)})
    return positions, chains, ids


def _visible_box(poses):
    bounds = [frame.getbbox() for _, frame in poses]
    visible = [box for box in bounds if box]
    if not visible:
        raise ValueError("This pose track is empty. Check face and part outlines.")
    return tuple(fn(box[i] for box in visible) for i, fn in enumerate((min, min, max, max)))


def _encoded(image):
    return base64.b64encode(png(image)).decode("ascii")


@dataclass
class Character:
    image: Image.Image
    layers: dict
    joints: dict
    features: dict
    bones: list
    chains: list
    bindings: dict
    report: dict

    def actions(self, name, stage, height, wrap):
        if name.strip() != name or any(ord(c) < 32 for c in name):
            raise ValueError("Choose a trimmed character name without control characters.")
        w, h = stage
        if wrap and max(w, h) > 4096:
            raise ValueError("Use wrap=false for an expanded canvas over 4096 pixels.")
        _l, t, _r, b = self.image.getbbox()
        scale = (
            min(w / self.image.width, h / self.image.height, 1.0) if height is None else height / (b - t)
        )
        if (
            scale * self.image.width > w + 0.01
            or scale * self.image.height > h + 0.01
            or (b - t) * scale < 64
            or scale > 10
        ):
            raise ValueError(
                "Use a larger canvas or adjust character height to fit the source and its margins."
            )
        x0, y0 = round((w - self.image.width * scale) / 2), round((h - self.image.height * scale) / 2)

        def place(p):
            return [x0 + p[0] * scale, y0 + p[1] * scale]

        actions, bindings = [], []
        for key in ORDER:
            if key not in self.layers:
                continue
            label = f"{name} · {_label(key)}"
            poses = self.layers[key]
            a, c, z, d = _visible_box(poses)
            # Pluto centers imported rasters on whole stage pixels. Match
            # parity to avoid shifting one cutout by half a pixel at rest.
            if key not in ("mouth", "head"):
                if (w - z + a) % 2:
                    z += 1
                if (h - d + c) % 2:
                    d += 1
            box = (a, c, z, d)
            x, y = place(((a + z) / 2, (c + d) / 2))
            placement = {"name": label, "x": x, "y": y, "width": (z - a) * scale}
            if key in ("mouth", "head"):
                frames = [{"name": title, "image": _encoded(frame.crop(box))} for title, frame in poses]
                actions.append(dict(op="create_expressions", poses=frames, **placement))
            else:
                actions.append(dict(op="import_image", image=_encoded(poses[0][1].crop(box)), **placement))
            bindings.append({"layer": label, "bone": self.bindings[key]})
        bones = [dict(bone, head=place(bone["head"]), tail=place(bone["tail"])) for bone in self.bones]
        chains = [dict(chain, target=place(chain["target"])) for chain in self.chains]
        group = f"{name} · Rig"
        actions.append({"op": "create_rig", "name": group, "bones": bones, "ik": chains, "parts": bindings})
        if wrap:
            actions.append({"op": "make_symbol", "layer": group, "name": name})
        return actions

    def review(self):
        """Contact sheet of the actual cutouts, bind pose and independent face tracks."""
        ink = (232, 237, 244)
        panel = (36, 40, 48)
        out = Image.new("RGB", (1100, 1020), (23, 26, 32))
        draw = ImageDraw.Draw(out)

        def label(x, y, title, size=17):
            draw.text((x, y), title, font=ImageFont.load_default(size=size), fill=ink)

        def tile(pic, x, y, w, h, caption):
            draw.rounded_rectangle((x, y, x + w - 5, y + h - 5), radius=8, fill=panel)
            scaled = ImageOps.contain(pic, (w - 14, h - 36), method=Image.Resampling.LANCZOS)
            out.paste(scaled, (x + (w - scaled.width) // 2, y + (h - 32 - scaled.height) // 2), scaled)
            label(x + 8, y + h - 29, caption, 15)

        label(20, 14, "Bind pose", 20)
        label(444, 14, "Separated artwork", 20)
        scale = min(395 / self.image.width, 460 / self.image.height)
        size = tuple(max(1, round(v * scale)) for v in self.image.size)
        origin = (210 - size[0] // 2, 54 + (460 - size[1]) // 2)
        figure = self.image.resize(size, Image.Resampling.LANCZOS)
        out.paste(figure, origin, figure)

        def map_point(x, y):
            return origin[0] + x * scale, origin[1] + y * scale

        for bone in self.bones:
            p, q = map_point(*bone["head"]), map_point(*bone["tail"])
            draw.line([p, q], fill=(13, 30, 36), width=5)
            draw.line([p, q], fill=(65, 224, 209), width=2)
            for x, y in (p, q):
                draw.ellipse((x - 4, y - 4, x + 4, y + 4), fill=ink, outline=(18, 58, 65), width=1)
        for name, (x, y, r, b) in self.features.items():
            draw.rectangle((*map_point(x, y), *map_point(r, b)), outline=(255, 196, 87), width=2)
        for i, part in enumerate(k for k in PARTS if k in self.layers):
            piece = self.layers[part][0][1]
            tile(
                piece.crop(piece.getbbox()),
                440 + i % 5 * 129,
                52 + i // 5 * 157,
                129,
                157,
                "Head" if part == "head" else _label(part),
            )
        label(20, 538, "Expressions with example mouth shapes", 20)
        lips = self.layers["mouth"]
        faces = self.layers["head"]
        pairings = {"Sad": "MBP", "Angry": "S", "Surprised": "O", "Happy": "AI"}
        mouths = dict(lips)
        for i, (name, face) in enumerate(faces):
            pose = pairings.get(name, "Rest")
            pic = Image.alpha_composite(face, mouths[pose])
            tile(pic.crop(pic.getbbox()), 20 + i * 152, 577, 152, 167, name + " + " + pose)
        label(20, 767, "Speech poses", 20)
        l, t, r, b = _visible_box(lips)
        pad = max(3, round((r - l) * 0.22))
        for i, (name, mouth) in enumerate(lips):
            crop = (l - pad, t - pad, r + pad, b + pad)
            patch = Image.alpha_composite(faces[0][1].crop(crop), mouth.crop(crop))
            tile(patch, 20 + i % 6 * 177, 803 + i // 6 * 103, 177, 103, name)
        return png(out)


def prepare(data, guides=None, ik="legs"):
    image, original = read_image(data)
    notes = []
    if image.size != original:
        notes.append("Analysis and artwork use a reduced copy up to 1280 px. The source is unchanged.")
    supplied = guides.model_dump(exclude_none=True) if guides else {}
    image, joints, features, polygons, method = detect(image, supplied, notes)
    parts, warnings = split_parts(image, joints, polygons)
    if "head" not in parts or "torso" not in parts:
        raise ValueError("The head or body cutout is empty. Check the silhouette and pose guides.")
    faces, mouths, issues = make_face(parts.pop("head"), features)
    layers = {name: [(name, part)] for name, part in parts.items()}
    layers.update(head=faces, mouth=mouths)
    bones, chains, bindings = _skeleton(joints, layers, ik)

    def norm(vals):
        return [round(v * 1000 / image.size[i % 2], 2) for i, v in enumerate(vals)]

    report = {
        "sha256": hashlib.sha256(data).hexdigest(),
        "originalSize": original,
        "workingSize": image.size,
        "method": method,
        "parts": [k for k in PARTS if k in layers],
        "bones": len(bones),
        "ikTips": [item["tip"] for item in chains],
        "expressions": EXPRESSIONS,
        "mouthShapes": VISEMES,
        "guides": dict(
            supplied,
            joints={k: norm(p) for k, p in joints.items()},
            features={k: norm(v) for k, v in features.items()},
        ),
        "notes": notes + warnings + issues,
    }
    return Character(image, layers, joints, features, bones, chains, bindings, report)
