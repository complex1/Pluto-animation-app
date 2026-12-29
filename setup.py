#!/usr/bin/env python3
"""Configure, build, and smoke-test Pluto with an existing Qt desktop kit."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parent


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--qt", type=Path, default=os.environ.get("QTDIR"),
                        help="Qt desktop kit root (defaults to QTDIR or CMake discovery)")
    parser.add_argument("--vcpkg", type=Path, default=os.environ.get("VCPKG_ROOT") if os.name == "nt" else None,
                        help="vcpkg installation with zlib and sqlite3 installed")
    parser.add_argument("--build-dir", type=Path, default=ROOT / "build" / "dev")
    parser.add_argument("-j", "--jobs", type=int, default=4)
    parser.add_argument("--samples", action="store_true", help="Also unpack the bundled sample projects")
    parser.add_argument("--no-test", action="store_true", help="Skip the offscreen smoke tests")
    args = parser.parse_args()
    if args.jobs < 1:
        parser.error("Choose at least one build job")
    for command in ["cmake"] + ([] if args.no_test else ["ctest"]):
        if not shutil.which(command):
            parser.error(f"{command} is missing. Install CMake 3.22 or newer. See docs/SETUP.md")
    out = args.build_dir.resolve()
    env = os.environ.copy()
    runtime_paths = []
    configure = ["cmake", "-S", ROOT, "-B", out, "-DCMAKE_BUILD_TYPE=Release", "-DBUILD_TESTING=ON"]
    if os.name == "nt":
        configure += ["-G", "Visual Studio 17 2022", "-A", "x64"]
    if args.qt:
        qt = args.qt.expanduser().resolve()
        if not (qt / "lib/cmake/Qt6/Qt6Config.cmake").is_file():
            parser.error(f"Qt6Config.cmake missing under {qt}. Select the desktop kit directory.")
        configure.append(f"-DCMAKE_PREFIX_PATH={qt.as_posix()}")
        runtime_paths.append(str(qt / "bin"))
    if args.vcpkg:
        vcpkg = args.vcpkg.expanduser().resolve()
        toolchain = vcpkg / "scripts/buildsystems/vcpkg.cmake"
        if not toolchain.is_file():
            parser.error(f"vcpkg toolchain not found at {toolchain}")
        configure.append(f"-DCMAKE_TOOLCHAIN_FILE={toolchain.as_posix()}")
        if os.name == "nt":
            runtime_paths.append(str(vcpkg / "installed/x64-windows/bin"))
    env["PATH"] = os.pathsep.join([*runtime_paths, env["PATH"]])

    subprocess.run(configure, check=True, env=env)
    subprocess.run(["cmake", "--build", out, "--config", "Release", "--target", "Pluto",
                    "--parallel", str(args.jobs)], check=True, env=env)
    if not args.no_test:
        subprocess.run(["ctest", "--test-dir", out, "-C", "Release", "--output-on-failure",
                        "--no-tests=error", "-R", "^(editor_smoke|drawer_workspace|home_workspace)$"],
                       check=True, env=env)
    if args.samples:
        subprocess.run([sys.executable, ROOT / "tools/unpack_samples.py"], check=True)
    if sys.platform == "darwin":
        binary = out / "Pluto.app"
    elif os.name == "nt":
        binary = out / "Release/Pluto.exe"
    else:
        binary = out / "Pluto"
    print(f"Built {binary}")
    missing = [c for c in ("ffmpeg", "ffprobe", "ffplay") if not shutil.which(c, path=env["PATH"])]
    if missing:
        print("Optional media tools missing from PATH:", ", ".join(missing))
    print("For launch commands and runtime library paths, see docs/SETUP.md.")


if __name__ == "__main__":
    try:
        main()
    except subprocess.CalledProcessError as error:
        sys.exit(error.returncode)
