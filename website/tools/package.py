"""Package the static site, with index.html at the root, and verify all bytes."""
from pathlib import Path
from zipfile import ZipFile, ZIP_STORED, ZIP_DEFLATED
from tempfile import TemporaryDirectory

site = Path(__file__).resolve().parents[1]
dist = site.parent / 'dist'
dist.mkdir(exist_ok=True)
name = 'Pluto-Website-1.31.0.zip'
files = [site / 'index.html']
for folder in ['css', 'data', 'downloads', 'js', 'licenses', 'media']:
    files.extend(sorted(f for f in (site / folder).rglob('*') if f.is_file()
                        and not any(part.startswith('.') for part in f.relative_to(site).parts)))

with TemporaryDirectory(dir=dist) as tmp:
    archive = Path(tmp) / name
    with ZipFile(archive, 'w') as z:
        for f in files:
            compress = f.suffix in {'.css', '.js', '.html', '.txt'}
            z.write(f, f.relative_to(site).as_posix(), ZIP_DEFLATED if compress else ZIP_STORED)
    with ZipFile(archive) as z:
        for f in files:
            rel = f.relative_to(site).as_posix()
            if z.read(rel) != f.read_bytes():
                raise ValueError(f'File mismatch {rel}')
    archive.replace(dist / name)
print(f'{name} contains {len(files)} verified files, {(dist/name).stat().st_size:,} bytes')
