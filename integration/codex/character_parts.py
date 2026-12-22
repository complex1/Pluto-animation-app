"""Cut a single isolated figure into aligned, rigidly bindable Pluto layers."""

import math

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

SIDES = ("left", "right")
SEGMENTS = ("UpperArm", "Forearm", "Hand", "Thigh", "Shin", "Foot")
# Back to front. Only extend pixels on a layer covered by its opaque neighbour.
PARTS = (
    tuple(s + k for s in reversed(SIDES) for k in SEGMENTS[3:])
    + ("torso",)
    + tuple(s + k for s in reversed(SIDES) for k in SEGMENTS[:3])
    + ("head",)
)


def _axes(x, y, start, end):
    """Signed distances along and across a segment, in analysis pixels."""
    vx, vy = end[0] - start[0], end[1] - start[1]
    length = math.hypot(vx, vy)
    if length < 0.01:
        raise ValueError("Two adjacent joints coincide. Separate their positions.")
    dx, dy = x - start[0], y - start[1]
    return (vx * dx + vy * dy) / length, abs(vy * dx - vx * dy) / length, length


def _components(x, y, joints, span, visible):
    """Anatomical priors. Higher scores lie deeper inside an estimated part."""
    neck, pelvis = joints["neck"], joints["pelvis"]
    along, across, length = _axes(x, y, neck, pelvis)
    # The trunk also holds disconnected costume pieces outside the skeleton.
    yield (
        "torso",
        np.minimum.reduce(
            (
                np.maximum(0.43 * (0.59 * span - across), -0.045 * span),
                np.maximum(along + 0.03 * span, -0.045 * span),
                length - along + 0.08 * span,
            )
        ),
    )

    if "crown" in joints:
        height, offset, size = _axes(x, y, joints["crown"], neck)
        width = max(0.54 * size, 0.27 * span)
        # The crown-to-neck length captures the different proportions of an
        # illustrated character and a human figure without a fixed chin line.
        yield "head", np.minimum(size - height - 0.09 * offset, width - offset + 0.16 * (size - height))

    for side in SIDES:
        for limb, chain, factor in (
            ("arm", ("Shoulder", "Elbow", "Wrist"), 0.20),
            ("leg", ("Hip", "Knee", "Ankle"), 0.235),
        ):
            names = SEGMENTS[:3] if limb == "arm" else SEGMENTS[3:]
            a, b, c = (joints.get(side + point) for point in chain)
            if a is None or b is None:
                continue
            # Distinguish an exposed sleeve at the edge of the silhouette
            # from a hand resting over a bag, skirt or other wide garment.
            exposed = False
            if limb == "arm" and c is not None:
                row = np.flatnonzero(visible[min(int(c[1]), len(visible) - 1)])
                if row.size:
                    edge = row[0] if side == "left" else row[-1]
                    exposed = abs(edge - c[0]) < 0.40 * span and abs(c[0] - neck[0]) > 0.68 * span
            u, v, first = _axes(x, y, a, b)
            radius = max(0.155 * span, min(factor * span, first * 0.60))
            # Soft caps place the elbow/knee cut across the limb. The proximal
            # leg starts just below the waist so it won't take the whole coat.
            start = u + radius * (0.22 if limb == "arm" else -0.20)
            if limb == "arm" and b[1] > a[1] + first * 0.26:
                # Preserve the collar above a downward-pointing sleeve.
                start = np.minimum(start, y - a[1])
            if exposed:
                start += np.clip(across - 0.54 * span, 0, 0.10 * span)
                v += np.clip(0.59 * span - across, 0, 0.10 * span) * 1.6
            yield side + names[0], np.minimum.reduce((radius - v, start, first - u + radius * 0.65))
            if c is None:
                continue
            u, v, second = _axes(x, y, b, c)
            radius *= 0.9
            # Allow a flared cuff away from the trunk, without extending the
            # forearm down into the hand or capturing background accessories.
            width = radius + 1.9 * np.clip(across - 0.50 * span, 0, 0.10 * span) if exposed else radius
            yield (
                side + names[1],
                np.minimum.reduce((width - v, u + radius * 0.76, second - u + radius * 0.54)),
            )
            if limb == "arm":
                # Wrist to fingertips, allowing mittens and curled fists.
                yield side + "Hand", 1.12 * radius - np.hypot(v, u - second - radius * 0.64)
            else:
                # Feet can point sideways regardless of the shin's orientation.
                # Share the ground between both ankles even on a turned figure.
                h = y - c[1]
                dist = abs(x - c[0])
                yield (
                    side + "Foot",
                    np.minimum(h + radius * 0.52 - 0.12 * dist, 1.15 * radius - 0.45 * dist),
                )


