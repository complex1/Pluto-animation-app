"""Configure one local artist workspace without changing user-wide Codex settings."""

import json
import os
import platform
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent


def build_vision():
    """Compile for this Mac and publish only a successful build."""
    if sys.platform != "darwin":
        return
    try:
        # Check first so a fresh Mac won't prompt to install developer tools.
        subprocess.run(["/usr/bin/xcode-select", "-p"], check=True, stdout=subprocess.DEVNULL)
        with tempfile.TemporaryDirectory(dir=HERE, prefix=".vision-") as scratch:
            output = Path(scratch) / "vision_character"
            subprocess.run(
                [
                    "/usr/bin/xcrun",
                    "--sdk",
                    "macosx",
                    "swiftc",
                    "-O",
                    "-target",
                    f"{platform.machine()}-apple-macosx11.0",
                    str(HERE / "VisionCharacter.swift"),
                    "-o",
                    str(output),
                ],
                check=True,
                timeout=120,
            )
            output.replace(HERE / output.name)
        print(HERE / output.name)
    except (OSError, subprocess.SubprocessError) as exc:
        print(
            f"Warning: optional Apple Vision helper could not be built ({exc}). "
            "Character preparation can continue with the built-in image analysis. "
            "Check Xcode Command Line Tools to enable Vision.",
            file=sys.stderr,
        )


def create_if_absent(path, text):
    try:
        with path.open("x", encoding="utf-8") as stream:
            stream.write(text)
    except FileExistsError:
        if path.is_symlink() or path.read_text(encoding="utf-8") != text:
            raise SystemExit(f"Keeping your existing {path}. Review it before adding Pluto.")
    print(path)


def setup():
    root = Path(os.environ.get("PLUTO_WORKSPACE") or Path.home() / "Pluto Studio")
    if not root.is_absolute():
        raise SystemExit("Choose an absolute path for PLUTO_WORKSPACE.")
    for folder in (root, root / "Projects", root / "Assets", root / ".codex"):
        if folder.is_symlink():
            raise SystemExit(f"Choose a directory without links at {folder}")
        folder.mkdir(parents=True, exist_ok=True)
    # Keep the venv's Python entry point. Resolving the symlink to the system
    # interpreter would silently lose the server's installed packages.
    python = json.dumps(sys.executable, ensure_ascii=False)
    server = json.dumps(str(HERE / "server.py"), ensure_ascii=False)
    workspace = json.dumps(str(root), ensure_ascii=False)
    config = f"""[mcp_servers.pluto]
command = {python}
args = ["-I", {server}]
startup_timeout_sec = 20
tool_timeout_sec = 30

[mcp_servers.pluto.env]
PLUTO_WORKSPACE = {workspace}
"""
    create_if_absent(root / ".codex/config.toml", config)
    create_if_absent(root / "AGENTS.md", (HERE / "artist-workspace.md").read_text(encoding="utf-8"))
    build_vision()


if __name__ == "__main__":
    setup()
