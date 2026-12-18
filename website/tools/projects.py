r"""Rebuild the static project gallery using the local dist samples and FFmpeg.

On macOS set QTDIR to the Qt prefix and BUILD to the app's CMake build directory.
Before running the builder, compile the helper against the same Qt as the app.

  c++ -std=c++20 -O2 -DQT_NO_DEBUG -Isrc -F"$QTDIR/lib" -I"$QTDIR/include" \
    -I"$QTDIR/include/QtCore" -I"$QTDIR/include/QtGui" -I"$QTDIR/include/QtWidgets" \
    website/tools/projects.cpp "$BUILD/libstudio_core.a" -Wl,-rpath,"$QTDIR/lib" \
    -framework QtCore -framework QtGui -framework QtWidgets -lz -o "$BUILD/render-site"
  python3 website/tools/projects.py --render "$BUILD/render-site"

Use --check instead of --render to validate committed media without compiling Qt.
For a source checkout, run tools/unpack_samples.py first. The published projects
and H.264 picture tracks are sufficient to restore both public sound mixes.
"""
import argparse
import hashlib
import json
import math
import os
import re
import shutil
import struct
import subprocess
import tempfile
import zipfile
from contextlib import contextmanager
from fractions import Fraction
from pathlib import Path

WEB = Path(__file__).resolve().parents[1]
OUT = WEB / 'media/projects'
SOURCE = WEB.parent / 'dist'
LIBRARY = WEB / 'data/projects.js'

# The order keeps related projects with similar artwork apart.
CATALOG = {
    'Stride': ('Rigging', 'Plant Mira’s feet on a mountain bridge with IK targets, then shape the ripple in her scarf with a mesh.'),
    'Afterglow': ('Effects', 'Key the color and glow of a paper lantern as it floats past a riverside town.'),
    'Bloom': ('Motion', 'Morph a waterlily from bud to bloom and bend the bodies of two koi as they swim.'),
    'Golden hour': ('Animation', 'Fly a paper plane over the mountains. Invert the circular mask to turn the sunset inside out.'),
    'Kingfisher': ('Drawing', 'Sample the bird’s plumage and add pastel marks on a practice layer above the moving petals.'),
    'Neon': ('Motion', 'Trace a harbor train route with vector paths and reveal its destination in animated type.'),
    'Airtime': ('Animation', 'Follow three chime phrases inside Pip’s radio show and dip the music under each one.'),
    'Skyward': ('Drawing', 'Follow the curves of a city skyline with fisheye guides and draw around the sun with radial symmetry.'),
    'Stroll': ('Rigging', 'Open June’s nested walk cycle and change the timing of a blink without interrupting her steps.'),
    'Alpine crossing': ('Motion', 'Pan the camera across a wide mountain landscape to follow a train over the viaduct.'),
    'Moon tide': ('Drawing', 'Explore a layered jellyfish illustration. Switch the bell from apricot to blue and inspect its highlights.'),
    'Clockwork': ('Rigging', 'Parent Milo’s helmet and eyes to his body, then loop the wave of his mechanical claw.'),
    'Wing beats': ('Animation', 'Retime a paper plane in the exposure sheet while birds and glints keep their own rhythms.'),
    'Foxglove': ('Drawing', 'Try textured brush marks on a separate practice layer above a sleeping fox in a moonlit forest.'),
    'Firefly': ('Effects', 'Inspect glowing stardust and beating wings. Export the animation from Pluto with a transparent background.'),
    'Tidal lights': ('Motion', 'Adjust a curved swim path and edit one fish symbol to change all five members of the school.'),
    'Duet': ('Animation', 'Use shared eye and beak drawings to give two singing owls different parts in the same song.'),
    'Tidal curves': ('Drawing', 'Use Liquify to push and curl the tips of painted waves, then reconstruct just part of a bend.'),
    'Night drift': ('Motion', 'Ease a hot air balloon across the valley while its basket swings from a separate pivot.'),
    'Paper arc': ('Animation', 'Move points on a timing guide to plan a one-second flight with a hold at the top of the arc.'),
    'Orbit': ('Drawing', 'Trace planetary rings with Shape Assist and compare your ellipses against the answer layer.'),
    'Lanterns': ('Effects', 'Clip a gilded crane to a silk lantern and build up its light with a grade and a soft shadow.'),
    'Ready for takeoff': ('Animation', 'Color Pip under the ink, time an expression to a pair of chimes and play two scenes in sequence.'),
    'Ink and water': ('Drawing', 'Compare wet washes, pulled pigment and dual brush marks on a reusable practice sheet.'),
    'Field notes': ('Animation', 'Use the floating swallow studies and color board to refine the same flight seen in Wing beats.'),
    'Long swim': ('Motion', 'Follow five fish for 360 frames and see how a slower fin cycle repeats inside a faster scene.'),
    'Shaping ink': ('Drawing', 'Compare spray, chisel and mist strokes, then test brush spacing and scatter in the blank layer.'),
    'Between flights': ('Animation', 'Fill the missing pose near the top of a paper plane’s arc with onion skins and Shift & Trace.'),
    'Campus flight': ('Animation', 'Step through the nine drawings of a paper plane lifting over campus and experiment with longer holds.'),
}