def _snap(labels, margin, rgb, reach):
    """Grow confident seeds through uncertain pixels, stopping at ink edges.

    A distance penalty for crossing a strong color change encourages a cut
    along an outline or cuff. A bounded set of local steps keeps the shoulders
    and joints anchored when two neighboring parts share the same color.
    """
    ambiguous = (labels > 0) & (margin < reach)
    if not ambiguous.any():
        return labels
    # Flat indices with a one-pixel empty border prevent wrapping between rows.
    owners = np.pad(labels, 1).ravel()
    costs = np.pad(np.maximum(0, 3 * (reach - margin)), 1).ravel()
    colors = np.pad(rgb, ((1, 1), (1, 1), (0, 0))).reshape(-1, 3).astype(np.float32)
    (indices,) = np.nonzero(np.pad(ambiguous, 1).ravel())
    width = labels.shape[1] + 2
    near = indices[:, None] + np.array([-1, 1, -width, width])
    delta = colors[near] - colors[indices, None]
    edge = 1.0 + np.sum(delta * delta, axis=2) / 1450.0
    edge[owners[near] == 0] = np.inf
    for _ in range(math.ceil(reach * 1.5)):
        paths = costs[near] + edge
        direction = paths.argmin(axis=1)
        new = paths[np.arange(len(indices)), direction]
        better = new < costs[indices]
        if not np.any(better):
            break
        changed = indices[better]
        owners[changed] = owners[near[better, direction[better]]]
        costs[changed] = new[better]
    return owners.reshape(labels.shape[0] + 2, width)[1:-1, 1:-1]


def _partition(image, joints, fixed, span):
    # Keep image analysis bounded, then transfer just the labels. The layer
    # pixels always come from the unscaled source and retain its antialiasing.
    scale = min(1.0, 600 / max(image.size))
    size = tuple(max(1, round(d * scale)) for d in image.size)
    small = image.resize(size, Image.Resampling.BILINEAR) if scale < 1 else image
    data = np.asarray(small)
    y, x = np.ogrid[: size[1], : size[0]]
    x, y = x.astype(np.float32) + 0.5, y.astype(np.float32) + 0.5
    points = {key: (a * scale, b * scale) for key, (a, b) in joints.items()}
    best = np.full(data.shape[:2], -1e8, dtype=np.float32)
    runner = best.copy()
    labels = np.zeros(best.shape, dtype=np.uint8)
    for name, score in _components(x, y, points, span * scale, data[:, :, 3]):
        if name in fixed:
            continue
        improves = score > best
        labels[improves] = PARTS.index(name) + 1
        np.maximum(runner, np.minimum(best, score), out=runner)
        np.maximum(best, score, out=best)
    # Areas entirely lost while downsampling (e.g. a fine hair) retain their
    # geometric prediction even though they cannot participate in region growth.
    visible = np.where(data[:, :, 3], labels, 0)
    snapped = _snap(visible, best - runner, data[:, :, :3], min(26.0, max(2.0, span * scale * 0.245)))
    # Reassign thin isolated slivers with overwhelming local support for a
    # neighbour, not for the transparent exterior. Keep the original alpha.
    window = ImageFilter.BoxBlur(min(5.0, max(1.0, span * scale * 0.045)))
    own = np.zeros_like(snapped)
    votes = np.zeros_like(snapped)
    for i in range(1, len(PARTS) + 1):
        selected = snapped == i
        if selected.any():
            mask = Image.fromarray(selected.astype(np.uint8) * 255)
            count = np.asarray(mask.filter(window))
            own[selected] = count[selected]
            labels[count > votes] = i
            np.maximum(votes, count, out=votes)
    uncertain = (snapped > 0) & (votes <= 2.2 * own)
    labels[uncertain] = snapped[uncertain]
    if scale < 1:
        labels = np.array(Image.fromarray(labels).resize(image.size, Image.Resampling.NEAREST))
    return labels


