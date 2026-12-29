"""Exercise the actual editor in an isolated home. No MCP dependencies for CTest."""
import base64
import json
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]


def launch(binary, home):
    env = dict(os.environ, HOME=str(home), CFFIXED_USER_HOME=str(home),
               XDG_CONFIG_HOME=str(home / "config"), XDG_DATA_HOME=str(home / "data"),
               QT_QPA_PLATFORM="offscreen", PLUTO_WORKSPACE=str(home / "Pluto Studio"))
    app = subprocess.Popen([binary, "--codex"], env=env)
    for _ in range(300):
        if app.poll() is not None:
            raise RuntimeError(f"Pluto exited with {app.returncode}")
        if (home / ".pluto-codex/live.sock").is_socket():
            return app, env
        time.sleep(.05)
    app.kill()
    app.wait()
    raise RuntimeError("No live Pluto socket in the test home")


def check(home):
    endpoint = home / ".pluto-codex/live.sock"
    assert endpoint.parent.stat().st_mode & 0o777 == 0o700

    def send(line):
        with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as conn:
            conn.settimeout(12)
            conn.connect(str(endpoint))
            conn.sendall(line + b"\n")
            with conn.makefile("rb") as reader:
                return json.loads(reader.readline())

    def call(op, state=None, fail=False, **kwargs):
        if state:
            kwargs["token"] = state["token"]
        result = send(json.dumps(dict(op=op, **kwargs)).encode())
        assert result["ok"] != fail, (op, result.get("error", "unexpected success"))
        return result

    assert not send(b"broken")["ok"]
    assert not send(b"[]")["ok"]
    intro = call("status")
    call("new", intro, fail=True, name="Bad", width=48, height=48, frames=24, fps=37)
    blank = call("new", intro, name="Wave", width=320, height=180, frames=48, fps=24)
    assert blank["dirty"] and not blank["canUndo"]
    assert blank["token"] != intro["token"]
    call("new", blank, fail=True, name="Blocked", width=48, height=48, frames=24, fps=12)
    call("preview", frame=0, fail=True)
    still = call("preview", frame=14)
    assert still["previewFrame"] == 14 and call("status")["frame"] == 1
    image = base64.b64encode((ROOT / "assets/brand/pluto-mark.png").read_bytes()).decode()
    add = dict(op="import_image", name="Planet", image=image, width=72)
    rotate = dict(op="key_layer", layer="Planet", frame=14, rotation=32, x=58)
    call("apply", intro, fail=True, actions=[add])
    call("apply", blank, fail=True, actions=[add, dict(rotate, layer=999)])
    call("apply", blank, fail=True, actions=[add], frame=49)
    assert call("status")["token"] == blank["token"]
    edited = call("apply", blank, actions=[add, rotate], frame=14)
    assert edited["frame"] == 14 and edited["png"] != still["png"]
    assert len(call("status")["layers"]) == 2
    call("undo", blank, fail=True)
    undone = call("undo", edited)
    assert undone["png"] == blank["png"] and not undone["canUndo"] and undone["canRedo"]
    assert len(call("status")["layers"]) == 1
    call("apply", blank, fail=True, actions=[add])
    redone = call("redo", undone)
    assert redone["png"] == edited["png"]
    frame1 = call("show", redone, frame=1)
    assert frame1["png"] != edited["png"] and call("status")["frame"] == 1
    call("undo", redone, fail=True)
    call("save_copy", frame1, fail=True, project="../Bad.celproj")
    saved = call("save_copy", frame1, project="Wave.celproj")
    assert not saved["dirty"] and saved["canUndo"]
    call("save_copy", saved, fail=True, project="Wave.celproj")
    projects = home / "Pluto Studio/Projects"
    (projects / "Link.celproj").symlink_to(projects / "Wave.celproj")
    assert call("list")["projects"] == ["Wave.celproj"]
    call("open", saved, fail=True, project="Link.celproj")
    reopened = call("open", saved, project="Wave.celproj")
    assert not reopened["canUndo"] and reopened["png"] == frame1["png"]
    assert call("preview", frame=14)["png"] == edited["png"]
    call("apply", saved, fail=True, actions=[rotate])
    assert call("status")["token"] == reopened["token"]
    print("Live editor, atomic changes, guarded history, project copy and reopen passed")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(dir="/tmp", prefix="pluto-live-") as temp:
        home = Path(temp)
        app, env = launch(sys.argv[1], home)
        try:
            check(home)
        finally:
            app.terminate()
            app.wait(timeout=10)
        subprocess.run([sys.argv[1], "--self-test", "connection"],
                       env=dict(env, PLUTO_TEST_CONNECTION="1"), check=True, timeout=15)
        with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as client:
            assert client.connect_ex(str(home / ".pluto-codex/live.sock")) != 0