# Avoid choosing the intentional empty inbetween, and show different poses for reused scenes.
POSTER_AT = {'Between flights': 0.31, 'Field notes': 0.72, 'Campus flight': 0.62,
             'Ready for takeoff': 0.23, 'Lanterns': 0.26, 'Long swim': 0.73}


def check(condition, message):
    if not condition:
        raise ValueError(message)


def files(folder):
    check(not folder.is_symlink(), folder)
    for file in [folder / 'manifest.json', *sorted((folder / 'objects').iterdir())]:
        if file.name.startswith('.'):
            continue
        check(file.is_file() and not file.is_symlink() and not file.parent.is_symlink(), file)
        if file.parent != folder:
            check(re.fullmatch(r'[a-f0-9]{64}\.(png|jpg|pcm)', file.name), file)
        yield file, file.relative_to(folder.parent).as_posix()


def archive(folder, path, verify):
    entries = dict((arc, file) for file, arc in files(folder))
    if not verify:
        with zipfile.ZipFile(path, 'w') as z:
            for name, file in entries.items():
                info = zipfile.ZipInfo(name)
                info.external_attr = 0o100644 << 16
                z.writestr(info, file.read_bytes(), compress_type=zipfile.ZIP_DEFLATED)
    with zipfile.ZipFile(path) as z:
        check(sorted(z.namelist()) == sorted(entries), path)
        for name, file in entries.items():
            check(z.read(name) == file.read_bytes(), name)


# Each cue has its own melody, expressed as (local frame, MIDI note).
# The clips use the existing start times and lengths. No recording is sampled.
CHIMES = {
    'Airtime': [
        ('Moonbeam · Welcome', [(0,72), (4,76), (10,79), (19,81), (26,79), (31,76)]),
        ('Moonbeam · Call sign', [(0,71), (4,74), (9,79), (17,76), (24,74), (30,72), (36,69)]),
        ('Moonbeam · Wish', [(0,69), (5,72), (10,77), (16,76), (22,79), (28,84)])],
    'Ready for takeoff': [
        ('Ready chime', [(0,72), (2,76)]),
        ('Takeoff chime', [(0,76), (2,79), (4,81), (6,84)])],
}


def chime(count, fps, notes):
    rate = 44100
    samples = [0.] * count
    for index, (at, pitch) in enumerate(notes):
        start = at * rate // fps
        speed = math.tau * 440 * 2**((pitch - 69) / 12)
        for i in range(start, min(count, start + rate)):
            t = (i - start) / rate
            x = speed * t
            # A soft attack, a quick metallic overtone and a warmer, longer tail.
            env = (1 - math.exp(-320*t)) * math.exp(-6*t) * min(1, (count-1-i)/1800)
            note = math.sin(x + .22*math.sin(x*2.01)*math.exp(-15*t)) + .18*math.sin(x*2.003)
            samples[i] += (.32 if index % 2 else .38) * env * note
    return struct.pack('<' + str(count) + 'h', *(round(v*30000) for v in samples))


