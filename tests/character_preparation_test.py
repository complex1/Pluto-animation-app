"""End-to-end character preparation tests without a running Pluto process."""

import base64
import hashlib
import io
import sys
import unittest
from pathlib import Path
from unittest.mock import patch

from PIL import Image, ImageDraw

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "integration/codex"))
from character import Cue, Guides, cues, prepare


def _png(image):
    out = io.BytesIO()
    image.save(out, "PNG")
    return out.getvalue()


def make_character() -> bytes:
    """A single front-facing drawing for both the preparation and live MCP tests."""
    image = Image.new("RGBA", (250, 400))
    draw = ImageDraw.Draw(image)
    skin, ink, shirt = "#e79c71", "#271f39", "#31829c"
    for sign in (-1, 1):

        def point(dx, y, sign=sign):
            return (125 + sign * dx, y)

        draw.line([point(17, 247), point(32, 360)], "#514269", width=26)
        x, y = point(37, 364)
        draw.rounded_rectangle((x - 19, y - 11, x + 19, y + 12), radius=8, fill=ink)
        draw.line([point(30, 183), point(58, 216), point(75, 252)], shirt, width=23, joint="curve")
        x, y = point(78, 259)
        draw.ellipse((x - 12, y - 13, x + 12, y + 13), skin)
    draw.rounded_rectangle((86, 168, 164, 258), radius=14, fill=shirt)
    draw.rectangle((111, 151, 139, 180), skin)
    draw.ellipse((55, 20, 195, 162), skin)
    for x in (94, 156):
        draw.ellipse((x - 7, 84, x + 7, 104), ink)
        draw.ellipse((x - 4, 88, x, 92), "white")
    draw.arc((110, 111, 140, 132), 15, 165, fill=ink, width=4)
    return _png(image)


