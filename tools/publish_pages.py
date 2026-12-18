"""Update the existing gh-pages branch using just the committed site assets.

Run after pushing main. This does not switch branches, use your staging area,
force a push or change the repository's Pages configuration.
"""
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
PUBLIC = ("index.html", ".nojekyll", "css", "js", "data", "licenses", "media", "downloads")


def git(*args):
    return subprocess.check_output(["git", *args], cwd=ROOT, text=True).strip()


def publish():
    git("fetch", "origin", "main", "gh-pages")
    source = git("rev-parse", "origin/main")
    parent = git("rev-parse", "origin/gh-pages")
    if git("rev-parse", "HEAD") != source:
        raise SystemExit("Check out the current origin/main before deploying.")
    entries = git("ls-tree", source + ":website", "--", *PUBLIC)
    roots = {line.split("\t", 1)[1] for line in entries.splitlines()}
    if roots != set(PUBLIC):
        raise SystemExit(f"Missing website files: {set(PUBLIC) - roots}")
    tree = subprocess.check_output(["git", "mktree"], input=entries+"\n", text=True, cwd=ROOT).strip()
    if tree == git("rev-parse", parent+"^{tree}"):
        print("The published tree is up to date.")
        return
    revision = git("commit-tree", tree, "-p", parent, "-m", "Publish website from " + source[:12])
    git("push", "origin", revision + ":refs/heads/gh-pages")


if __name__ == "__main__":
    publish()
