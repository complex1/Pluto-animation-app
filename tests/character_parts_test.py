"""Regression tests for single-image cutouts and overlap at rig pivots."""

import sys
import unittest
from pathlib import Path

from PIL import Image, ImageDraw

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "integration/codex"))
from character_parts import split_parts


def figure(scale=1):
    art = Image.new("RGBA", (200, 280))
    draw = ImageDraw.Draw(art)
    joints = {"crown": (100, 10), "neck": (100, 85), "pelvis": (100, 170)}
    for side, sign in (("left", -1), ("right", 1)):
        points = [
            (100 + sign * x, y)
            for x, y in ((30, 98), (58, 116), (76, 135), (15, 169), (20, 209), (25, 241))
        ]
        for kind, point in zip(("Shoulder", "Elbow", "Wrist", "Hip", "Knee", "Ankle"), points):
            joints[side + kind] = point
        draw.line(points[:3], "#337788", width=14)
        x = 100 + sign * 84
        draw.ellipse((x - 10, 134, x + 10, 154), "#faac76")
        draw.line(points[3:], "#372e46", width=20)
        x = 100 + sign * 30
        draw.rectangle((x - 15, 240, x + 15, 258), "#cc6226")
    draw.rectangle((70, 80, 130, 170), "#339aaa")
    draw.ellipse((58, 10, 142, 85), "#faac76")
    draw.point((42, 116), (10, 74, 40, 95))  # Semitransparent pixel at the elbow.
    if scale > 1:
        art = art.resize((200 * scale, 280 * scale), Image.Resampling.NEAREST)
        joints = {k: (x * scale, y * scale) for k, (x, y) in joints.items()}
    return art, joints


class CutoutTests(unittest.TestCase):
    def assert_rebuilds(self, original, parts):
        result = Image.new("RGBA", original.size)
        for part in parts.values():
            self.assertEqual(part.size, original.size)
            self.assertEqual(part.mode, "RGBA")
            result.alpha_composite(part)
        self.assertTrue(result.tobytes() == original.tobytes())

    def test_registrations_and_rest_pixels(self):
        for scale in (1, 3):  # Both sides of the bounded analysis threshold.
            with self.subTest(scale=scale):
                art, joints = figure(scale)
                before = art.tobytes()
                parts, _ = split_parts(art, joints, {})
                self.assertEqual(len(parts), 14)
                self.assertTrue(art.tobytes() == before)
                self.assert_rebuilds(art, parts)
                for side, sign in (("left", -1), ("right", 1)):
                    for part, x, y in (
                        ("UpperArm", 46, 108),
                        ("Forearm", 68, 126),
                        ("Hand", 84, 144),
                        ("Thigh", 17, 191),
                        ("Shin", 22, 227),
                        ("Foot", 32, 251),
                    ):
                        pos = ((100 + sign * x) * scale, y * scale)
                        self.assertEqual(parts[side + part].getpixel(pos), art.getpixel(pos))
                self.assertEqual(parts["head"].getpixel((100 * scale, 40 * scale))[3], 255)
                # Joint padding should use the trousers' color, never a coat fragment.
                self.assertEqual(parts["leftThigh"].getpixel((85 * scale, 168 * scale)), (55, 46, 70, 255))

    def test_overlapping_polygons_and_hidden_shirt(self):
        art, joints = figure()
        arm = [(82, 120), (111, 120), (111, 136), (82, 136)]
        hand = [(103, 120), (116, 120), (116, 136), (103, 136)]
        ImageDraw.Draw(art).rectangle((82, 120, 116, 136), "#c84c41")
        parts, notes = split_parts(art, joints, {"leftForearm": arm, "leftHand": hand})
        self.assert_rebuilds(art, parts)
        self.assertTrue(any("under arms" in note for note in notes))
        self.assertEqual(parts["leftForearm"].getbbox(), (82, 120, 103, 137))
        self.assertEqual(parts["leftHand"].getbbox(), (103, 120, 117, 137))
        self.assertEqual(parts["torso"].getpixel((90, 129)), (51, 154, 170, 255))

    def test_incomplete_guides(self):
        art, _ = figure()
        parts, notes = split_parts(art, {"neck": (100, 85), "pelvis": (100, 170)}, {})
        self.assert_rebuilds(art, parts)
        self.assertEqual(list(parts), ["torso"])
        self.assertIn("leftFoot", notes[-1])

    def test_wide_collar_and_cuff_stay_filled_beyond_the_pivots(self):
        art, joints = figure()
        draw = ImageDraw.Draw(art)
        draw.rectangle((60, 64, 137, 91), "#ff5566")
        draw.rectangle((75, 85, 90, 85), (0, 0, 0, 0))  # Gap between hair strands.
        draw.point((110, 88), (80, 23, 56, 120))
        draw.rectangle((8, 120, 38, 140), "#ee8925")
        draw.rectangle((8, 136, 38, 147), "#ff5566")
        parts, _ = split_parts(
            art,
            joints,
            {
                "head": [(0, 0), (200, 0), (200, 91), (0, 91)],
                "leftHand": [(0, 136), (38, 136), (38, 168), (0, 168)],
            },
        )
        self.assert_rebuilds(art, parts)
        collar = parts["torso"]
        self.assertEqual(collar.getpixel((80, 88))[3], 255)
        self.assertLess(collar.getpixel((80, 88))[0], 100)  # The shirt's pigment.
        self.assertEqual(collar.getpixel((80, 84))[3], 0)  # No bridging across the gap.
        self.assertEqual(collar.getpixel((110, 88))[3], 0)  # Preserve translucency.
        self.assertEqual(parts["leftForearm"].getpixel((34, 138))[3], 255)

    def test_invalid_guides_do_not_discard_art(self):
        art, joints = figure()
        for invalid in (
            {"tail": [(1, 2), (3, 4), (8, 1)]},
            {"leftFoot": [(1, 2), (3, 4), (8, 1)]},  # Outside silhouette.
            {"head": [(2, 5), (3, 5), (4, 5)]},
            {"torso": [(0, 0), (1, 1), (float("nan"), 100)]},
        ):
            with self.subTest(invalid=invalid), self.assertRaises(ValueError):
                split_parts(art, joints, invalid)
        with self.assertRaisesRegex(ValueError, "unassigned"):
            split_parts(
                art, {"neck": (100, 85), "pelvis": (100, 170)}, {"torso": [(0, 0), (100, 100), (0, 100)]}
            )
        with self.assertRaisesRegex(ValueError, "coincide"):
            split_parts(art, dict(joints, leftElbow=joints["leftShoulder"]), {})
        with self.assertRaises(ValueError):
            split_parts(Image.new("RGBA", (20, 20)), joints, {})


if __name__ == "__main__":
    unittest.main()
