"""Regression tests for the isolated facial acting and lip-sync channels."""

import sys
import unittest
from pathlib import Path

from PIL import Image, ImageDraw

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "integration/codex"))
from character_face import EXPRESSIONS, VISEMES, make_face


def drawing():
    head = Image.new("RGBA", (180, 172))
    draw = ImageDraw.Draw(head)
    draw.ellipse((15, 17, 161, 151), (62, 38, 29, 140))
    draw.ellipse((16, 18, 160, 150), "#a56b50")
    boxes = {"mouth": [67, 103, 111, 121]}
    for side, x in (("left", 59), ("right", 115)):
        boxes[side + "Eye"] = [x - 14, 56, x + 14, 92]
        boxes[side + "Brow"] = [x - 15, 44, x + 14, 54]
        draw.ellipse((x - 12, 58, x + 12, 90), "#261728")
        draw.ellipse((x - 7, 63, x - 2, 68), "#ffffff")
        draw.line((x - 12, 50, x + 11, 47), fill="#453225", width=3)
    draw.arc((71, 92, 107, 118), 20, 160, fill="#291827", width=4)
    return head, boxes


class FaceTests(unittest.TestCase):
    def test_rest_and_registration(self):
        head, guides = drawing()
        original = head.tobytes()
        faces, lips, notes = make_face(head, guides)
        self.assertEqual(notes, [])
        self.assertEqual(head.tobytes(), original)
        self.assertEqual(tuple(dict(faces)), EXPRESSIONS)
        self.assertEqual(tuple(dict(lips)), VISEMES)
        self.assertEqual(len({p.tobytes() for _, p in faces}), 7)
        self.assertEqual(len({p.tobytes() for _, p in lips}), 12)
        self.assertEqual(Image.alpha_composite(faces[0][1], lips[0][1]).tobytes(), original)
        for _, cel in faces + lips:
            self.assertEqual((cel.mode, cel.size), ("RGBA", head.size))

    def test_channels_do_not_leak(self):
        head, guides = drawing()
        faces, lips, _ = make_face(head, guides)
        neutral = dict(faces)["Original"]
        skin = head.getpixel((63, 113))
        for _, face in faces:
            self.assertEqual(face.crop(guides["mouth"]).getcolors(), [(44 * 18, skin)])
            self.assertEqual(face.getchannel("A").tobytes(), head.getchannel("A").tobytes())
        self.assertEqual(dict(faces)["Blink"].getpixel((59, 72)), skin)
        self.assertNotEqual(head.getpixel((59, 72)), skin)
        self.assertEqual(
            dict(faces)["Wink"].crop(guides["rightEye"]).tobytes(), head.crop(guides["rightEye"]).tobytes()
        )
        for _, cel in lips:
            self.assertTrue(cel.getbbox())
            overlay = Image.alpha_composite(neutral, cel)
            self.assertEqual(overlay.crop((0, 0, 180, 92)).tobytes(), head.crop((0, 0, 180, 92)).tobytes())

    def test_bounds(self):
        head, guides = drawing()
        for updates in (
            {"leftEye": None},
            {"mouth": [0, 0, 8, 6]},
            {"mouth": [59, 65, 99, 82]},
            {"leftEye": [5, 5, 165, 90]},
            {"leftBrow": [-1, 6, 20, 22]},
            {"rightEye": [1, 2, float("nan"), 4]},
        ):
            with self.subTest(updates), self.assertRaises(ValueError):
                make_face(head, {**guides, **updates})


if __name__ == "__main__":
    unittest.main()
