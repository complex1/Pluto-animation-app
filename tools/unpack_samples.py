"""Extract the bundled .celproj samples without overwriting an artist's work."""
import argparse
import json
from pathlib import Path, PurePosixPath
import tempfile
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[1]
RELEASES = {
    "campus-flight": "1", "ready-for-takeoff": "2", "golden-hour": "2.1",
    "night-drift": "3", "tidal-lights": "3.1", "long-swim": "3.1.1",
    "duet": "3.2", "clockwork": "3.3", "stroll": "3.4", "airtime": "3.5",
    "neon": "4", "bloom": "4.1", "stride": "5", "lanterns": "5.1",
    "kingfisher": "6", "afterglow": "6.2", "ink-and-water": "6.3",
    "shaping-ink": "6.4", "tidal-curves": "6.5", "foxglove": "6.6",
    "orbit": "6.7", "moon-tide": "6.8", "firefly": "6.9",
    "alpine-crossing": "6.10", "skyward": "6.11", "paper-arc": "7.5",
    "between-flights": "7.6", "wing-beats": "7.7", "field-notes": "7.8",
}


def extract(slug, out):
    archive = ROOT / "website" / "media" / "projects" / (slug + ".zip")
    dest = out / ("P" + RELEASES[slug] + "-sample")
    with ZipFile(archive) as sample:
        roots = {PurePosixPath(name).parts[0] for name in sample.namelist()}
        if len(roots) != 1:
            raise ValueError(f"Expected a single project in {archive}")
        folder = roots.pop()
        if not folder.endswith(".celproj") or folder[:-8].lower().replace(" ", "-") != slug:
            raise ValueError(f"Project name does not match {archive}")
        for item in sample.infolist():
            name = item.filename
            if ("/../" in name or "\\" in name or ":" in name or
                    not name.startswith(folder + "/")):
                raise ValueError(f"Unexpected member in {archive}")
        target = dest / folder
        if target.exists() or target.is_symlink():
            print("Keeping", target)
            return
        dest.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=dest) as temp:
            sample.extractall(temp)
            project = Path(temp) / folder
            json.loads((project / "manifest.json").read_text(encoding="utf-8"))
            project.rename(target)
        print("Extracted", target)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("ids", nargs="*", help="Optional project IDs, for example stride golden-hour")
    parser.add_argument("--output", type=Path, default=ROOT / "dist")
    args = parser.parse_args()
    if set(args.ids) - RELEASES.keys():
        parser.error("Choose from " + ", ".join(RELEASES))
    for slug in args.ids or RELEASES:
        extract(slug, args.output)