class PreparationTests(unittest.TestCase):
    def setUp(self):
        # Exercise local detection deterministically, including on Macs with Vision.
        vision = patch("character_detection.vision", return_value={})
        self.vision = vision.start()
        self.addCleanup(vision.stop)
        self.data = make_character()

    def test_automatic_rig_reassembles_source_from_actions(self):
        actor = prepare(self.data)
        self.assertEqual(actor.report["sha256"], hashlib.sha256(self.data).hexdigest())
        self.assertEqual(actor.report["method"]["face"], "ink geometry")
        self.assertEqual(len(actor.report["parts"]), 14)
        self.assertEqual(len(actor.bones), 14)
        self.assertEqual(len(actor.chains), 2)
        self.assertEqual(actor.bindings["mouth"], actor.bindings["head"])
        with Image.open(io.BytesIO(actor.review())) as sheet:
            sheet.verify()

        # Exercise the exported PNGs, crop origins and stage placements together.
        source = Image.open(io.BytesIO(self.data))
        actions = actor.actions("Dot", source.size, height=None, wrap=True)
        rig, symbol = actions[-2:]
        self.assertEqual(rig["op"], "create_rig")
        self.assertEqual(symbol, {"op": "make_symbol", "layer": rig["name"], "name": "Dot"})
        self.assertCountEqual([b["layer"] for b in rig["parts"]], [a["name"] for a in actions[:-2]])
        self.assertEqual({b["bone"] for b in rig["parts"]}, {b["id"] for b in rig["bones"]})
        self.assertEqual([len(a["poses"]) for a in actions if "poses" in a], [7, 12])
        assembled = Image.new("RGBA", source.size)
        for action in actions[:-2]:
            cel = action["poses"][0] if "poses" in action else action
            with Image.open(io.BytesIO(base64.b64decode(cel["image"]))) as part:
                self.assertEqual(action["width"], part.width)
                x, y = action["x"] - part.width / 2, action["y"] - part.height / 2
                self.assertEqual((x, y), (int(x), int(y)))
                assembled.alpha_composite(part, (int(x), int(y)))
        self.assertEqual(assembled.tobytes(), source.tobytes())

    def test_border_matte_preserves_white_highlights(self):
        image = Image.open(io.BytesIO(self.data))
        flat = Image.new("RGB", image.size, "white")
        flat.paste(image, mask=image)
        actor = prepare(_png(flat))
        self.assertEqual(actor.report["method"]["background"], "border matte")
        self.assertEqual(actor.image.getpixel((0, 0))[3], 0)
        self.assertEqual(actor.image.getpixel((92, 90)), (255, 255, 255, 255))

    def test_multiple_people_require_an_outline(self):
        self.vision.return_value = {"people": 2}
        with self.assertRaisesRegex(ValueError, "Multiple"):
            prepare(self.data)
        actor = prepare(self.data, Guides(outline=[[100, 0], [900, 0], [900, 1000], [100, 1000]]))
        self.assertEqual(actor.report["method"]["background"], "guided outline")

    def test_vision_landmarks_use_screen_sides_and_accept_corrections(self):
        self.vision.return_value = {
            "people": 1,
            "faces": [
                {
                    "leftEye": [146, 80, 167, 108],
                    "rightEye": [83, 80, 105, 108],
                    "mouth": [106, 120, 144, 136],
                }
            ],
            "joints": {
                "leftShoulder": [155, 183, 0.9],
                "rightShoulder": [95, 183, 0.9],
                "leftElbow": [183, 216, 0.89],
                "leftWrist": [0, 0, 0.1],
            },
        }
        actor = prepare(self.data, Guides(joints={"leftShoulder": [384, 450]}))
        self.assertEqual(actor.report["method"]["face"], "Apple Vision")
        self.assertEqual(actor.report["method"]["visionJoints"], 3)
        self.assertEqual(actor.features["leftEye"], [83, 80, 105, 108])
        self.assertEqual(actor.joints["leftShoulder"], (96, 180))
        self.assertEqual(actor.joints["rightElbow"], (183, 216))
        self.assertNotEqual(actor.joints["rightWrist"], (0, 0))

    def test_oriented_jpeg_uses_upright_bounds(self):
        image = Image.open(io.BytesIO(self.data))
        flat = Image.new("RGB", image.size, "white")
        flat.paste(image, mask=image)
        exif = Image.Exif()
        exif[274] = 6
        stream = io.BytesIO()
        flat.transpose(Image.Transpose.ROTATE_90).save(stream, "JPEG", quality=95, exif=exif)
        actor = prepare(stream.getvalue())
        self.assertEqual(actor.image.size, image.size)
        self.assertEqual(actor.report["method"]["background"], "border matte")
        self.assertEqual(len(actor.layers), 15)

    def test_manual_corrections_and_ik_modes(self):
        guides = Guides(
            joints={"leftWrist": [200, 630]},
            features={"mouth": [424, 300, 576, 340]},
            polygons={"leftHand": [[120, 630], [244, 630], [244, 690], [120, 690]]},
            outline=[[100, 0], [900, 0], [900, 1000], [100, 1000]],
        )
        actor = prepare(self.data, guides, ik="all")
        self.assertEqual(actor.report["method"]["background"], "guided outline")
        self.assertEqual(actor.joints["leftWrist"], (50, 252))
        self.assertEqual(actor.features["mouth"], [106, 120, 144, 136])
        expected_hand = Image.new("RGBA", actor.image.size)
        expected_hand.paste(actor.image.crop((30, 252, 62, 277)), (30, 252))
        self.assertEqual(actor.layers["leftHand"][0][1].tobytes(), expected_hand.tobytes())
        self.assertEqual(len(actor.chains), 4)
        self.assertIn([50, 252], [chain["target"] for chain in actor.chains])
        replay = Guides(**actor.report["guides"])
        self.assertEqual(replay.polygons, guides.polygons)
        self.assertEqual(replay.outline, guides.outline)
        repeated = prepare(self.data, replay, ik="off")
        self.assertEqual(repeated.joints, actor.joints)
        self.assertEqual(repeated.features, actor.features)
        self.assertEqual(repeated.chains, [])
        actions = repeated.actions("Dot", (500, 800), height=None, wrap=False)
        self.assertEqual(actions[-1]["op"], "create_rig")
        self.assertEqual(
            actions[-1]["bones"][0]["head"],
            [actor.joints["pelvis"][0] + 125, actor.joints["pelvis"][1] + 200],
        )

    def test_invalid_inputs(self):
        for invalid in (
            {"features": {"nose": [1, 2, 3, 4]}},
            {"joints": {"neck": [500, 1001]}},
            {"features": {"mouth": [700, 300, 400, 310]}},
            {"outline": [[0, 0], [100, 100]]},
        ):
            with self.subTest(invalid), self.assertRaises(ValueError):
                Guides(**invalid)
        for size in ((20, 40), (250, 400)):
            with self.subTest(size), self.assertRaises(ValueError):
                prepare(_png(Image.new("RGBA", size)))
        for guides in (
            Guides(features={"mouth": [0, 0, 80, 40]}),
            Guides(joints={"leftElbow": [200, 630], "leftWrist": [200, 630]}),
            Guides(polygons={"leftHand": [[0, 0], [20, 0], [20, 20]]}),
        ):
            with self.subTest(guides), self.assertRaises(ValueError):
                prepare(self.data, guides)
        actor = prepare(self.data)
        for name, stage in ((" Dot", (640, 360)), ("Dot", (32, 32)), ("Dot", (5000, 500))):
            with self.subTest(name=name, stage=stage), self.assertRaises(ValueError):
                actor.actions(name, stage, height=None, wrap=True)

    def test_independent_pose_tracks(self):
        blink = Cue(frame=8, expression="Blink")
        vowel = Cue(frame=8, mouth="AI")
        actions = cues("Dot", [blink, vowel], source="Dot")
        self.assertEqual(
            actions,
            [
                {
                    "op": "set_pose",
                    "source": "Dot",
                    "layer": "Dot · Expression",
                    "frame": 8,
                    "pose": "Blink",
                },
                {"op": "set_pose", "source": "Dot", "layer": "Dot · Mouth", "frame": 8, "pose": "AI"},
            ],
        )
        self.assertEqual(actions, cues("Dot", [Cue(frame=8, expression="Blink", mouth="AI")], source="Dot"))
        for changes in (
            [blink, Cue(frame=8, expression="Happy")],
            [vowel, vowel],
            [Cue(frame=1)],
            [Cue(frame=n + 1, expression="Sad", mouth="O") for n in range(65)],
        ):
            with self.assertRaises(ValueError):
                cues("Dot", changes)
        for invalid in ({"frame": 0}, {"frame": 1, "expression": "AI"}, {"frame": 1, "mouth": "Blink"}):
            with self.subTest(invalid), self.assertRaises(ValueError):
                Cue(**invalid)


if __name__ == "__main__":
    unittest.main()