@contextmanager
def public_sample(project):
    """Stage chime-only copies of the two radio cues without changing dist/."""
    title = project.stem
    if title not in CHIMES:
        yield project
        return
    doc = json.loads((project / 'manifest.json').read_bytes())
    if title == 'Airtime':
        clips = next(s['scene']['audio'] for s in doc['symbols'] if s['id'] == 'pip')
    else:
        clips = doc['scenes'][0]['audio']
    check(len(clips) == len(CHIMES[title]), title)
    replacements = {}
    for clip, (label, score) in zip(clips, CHIMES[title]):
        pcm = chime(clip['count'], doc['fps'], score)
        digest = hashlib.sha256(pcm).hexdigest()
        original = clip['source']
        replacements[original] = (digest, pcm)
        for entry in [clip, *doc.get('audioAssets', [])]:
            if entry['source'] == original:
                entry.update(name=label, source=digest)
    with tempfile.TemporaryDirectory() as temp:
        target = Path(temp) / project.name
        (target / 'objects').mkdir(parents=True)
        for file, _ in files(project):
            if file.suffix == '.json':
                continue
            if file.suffix == '.pcm' and file.stem in replacements:
                digest, pcm = replacements.pop(file.stem)
                (target / 'objects' / (digest + '.pcm')).write_bytes(pcm)
            else:
                shutil.copyfile(file, target / 'objects' / file.name)
        check(not replacements, 'Missing audio object in ' + title)
        check(len(list((target / 'objects').glob('*.pcm'))) == len(clips)+1, title)
        (target / 'manifest.json').write_text(json.dumps(doc, ensure_ascii=False, separators=(',', ':')),
                                              encoding='utf-8')
        yield target


def export(renderer, project, movie, size, fps, source_dir):
    cmd = ['ffmpeg', '-v', 'error', '-nostdin', '-y']
    original = list(source_dir.glob('*.mp4'))
    if not original and (OUT / movie.name).is_file():
        # Unpacking a public checkout restores projects without their original
        # distribution movies. Avoid changing existing MP4 metadata on rebuild.
        if project.stem not in CHIMES:
            shutil.copyfile(OUT / movie.name, movie)
            return
        original = [OUT / movie.name]
    if project.stem in CHIMES:
        check(len(original) == 1, project)
        sound = subprocess.check_output([renderer, project, '--mix'],
                                        env=dict(os.environ, QT_QPA_PLATFORM='offscreen'))
        check(sound, 'No audio in ' + project.stem)
        # Keep the picture track exactly. Take *only* audio mixed by Pluto
        # from the same public project as the downloadable ZIP.
        subprocess.run([*cmd, '-i', original[0], '-f', 's16le', '-ar', '44100', '-ac', '1',
                        '-i', 'pipe:0', '-map', '0:v:0', '-map', '1:a:0', '-map_metadata', '-1',
                        '-c:v', 'copy', '-c:a', 'aac', '-b:a', '160k', '-movflags', '+faststart', movie],
                       input=sound, check=True)
        return
    if original:
        # Keep the original soundtrack, export frame rate and picture quality.
        check(len(original) == 1, project)
        subprocess.run([*cmd, '-i', original[0], '-map', '0:v:0', '-map', '0:a:0?',
                        '-map_metadata', '-1', '-c', 'copy', '-movflags', '+faststart', movie], check=True)
        return
    with subprocess.Popen([renderer, project], stdout=subprocess.PIPE,
                          env=dict(os.environ, QT_QPA_PLATFORM='offscreen')) as render:
        subprocess.run([*cmd, '-f', 'rawvideo', '-pixel_format', 'bgra', '-video_size', size,
                        '-framerate', str(fps), '-i', 'pipe:0', '-c:v', 'libx264', '-preset', 'veryfast',
                        '-crf', '17', '-pix_fmt', 'yuv420p', '-movflags', '+faststart', movie],
                       stdin=render.stdout, check=True)
        check(render.wait() == 0, project)


def inspect(movie, seconds):
    streams = json.loads(subprocess.check_output(
        ['ffprobe', '-v', 'error', '-show_streams', '-of', 'json', movie]))['streams']
    video = next(s for s in streams if s['codec_type'] == 'video')
    audio = [s for s in streams if s['codec_type'] == 'audio']
    check(video['codec_name'] == 'h264' and video['pix_fmt'] == 'yuv420p', movie)
    check(all(s['codec_name'] == 'aac' for s in audio), movie)
    check(abs(float(video['duration']) - seconds) < 0.01, movie)
    data = movie.read_bytes()
    check(0 < data.find(b'moov') < data.find(b'mdat'), movie)
    subprocess.run(['ffmpeg', '-v', 'error', '-xerror', '-nostdin', '-i', movie,
                    '-map', '0', '-f', 'null', '-'], check=True)
    return float(Fraction(video['avg_frame_rate'])), bool(audio)


