# Pluto website

Open [index.html](index.html) directly or serve this directory with a static HTTP server. The site uses HTML, CSS and plain JavaScript. Fonts, icons, video, artwork and downloads are bundled locally. No account, build step or third-party runtime service is required.

[Desktop](../docs/website/desktop.jpg) · [Phone](../docs/website/mobile.jpg) · [Feature tour](../docs/website/features.jpg) · [Tool guide](../docs/website/guide.jpg) · [Lesson](../docs/website/lesson.jpg) · [Gallery](../docs/website/projects.jpg)

## Explore

- The homepage previews five scenes using the original movies inside an interactive editor illustration. The timeline steps through the project frames. Its two tracks illustrate the layer layout. Tool icons link to guides. The actual editor appears in the feature tour and articles.
- The 24-second showreel follows Stride, Bloom, Alpine crossing, Kingfisher and Afterglow. Each scene links to its editable source project.
- Search with **Cmd/Ctrl+K**. Try **virtual folders**, **inverse kinematics**, **audio** or **symbols**. The arrow keys and Return open results. The [project guide](https://complex1.github.io/Pluto-animation-app/#/docs/projects) explains how to import a practice copy or transfer a library to another drive.
- Documentation includes 82 guides. The [Shapes guide](https://complex1.github.io/Pluto-animation-app/#/docs/shapes) includes an extra [Sunset practice ZIP](downloads/Sunset.zip). Pluto University offers 22 lessons with 115 steps and practice downloads. Completion is saved in the current browser. Some older screenshots show Pluto's previous name, Cel Studio.
- All 29 projects are available as individual ZIPs. The gallery contains 22 films and seven still studies. These are rendered previews. To edit a project, unzip its download and open the entire .celproj folder in Pluto. Frame rates in the preview details refer to encoded video. The editable timeline can have a different rate.

## Hosting

[Open Pluto on GitHub Pages](https://complex1.github.io/Pluto-animation-app/). The `gh-pages` branch contains only the static site. GitHub Pages serves the root of that branch. To update the site after testing and pushing `main`, run `python3 tools/publish_pages.py` from the repository root. The helper creates a regular commit on top of the current Pages branch and never switches your checkout.

To host elsewhere, run `python3 website/tools/package.py` and unpack the resulting ZIP from `dist/` into the site root or a subdirectory. Keep index.html and its sibling folders together. Hash links such as `#/docs/bones`, `#/university/add-audio` and `#/projects/stride` work without server rewrites. Serve MP4 files with byte ranges for seeking.

The [Pluto 1.38.1 Mac ZIP](downloads/Pluto-1.38.1-mac-arm64.zip) is a **locally signed preview** for Apple silicon and macOS 26 or later. It is not notarized. The [Qt notice](licenses/qt/README.txt) is also in the download. For a new build, update the ZIP, its SHA-256 checksum and the version, architecture and size references in the website and packaging script.

## Maintaining content

- Edit data/docs.js, data/lessons.js and data/projects.js. Each ID is a permanent URL segment. Keep lesson project names equal to their gallery titles. Regenerate the GitHub handbook with `node tools/handbook.cjs`.
- The optional tools run from the repository root. The gallery builder instructions are at the top of tools/projects.py. The script tools/reel.py uses Python and FFmpeg to rebuild the original music and video montage. Keep the scene times in js/core.js aligned with any edits.
- Use Node.js with Sharp for tools/prepare-screens.cjs. The optimized WebP files are included. The current Projects and Transform views come from [the 1.38.1 screenshots](../docs/releases/1.38.1). To replace one from a higher-resolution source, provide the corresponding source capture. The legacy PNG paths in the catalog act as keys for the WebP files. Set PLUTO_SCREENS to a directory of version-matched editor captures and PLUTO_CAPTURE to a development Pluto executable with the Qt offscreen plugin for the newer views.
- Bundled fonts are Inter and Plus Jakarta Sans. The SVG icons use Lucide. Their licenses are included in licenses/.

## Verification

The optional test tools use Node.js, Sharp, Playwright Core with Chrome, Python 3, FFmpeg and ffprobe. No dependencies are required to view the site.

```sh
python3 tools/unpack_samples.py
node tools/handbook.cjs --check
node website/tools/check-content.cjs
node website/tools/check-site.cjs
python3 website/tools/package.py
```

The browser test accepts a URL as an optional argument to test a static host. It covers media controls, search, navigation, saved progress, galleries, downloads, reduced motion, touch emulation and seven layouts at 13 viewport widths. Browser tests use Chrome on macOS, including emulated phones. Physical mobile devices and Safari still need verification.