def _overlap(labels, opaque, joints, span):
    """Grow the rear part under opaque artwork at the joint, leaving soft edges untouched."""
    discs = {}
    for side in SIDES:
        for parts, chain in (
            (SEGMENTS[:3], ("Shoulder", "Elbow", "Wrist")),
            (SEGMENTS[3:], ("Hip", "Knee", "Ankle")),
        ):
            previous = "torso"
            for index, (part, key) in enumerate(zip(parts, chain)):
                target = side + part
                point = joints.get(side + key)
                if point is not None:
                    discs[previous, target] = (point, (0.145, 0.165, 0.11)[index] * span)
                previous = target
    discs["torso", "head"] = (joints["neck"], 0.13 * span)
    for (first, second), ((x, y), radius) in discs.items():
        x0, y0 = max(0, int(x - radius)), max(0, int(y - radius))
        x1, y1 = min(labels.shape[1], math.ceil(x + radius)), min(labels.shape[0], math.ceil(y + radius))
        yy, xx = np.ogrid[y0:y1, x0:x1]
        region = np.s_[y0:y1, x0:x1]
        disc = ((xx + 0.5 - x) ** 2 + (yy + 0.5 - y) ** 2 <= radius**2) & opaque[region]
        back, front = sorted((first, second), key=PARTS.index)
        behind = disc & (labels[region] == PARTS.index(back) + 1)
        cover = disc & (labels[region] == PARTS.index(front) + 1)
        if behind.any() and cover.any():
            yield back, region, cover, behind


def _continue_torso(pixels, labels, opaque, joints, span):
    """Fill the hidden patch beneath an opaque arm from adjacent garment pixels.

    Only infer short horizontal continuations inside the torso or between two
    visible pieces of the torso. No data outside the front arm is replaced.
    """
    width = labels.shape[1]
    y, x = np.ogrid[: labels.shape[0], :width]
    torso = (labels == PARTS.index("torso") + 1) & opaque
    arms = [PARTS.index(side + label) + 1 for side in SIDES for label in SEGMENTS[:3]]
    a = np.maximum.accumulate(np.where(torso, x, -width), axis=1)
    b = np.minimum.accumulate(np.where(torso, x, width * 2)[:, ::-1], axis=1)[:, ::-1]
    u, v, length = _axes(x, y, joints["neck"], joints["pelvis"])
    inside = (v <= 0.56 * span) | ((a >= 0) & (b < width))
    fill = (
        np.isin(labels, arms)
        & opaque
        & inside
        & (u >= 0)
        & (u < length)
        & (np.minimum(x - a, b - x) <= 0.39 * span)
    )
    row, col = np.nonzero(fill)
    if not len(row):
        return False
    before, after = a[row, col], b[row, col]
    edge = np.where(col - before < after - col, before, after)
    # Sample just beyond the seam to avoid stretching a dark contour.
    offset = np.clip((edge - col) * 0.3, -0.07 * span, 0.07 * span).astype(int)
    source = np.clip(edge + offset, 0, width - 1)
    pixels[row, col] = pixels[row, np.where(torso[row, source], source, edge)]
    # Soften striations inside the inferred colors only.
    blur = Image.fromarray(pixels).convert("RGBa").filter(ImageFilter.GaussianBlur(0.034 * span))
    pixels[row, col, :3] = np.asarray(blur.convert("RGBA"))[row, col, :3]
    return True


def _neighbors(mask):
    adjacent = np.zeros_like(mask)
    adjacent[:, :-1] |= mask[:, 1:]
    adjacent[:, 1:] |= mask[:, :-1]
    adjacent[:-1] |= mask[1:]
    adjacent[1:] |= mask[:-1]
    return adjacent


def _extend_seam(pixels, labels, opaque, name, span):
    """Continue a rear layer along contacts beyond the small pivot disc.

    Hair can cover a long section of a collar and the wrist cut can run
    across a wide sleeve. Grow *through* opaque pixels of the covering part
    only, so this cannot bridge open gaps in the silhouette.
    """
    part = PARTS.index(name) + 1
    inside = labels == part
    if name == "torso":
        # Fill beneath hair and enclosed sleeves. Extending the garment
        # outside its sides would leave a floating cuff when an arm lifts.
        enclosed = (
            np.maximum.accumulate(inside, axis=1) & np.maximum.accumulate(inside[:, ::-1], axis=1)[:, ::-1]
        )
        front = (labels == PARTS.index("head") + 1) | ((labels > part) & enclosed)
    elif name.endswith(("UpperArm", "Forearm")):
        front = labels == part + 1  # The next segment toward the fingertips.
    else:
        return
    eligible = front & opaque
    radius = min(32, max(2, round(0.115 * span)))
    # Restrict propagation and filtering to a band around the contact.
    y, x = np.nonzero(_neighbors(inside) & eligible)
    if not len(y):
        return
    bounds = np.s_[
        max(0, y.min() - radius) : y.max() + radius + 1, max(0, x.min() - radius) : x.max() + radius + 1
    ]
    grown = inside[bounds].copy()
    for _ in range(radius):
        grown |= _neighbors(grown) & eligible[bounds]
    local = pixels[bounds]
    extra = grown & (local[:, :, 3] == 0)
    if extra.any():
        # Average nearby garment pigment with alpha weights so transparent
        # black cannot leave a dark edge along a moving sleeve.
        source = Image.fromarray(local).convert("RGBa")
        diffuse = source.filter(ImageFilter.GaussianBlur(radius * 0.62)).convert("RGBA")
        local[extra, :3] = np.asarray(diffuse)[extra, :3]
        local[extra, 3] = 255


