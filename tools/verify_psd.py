"""Check Moon tide and import four independent PSDs using psd-tools, Pillow and NumPy."""
import argparse
from importlib.metadata import version
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

import numpy as np
from PIL import Image
from psd_tools import PSDImage
from psd_tools.constants import BlendMode, ColorMode, Compression


def check(ok, message):
    if not ok:
        raise ValueError(message)


def compare(label, image, reference, tolerance):
    check(image is not None and image.size == reference.size, f"{label} missing or wrong size")
    actual = np.asarray(image.convert("RGBA"), dtype=np.int16)
    expected = np.asarray(reference.convert("RGBA"), dtype=np.int16)
    error = np.abs(actual - expected)
    per_pixel = error.max(axis=2)
    over = np.count_nonzero(per_pixel > tolerance)
    print(f"{label} · {per_pixel.size} pixels · {np.count_nonzero(per_pixel)} differing · "
          f"mean RGBA error {error.mean():.5f}/255 · maximum {error.max()}/255 · "
          f"{over} above {tolerance}/255")
    check(over == 0, f"{label} exceeded the pixel tolerance")


def check_export(folder):
    psd = PSDImage.open(folder / "Moon tide.psd")
    check(psd.size == (1280, 720) and psd.color_mode == ColorMode.RGB and
          psd.depth == 8 and psd.channels == 4, "Expected a 1280 x 720 RGBA8 export")
    # psd-tools iterates from the bottom up. Check both order and nesting.
    groups = {
        None: ["Lagoon", "Moon jelly", "Coral garden"],
        "Lagoon": ["Deep water", "Sunbeams", "Kelp forest", "Plankton",
                   "Distant drifters", "Bioluminescence"],
        "Moon jelly": ["Underside", "Trailing threads", "Silk ribbons", "Bell"],
        "Bell": ["Apricot", "Blue moon", "Pearl highlights"],
    }
    modes = {"Kelp forest": BlendMode.MULTIPLY, "Sunbeams": BlendMode.SCREEN,
             "Bioluminescence": BlendMode.SCREEN}
    opacity = {"Sunbeams": 128, "Kelp forest": 191, "Distant drifters": 179,
               "Bioluminescence": 217, "Trailing threads": 217}

    def verify(parent, name=None):
        check([row.name for row in parent] == groups[name], f"Unexpected layer order in {name or 'root'}")
        for row in parent:
            check(row.is_group() == (row.name in groups), f"Wrong layer type for {row.name}")
            check(row.visible == (row.name != "Blue moon"), f"Wrong visibility for {row.name}")
            check(row.blend_mode == modes.get(row.name, BlendMode.NORMAL), f"Wrong blend for {row.name}")
            check(row.opacity == opacity.get(row.name, 255), f"Wrong opacity for {row.name}")
            if row.is_group():
                verify(row, row.name)

    verify(psd)
    print("Moon tide · 1280 x 720 · 3 groups · 13 pixel layers · hidden Blue moon · "
          "2 Screen · 1 Multiply · 5 reduced opacities")
    with Image.open(folder / "Moon tide.png") as reference:
        check(psd.has_preview(), "No merged preview in Moon tide")
        compare("Export merged", psd.topil(apply_icc=False), reference, 1)
        rendered = psd.composite(force=True, ignore_preview=True, apply_icc=False)
        compare("Export recomposed from layers", rendered, reference, 2)


def check_import(probe, folder, compression):
    # A partial overlap exercises both alpha blending and transparency over
    # empty canvas. A visible rendition of the hidden row turns it all green.
    base = Image.new("RGBA", (8, 6), (20, 60, 100, 255))
    glaze = Image.new("RGBA", (6, 4), (255, 0, 0, 255))
    glaze.putalpha(Image.frombytes("L", glaze.size, bytes([0, 64, 128, 255, 192, 128]) * 4))
    expected = Image.new("RGBA", (13, 9))
    expected.alpha_composite(base, (1, 1))
    expected.alpha_composite(glaze, (5, 4))

    psd = PSDImage.new("RGBA", expected.size, compression=compression)
    psd.create_pixel_layer(base, name="Base", top=1, left=1, compression=compression)
    ink = psd.create_group(name="Ink", blend_mode=BlendMode.NORMAL)
    ink.create_pixel_layer(glaze, name="Glaze", top=4, left=5, compression=compression)
    alternate = Image.new("RGBA", expected.size, (0, 255, 0, 255))
    ink.create_pixel_layer(alternate, name="Alternate", compression=compression).visible = False

    source = folder / f"{compression.name}.psd"
    output = source.with_suffix(".png")
    psd.save(source)
    result = subprocess.run([probe, source, output], env={**os.environ, "QT_QPA_PLATFORM": "offscreen"},
                            capture_output=True, text=True, timeout=30)
    check(result.returncode == 0, f"{compression.name} import failed\n{result.stdout}{result.stderr}")
    check(all(token in result.stdout for token in
              ("4 rows", "Ink /", "  Glaze ", "  Alternate ", "hidden", "Base ")),
          f"Imported structure mismatch\n{result.stdout}")
    with Image.open(output) as image:
        compare(f"Import {compression.name}", image, expected, 1)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("probe", type=Path, help="Path to the built psd_probe executable")
    parser.add_argument("folder", type=Path, help="Folder containing Moon tide.psd and Moon tide.png")
    args = parser.parse_args()
    print(" · ".join(f"{package} {version(package)}" for package in ("psd-tools", "Pillow", "numpy")))
    check_export(args.folder)
    with TemporaryDirectory(prefix="cel-psd-") as work:
        for codec in Compression:
            check_import(args.probe.resolve(), Path(work), codec)
