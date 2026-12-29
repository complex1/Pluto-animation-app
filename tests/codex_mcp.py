"""Optional end-to-end test using the official MCP client and an actual Pluto process."""

import asyncio
import json
import shutil
import sys
import tempfile
from pathlib import Path
from zipfile import ZipFile

from character_preparation_test import make_character
from codex_live import ROOT, launch
from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client


async def verify(home, env):
    studio = home / "Pluto Studio"
    with ZipFile(ROOT / "website/media/projects/stroll.zip") as sample:
        sample.extractall(studio / "Projects")
    assets = studio / "Assets"
    for filename in ("pluto-mark.png", "pluto-icon.png"):
        shutil.copyfile(ROOT / "assets/brand" / filename, assets / filename)
    (assets / "link.png").symlink_to(assets / "pluto-mark.png")
    server = StdioServerParameters(
        command=sys.executable, args=["-I", str(ROOT / "integration/codex/server.py")], env=env
    )
    async with stdio_client(server) as streams, ClientSession(*streams) as connection:
        await connection.initialize()
        tools = await connection.list_tools()
        assert {tool.name for tool in tools.tools} == {
            "status",
            "list_workspace",
            "preview",
            "preview_asset",
            "show_frame",
            "new_project",
            "open_project",
            "save_copy",
            "apply_edits",
            "undo",
            "redo",
            "analyze_character",
            "prepare_character",
            "preview_character_cues",
            "cue_character",
        }

        async def call(tool, fail=False, **args):
            reply = await connection.call_tool(tool, arguments=args)
            assert reply.isError == fail, (tool, reply.content[0].text[:300])
            if not fail:
                data = json.loads(reply.content[0].text)
                if len(reply.content) > 1:
                    assert reply.content[1].mimeType == "image/png"
                    data["image"] = reply.content[1].data
                return data

        assert "Stroll.celproj" in (await call("list_workspace"))["projects"]
        assert (await call("preview_asset", asset="pluto-mark.png"))["image"]
        for name in ("link.png", "../pluto-mark.png"):
            await call("preview_asset", asset=name, fail=True)
        intro = await call("status")
        sample = await call("open_project", token=intro["token"], project="Stroll.celproj")
        before = await call("preview", frame=26)
        cue = {"op": "set_pose", "source": "head", "layer": "Eyes · Poses", "frame": 25, "pose": "Blink"}
        laugh = dict(cue, layer="Mouth · Poses", frame=49, pose="Laugh")
        changed = await call(
            "apply_edits",
            token=sample["token"],
            frame=26,
            actions=[cue, dict(cue, pose="Look", frame=29), laugh],
        )
        assert before["image"] != changed["image"]
        assert (await call("status"))["dirty"]
        await call("undo", token=sample["token"], fail=True)
        undo = await call("undo", token=changed["token"])
        assert not undo["dirty"] and (await call("preview", frame=26))["image"] == before["image"]
        assert (await call("redo", token=undo["token"]))["image"] == changed["image"]
        saved = await call("save_copy", token=(await call("status"))["token"], project="June.celproj")
        await call("save_copy", token=saved["token"], project="June.celproj", fail=True)
        blank = await call("new_project", token=saved["token"], name="Actor", width=640, height=360)
        actions = [
            {"op": "import_image", "name": "Body", "asset": "pluto-mark.png", "width": 100},
            {
                "op": "create_expressions",
                "name": "Face",
                "width": 64,
                "poses": [{"name": "Front", "asset": "pluto-icon.png"}],
            },
            {
                "op": "create_rig",
                "name": "Rig",
                "bones": [
                    {"id": 1, "name": "Root", "head": [320, 200], "tail": [320, 120]},
                    {"id": 2, "name": "Top", "parent": 1, "head": [320, 120], "tail": [360, 120]},
                    {"id": 3, "name": "Tip", "parent": 2, "head": [360, 120], "tail": [400, 120]},
                ],
                "parts": [{"layer": "Body", "bone": 1}, {"layer": "Face", "bone": 3}],
                "ik": [{"tip": 3, "target": [400, 120]}],
            },
            {"op": "key_bone", "layer": "Rig", "frame": 24, "bone": 1, "rotation": 15},
            {"op": "key_ik", "layer": "Rig", "frame": 24, "tip": 3, "target": [370, 130]},
            {"op": "make_symbol", "layer": "Rig", "name": "Actor"},
            {"op": "place_symbol", "symbol": "Actor", "name": "Twin", "frame": 12},
            {"op": "key_layer", "layer": "Twin", "frame": 12, "x": 150},
        ]
        rig = await call("apply_edits", actions=actions, token=blank["token"], frame=24)
        assert rig["image"] != blank["image"] and len((await call("status"))["symbols"]) == 2
        first = await call("show_frame", token=rig["token"], frame=1)
        assert first["image"] != rig["image"]
        empty = await call("undo", token=first["token"])
        assert empty["image"] == blank["image"]

        # One file in, a natively editable character out. Analysis and failed
        # requests must leave the canvas, history and input bytes unchanged.
        original = make_character()
        (assets / "figure.png").write_bytes(original)
        await call("analyze_character", asset="link.png", fail=True)
        review = await call("analyze_character", asset="figure.png")
        assert review["image"] and review["bones"] == len(review["parts"]) == 14
        assert len(review["expressions"]) == 7 and len(review["mouthShapes"]) == 12
        setup = {"asset": "figure.png", "name": "Scout", "token": empty["token"]}
        await call("prepare_character", **setup, sha256="0" * 64, fail=True)
        await call("prepare_character", **setup, guides={"joints": {"leftEar": [1, 2]}}, fail=True)
        assert (await call("status"))["token"] == empty["token"]
        result = await call("prepare_character", **setup, sha256=review["sha256"])
        assert result["image"] != blank["image"] and result["preparation"]["parts"] == review["parts"]
        state = await call("status")
        assert len(state["symbols"]) == 3 and len(state["layers"]) == 2
        scout = next(s for s in state["symbols"] if s["name"] == "Scout")
        group = next(row for row in scout["layers"] if row["kind"] == "rig")
        assert len(group["bones"]) == 14 and len(group["ik"]) == 2
        assert sum("boneIds" in row for row in scout["layers"]) == 15
        removed = await call("undo", token=result["token"])
        assert removed["image"] == blank["image"] and not (await call("status"))["symbols"]
        restored = await call("redo", token=removed["token"])
        assert restored["image"] == result["image"]
        changes = [
            {"frame": 4, "expression": "Blink"},
            {"frame": 7, "mouth": "O"},
            {"frame": 10, "expression": "Original"},
            {"frame": 13, "mouth": "Rest"},
        ]
        await call("cue_character", name="Scout", cues=changes, token=empty["token"], fail=True)
        await call(
            "cue_character",
            name="Scout",
            token=restored["token"],
            fail=True,
            cues=changes + [{"frame": 90, "mouth": "U"}],
        )
        assert (await call("status"))["token"] == restored["token"]
        twin = await call("apply_edits", token=restored["token"], actions=[
            {"op": "place_symbol", "symbol": "Scout", "name": "Friend", "frame": 1},
            {"op": "key_layer", "layer": "Friend", "x": 118, "frame": 1},
        ])
        args = dict(name="Scout", cues=changes, frame=8, token=twin["token"], instance="Friend")
        before_pair = await call("status")
        shared = await call("preview_character_cues", **args)
        assert shared["previewOnly"] and shared["plan"]["placementCount"] == 2
        assert shared["plan"]["needsSharedConfirmation"]
        assert len(shared["plan"]["affectedHere"]) == 2 and len(shared["plan"]["cutouts"]) == 15
        await call("cue_character", **args, fail=True)
        single = await call("preview_character_cues", **args, make_unique=True)
        assert single["image"] != shared["image"] and single["plan"]["affectedPlacements"] == 1
        assert not single["plan"]["needsSharedConfirmation"]
        assert before_pair == await call("status")
        committed = await call("cue_character", **args, make_unique=True)
        assert committed["image"] == single["image"]
        updated = await call("status")
        assert len(updated["symbols"]) == 4
        assert next(row for row in updated["symbols"] if row["name"] == "Scout")["layers"] == scout["layers"]
        first_undo = await call("undo", token=committed["token"])
        assert (await call("status"))["symbols"] == before_pair["symbols"]
        restored = await call("undo", token=first_undo["token"])
        talk = await call("cue_character", name="Scout", cues=changes, frame=8, token=restored["token"])
        poses = [(await call("preview", frame=i))["image"] for i in (1, 6, 8, 12, 14)]
        assert poses[2] == talk["image"] and len(set(poses)) == 4
        assert poses[0] == poses[4] == result["image"]
        still = await call("undo", token=talk["token"])
        assert still["image"] == result["image"]
        again = await call("redo", token=still["token"])
        assert again["image"] == talk["image"]
        copy = await call("save_copy", token=again["token"], project="Scout.celproj")
        reopened = await call("open_project", token=copy["token"], project="Scout.celproj")
        assert (await call("preview", frame=8))["image"] == talk["image"]
        assert (assets / "figure.png").read_bytes() == original

        # An unwrapped character can be cued on the main timeline too.
        expanded = await call(
            "prepare_character",
            token=reopened["token"],
            asset="figure.png",
            name="Robin",
            wrap=False,
            ik="off",
            height=240,
        )
        neutral = await call("preview", frame=1)
        live = await call(
            "cue_character",
            token=expanded["token"],
            name="Robin",
            cues=[{"frame": 1, "expression": "Happy", "mouth": "E"}],
            frame=1,
        )
        assert live["image"] != neutral["image"]
        assert not next(row for row in (await call("status"))["layers"] if row["name"] == "Robin · Rig")[
            "ik"
        ]
        print("15 MCP tools, 9 actions, single-image rigs, independent cues, persistence and undo passed")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(dir="/tmp", prefix="pluto-mcp-") as temp:
        home = Path(temp)
        app, env = launch(sys.argv[1], home)
        try:
            asyncio.run(verify(home, env))
        finally:
            app.terminate()
            app.wait(timeout=10)