def split_parts(
    image: Image.Image,
    joints: dict[str, tuple[float, float]],
    polygons: dict[str, list[tuple[float, float]]],
) -> tuple[dict[str, Image.Image], list[str]]:
    """Split oriented RGBA art using pixel guides. Left and right are screen sides.

    Polygons are exclusive outlines at native resolution. The last one has
    priority in overlapping areas. Unoutlined parts claim all remaining pixels.
    Returned layers are ordered back to front for compositing.
    """
    if image.mode != "RGBA" or not image.getbbox():
        raise ValueError("Provide an isolated character with visible RGBA pixels.")
    if not {"neck", "pelvis"}.issubset(joints):
        raise ValueError("Supply both neck and pelvis for the body.")
    if not all(
        math.isfinite(x) and math.isfinite(y) and 0 <= x <= image.width and 0 <= y <= image.height
        for x, y in joints.values()
    ):
        raise ValueError("Joint coordinates must be inside the source image.")
    if "leftShoulder" in joints and "rightShoulder" in joints:
        span = math.dist(joints["leftShoulder"], joints["rightShoulder"])
    else:
        span = 0.8 * math.dist(joints["neck"], joints["pelvis"])
    if span < 1:
        raise ValueError("The shoulder span is too small to separate the limbs.")
    data = np.asarray(image)
    foreground = data[:, :, 3] > 0
    labels = _partition(image, joints, polygons, span)
    if polygons:
        override = Image.new("L", image.size)
        draw = ImageDraw.Draw(override)
        for name, outline in polygons.items():
            if name not in PARTS or not 3 <= len(outline) <= 256:
                raise ValueError(f"Provide 3–256 points for a valid body part ({name}).")
            if not all(0 <= x <= image.width and 0 <= y <= image.height for x, y in outline):
                raise ValueError(f"Outline for {name} must stay on the image.")
            area = sum(x1 * y2 - y1 * x2 for (x1, y1), (x2, y2) in zip(outline, outline[1:] + outline[:1]))
            if abs(area) < 1:
                raise ValueError(f"Outline for {name} has zero area.")
            draw.polygon([(x, y) for x, y in outline], fill=PARTS.index(name) + 1)
        hints = np.asarray(override)
        labels[hints > 0] = hints[hints > 0]
    labels[~foreground] = 0
    if np.any(foreground & (labels == 0)):
        raise ValueError("The outlines leave visible pixels unassigned.")
    opaque = data[:, :, 3] == 255
    overlays = list(_overlap(labels, opaque, joints, span))
    layers, warnings = {}, []
    for index, name in enumerate(PARTS, 1):
        mask = labels == index
        if not mask.any():
            if name in polygons:
                raise ValueError(
                    f"The {name} outline has no visible pixels. Check overlap and image bounds."
                )
            continue
        pixels = np.zeros_like(data)
        pixels[mask] = data[mask]
        for target, region, extra, donor in overlays:
            if target == name and name not in polygons:
                # Sample the rear part's own pigment. Copying the covering
                # pixels could attach scarf or coat fragments to moving limbs.
                pixels[region][extra] = np.median(data[region][donor], axis=0)
        if (
            name == "torso"
            and name not in polygons
            and _continue_torso(pixels, labels, opaque, joints, span)
        ):
            warnings.append("Torso colors continued under arms. Check the hidden areas on large rotations.")
        if name not in polygons:
            _extend_seam(pixels, labels, opaque, name, span)
        layers[name] = Image.fromarray(pixels)
    missing = [part for part in PARTS if part not in layers]
    if missing:
        warnings.append("No visible cutout for " + ", ".join(missing) + ".")
    return layers, warnings