def build(project, output, renderer):
    title = project.stem
    slug = title.lower().replace(' ', '-')
    check(re.fullmatch('[a-z0-9-]+', slug), title)
    source = json.loads((project / 'manifest.json').read_text())
    scenes = source.get('scenes', [source])
    frames = sum(s['length'] if 'length' in s else s['frames'] for s in scenes)
    fps = source['fps']
    width, height = source.get('cameraRect', (0, 0, source['width'], source['height']))[2:]
    # Skyward has a three-second hold of one drawing. All 72 exported frames are identical.
    animated = frames > 1 and title != 'Skyward'
    duration = frames / fps if animated else 0
    movie = output / (slug + '.mp4')
    jpg = output / (slug + '.jpg')
    bundle = output / (slug + '.zip')
    with public_sample(project) as public:
        archive(public, bundle, renderer is None)
        if renderer and animated:
            export(renderer, public, movie, f'{width}x{height}', fps, project.parent)
    if renderer:
        if animated:
            src = ['-ss', str(duration * POSTER_AT.get(title, 0.5)), '-i', movie]
        elif project.with_suffix('.png').exists():
            src = ['-i', project.with_suffix('.png')]
        else:
            src = None
            shutil.copyfile(OUT / jpg.name, jpg)
        if src:
            subprocess.run(['ffmpeg', '-nostdin', '-v', 'error', '-y', *src, '-frames:v', '1',
                            '-vf', "scale='min(iw,1280)':-2:flags=lanczos",
                            '-q:v', '4', '-pix_fmt', 'yuvj444p', jpg], check=True)
    dimensions = subprocess.check_output(['ffprobe', '-loglevel', 'error', '-show_entries',
                                          'stream=width,height', '-of', 'csv=p=0', jpg]).decode()
    w,h = map(int, dimensions.split(','))
    check(abs(w / h - width / height) < 0.01, jpg)
    video_fps, audio = inspect(movie, duration) if animated else (None, False)
    category, description = CATALOG[title]
    def url(path):
        return (OUT / path.name).relative_to(WEB).as_posix()
    return dict(id=slug, title=title, category=category, description=description,
                poster=url(jpg), video=url(movie) if animated else None, download=url(bundle),
                bytes=bundle.stat().st_size, frames=frames, fps=fps, width=width, height=height,
                scenes=len(scenes), duration=duration, videoFps=video_fps, audio=audio)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    mode = p.add_mutually_exclusive_group(required=True)
    mode.add_argument('--render', type=Path, help='Path to the compiled projects.cpp helper')
    mode.add_argument('--check', action='store_true', help='Compare media and archives to the original projects')
    args = p.parse_args()
    samples = list(SOURCE.glob('P*-sample/*.celproj'))
    by_title = {folder.stem: folder for folder in samples}
    check(len(samples) == len(by_title) and by_title.keys() == CATALOG.keys(),
          f'Update the gallery descriptions for {by_title.keys() ^ CATALOG.keys()}')
    OUT.mkdir(parents=True, exist_ok=True)
    LIBRARY.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=OUT.parent) as work:
        base = OUT if args.check else Path(work)
        records = []
        for title in CATALOG:
            records.append(build(by_title[title], base, args.render))
            print('Verified', title, flush=True)
        js = 'window.PLUTO_PROJECTS = ' + json.dumps(records, indent=2, ensure_ascii=False) + ';\n'
        if args.check:
            check(LIBRARY.read_text() == js, LIBRARY)
        else:
            for item in base.iterdir():
                item.replace(OUT / item.name)
            LIBRARY.write_text(js)
    print(len(records), 'projects,', sum(bool(r['video']) for r in records), 'movies,',
          sum(r['audio'] for r in records), 'with audio')


if __name__ == '__main__':
    main()
