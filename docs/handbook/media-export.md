<!-- Generated from website/data by node tools/handbook.cjs -->

# Media & export

[Artist handbook](../README.md) · [Tool reference](../README.md#tool-reference) · [Pluto University](../README.md#pluto-university) · [Setup](../SETUP.md)

## In this chapter

- [Project assets](#project-assets)
- [Import and mix audio](#import-and-mix-audio)
- [Record a voice take](#record-a-voice-take)
- [Video import and tracing](#video-import-and-tracing)
- [Layered PSD exchange](#layered-psd-exchange)
- [Export an animation](#export-an-animation)
- [Animated GIF](#animated-gif)
- [Transparent video](#transparent-video)
- [PNGs and image sequences](#pngs-and-image-sequences)

## Project assets

Organize reusable images, animation, movies and sound in one project library.

Shortcut `⌘ / Ctrl + Shift + A` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/assets)

![Pluto editor · Project assets](../../website/media/ui/docs/p3.5/assets.webp)

### Collect media

Open Symbols → Project assets from a scene. Preview imported GIF and animated WebP as reusable symbols. Decoder support varies by platform. Most image types are available on recent macOS releases.

1. Create a folder for a character, scene or type of media. Choose New subfolder from the folder menu to nest another folder inside it. Click Import files or drop images, movies and sound onto the folder.
2. Switch between list and grid. Sort by name, type or usage. A parent folder includes its descendants.

### Transfer a selection

Select several items, then choose Exchange → Export selection. Save to a new .celproj folder. Nested symbol dependencies travel with the selection.

1. Open the receiving project and choose the destination asset folder.
2. Choose Exchange → Import library from project and select the saved .celproj folder. This creates independent sources and leaves the current scene open. Undo removes the imported assets.

### Place another instance

Move to the desired frame. Choose an item, check its preview and click Place at frame.

1. Choose Place and continue to place more assets. Check the usage list before choosing Edit source to change shared artwork. A still image is an editable one-frame symbol. Placing a sound reuses the full recording even if another clip was trimmed.
2. Select a placement and press Shift+U for its instance settings. Check its timing before placing the next asset.

> [!TIP]
> Store one master cycle and place multiple instances. Each placement can have its own timing without a duplicate copy of the media.

[Back to chapter contents](#in-this-chapter)

## Import and mix audio

Place a track at a cue, scrub the waveform, trim a clip and automate the level.

Shortcut `⌘ + ⌥ + I / Ctrl + Alt + I` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/audio)

![Pluto editor · Import and mix audio](../../website/media/ui/docs/p3.5/sound.webp)

### Place and sync

Move the playhead to the desired start and choose Sound → Import sound. Supported sources include WAV, MP3, AIFF, M4A, AAC, FLAC, OGG and Opus. Install FFmpeg and ffprobe to retain stereo during import. Pluto mixes at 44.1 kHz and folds surround tracks into stereo.

1. Each scene clip has its own waveform showing peaks from both channels. Choose Show gain and fades, drag vertically to key gain and use the lower grips for fades. Turn it off to move or trim the clip. Drag the middle to move the clip by frames. Drag either edge to trim or restore source audio. A drag is one undo step.
2. Scroll over the lanes or click their arrows for more clips. Symbol audio has a combined preview. Edit its clips inside the source.
3. Press Space to listen. Enable Sound → Scrub audio and Shift-drag across the waveform to find a consonant or beat.
4. Double-click the waveform or choose Sound → Edit sound for precise timing in seconds, fades and volume keys. Stereo channels stay together through edits and reverse playback.

### Cut a take on the timeline

Click the waveform at the first frame of a new phrase. Press S or click the scissors next to the clip name. The second phrase gets its own lane. Both parts retain the original source and volume keys.

1. Right-click for split and trim commands. Trim end to playhead includes the current frame. Backspace removes the selected audio clip. Undo restores it.
2. If a recording runs past the scene, drag its last visible grip inward to trim it. Only the portion inside the scene plays.
3. Choose Restore source length to reveal available samples on either side. Check for overlap with other parts of the same take before playback.

### Draw a volume change

Select a clip and click the level graph or enter the time in seconds from the clip start. Set a level in dB and click Set key.

1. Drag a dot vertically. Pair a quieter key with a later return to the original level to lower music under dialogue.
2. Use Fade in or Fade out at clip edges. These replace keys in the chosen duration. Preview clip and click Apply to commit.

> [!TIP]
> If an entire symbol is silent, check its visibility, Sound → Mute layer audio and its instance settings. Place continuous dialogue on a parent timeline so mouth-pose changes do not interrupt it.

**Practice** · [Sync a sound to a frame](../university/audio.md#sync-a-sound-to-a-frame) · [Duck music beneath chimes](../university/audio.md#duck-music-beneath-chimes)

[Back to chapter contents](#in-this-chapter)

## Record a voice take

Capture dialogue, review the recording and place it on a scene or symbol timeline.

[Read online](https://complex1.github.io/Pluto-animation-app/#/docs/recording)

> Recording in Pluto is available on macOS. On Windows and Linux, record separately and choose **Sound → Import sound**. See [media setup](../SETUP.md#media-support).

![Pluto editor · Record a voice take](../../website/media/ui/docs/p3.5/record.webp)

### Prepare a take

Position the playhead at the intended start. Choose Sound → Record voice, select an input and name the take. Rehearse first or set a count-in. Use Review with picture to check the take before placing it.

1. Click Record. Allow microphone access if prompted. Speak a short test phrase while checking the peak meter.
2. Click Stop and review with Play. Choose Discard to try the line again.

### Place the best version

Add take places the recording at the original playhead. A long take can extend the scene. Undo removes the placement and its extension together.

1. Drag a waveform edge to trim silence. Click a pause and press S to split the take. Drag the second phrase into time with the picture.
2. Double-click a waveform for volume keys and fades. Apply the edit and play with the animation.
3. If you are animating speech, scrub the waveform for cue frames and place your mouth shapes with the Pose picker.

> [!TIP]
> Record up to 10 minutes of mono audio per take. Record long dialogue in separate phrases so you can replace one line without repeating the whole performance.

**Practice** · [Sync a sound to a frame](../university/audio.md#sync-a-sound-to-a-frame)

[Back to chapter contents](#in-this-chapter)

## Video import and tracing

Bring in a movie as a drawing reference, a visible animated layer or a source of sound.

[Read online](https://complex1.github.io/Pluto-animation-app/#/docs/video)

![Pluto editor · Video import and tracing](../../website/media/ui/docs/p3.5/video.webp)

### Choose what to import

Drop a local MP4, MOV, M4V or WebM on the canvas or choose File → Import video. Set the source range, picture size and frame rate. Check the stored size, linked sound and export status before importing.

1. Choose Video and linked audio to keep them together, or Audio only to extract sound. Pluto reads the first picture and audio streams. Stereo tracks keep both channels. Select the extracted sound in Assets to check its channel count.
2. Leave Place at frame unchecked to keep the clip in Assets for later. For a long tracing reference, choose a 640 × 360 or 426 × 240 proxy. The smaller frames become the stored source. Reimport the original for full-resolution output.

### Trim a placed movie

On the drawing timeline, drag the band to move the movie or drag its ends to change the visible range. Linked sound follows the picture. Moving a clip past the scene end extends the scene.

1. Click a frame inside the band and press S to split the placement into two rows. Both placements reference the same video source.
2. Right-click for exact frame and duration controls. Once playback ends at the source limit. Use the Time lane to edit a placement driven by cues.
3. If a mask or clipping chain prevents a split, release the link before splitting. Check the resulting composition after reconnecting it.

### Trace or include

A default movie placement plays once at 45% opacity with Reference only enabled. It stays out of the final render.

1. Add a drawing row above the clip. Step through the action, creating a new drawing at each change of pose.
2. To include the movie and its sound, clear Reference only in Sound or Instance settings. Check opacity in Layers and preview the shot.

> [!TIP]
> Import up to 10 minutes at 1–36 fps. A project holds up to 1 GiB of compressed video and 256 MiB of sound. Keep source alpha uses PNG frames in place of JPEG, which can fill the budget sooner. Save the entire .celproj folder before moving the original movie.

[Back to chapter contents](#in-this-chapter)

## Layered PSD exchange

Bring a layered painting into a scene or send one frame to another editor with its layer structure.

[Read online](https://complex1.github.io/Pluto-animation-app/#/docs/psd)

![Pluto editor · Layered PSD exchange](../../website/media/ui/docs/p6.8/psd-import.webp)

### Import a painting

Move the playhead to the first frame for the painting. Drop an 8-bit RGB PSD onto the canvas or choose File → Import PSD. The preview defaults to the current scene. Check the name, insertion frame and per-layer conversion notes.

1. In Editable layers, check individual layers or whole folders. Choose None to start with an empty selection or All to restore the full list. The preview updates as you choose.
2. Leave Convert supported text, shapes, masks and objects off for saved pixels. Enable it to preview editable conversions. Check the report and compare the preview with the original, especially where type, masks or filters overlap.
3. Check the compatibility report. Hidden layers stay hidden. Keep a clipped layer’s base checked if you want to retain clipping.
4. Center and crop keeps the original pixel size. Fit inside scales the painting proportionally. Choose Add to scene to insert timeline layers from the playhead through the last frame. A group holds multiple rows. Undo removes the import in one step.
5. Choose Merged image for a single flattened layer. Choose New project at original size only when you want a separate project.

### Exchange animation

Choose File → Export animated PSD. Choose Frame animation or Video timeline to render each exposure as a timed raster layer. Select Layered PSD sequence to save a ZIP containing a separate layered PSD per frame.

1. Set the first and last frame. A single animated PSD supports up to 256 layers and 64 megapixels of combined layer data. Split longer shots into ranges.
2. In Import PSD, select editable layers to read frame visibility, offsets and supported timeline keys. Merged image imports a single still. Unmodified Pluto frame layers return as drawings on one timeline row.
3. Check timing against the original at the destination frame rate. Frame delays use hundredths of a second. Complex transforms, layer effects and smart objects can render differently.

### Deliver a layered frame

Choose the frame and open File → Export layered PSD. Review the preview and compatibility report before saving.

1. Check which artwork will become pixels. Text, vectors, rig poses, symbols and spatial effects render at the chosen time. A filtered folder can be flattened.
2. Use Copy report to keep the compatibility notes, then Save PSD. Keep the .celproj for editing motion, live effects and sound.

### Choose what stays editable

Use Editable layers with conversion enabled. Pluto can recover compound paths, pixel or vector mask artwork and linear, radial, reflected and angle gradients from supported layers.

1. Check single-line text with mixed styles. Fonts, spacing and the Arch, Arc, Wave, Flag and Bulge warp approximations can look different. Import the saved pixels when appearance matters more than editing.
2. Compatible embedded PSD, PNG and JPEG smart objects become reusable symbols. External links are never followed. Supported Gaussian Blur, Mosaic and Unsharp Mask filters can become Pluto effects when an unfiltered source is present.
3. Unsupported placement, filters, type and PSB content may use the layer’s saved pixels. Review every conversion before committing the import.

### Restore an editable Pluto animation

In File → Export animated PSD choose Frame animation + editable Pluto project or Video timeline + editable Pluto project. The PSD holds a rendered animation along with a separate copy of the project.

1. Before sharing, check what the whole project contains. An editable export embeds all scenes, hidden layers, audio, references and frames outside the requested range. Use a rendered format or the layered ZIP to omit this source copy.
2. Open File → Import PSD and choose Embedded snapshot. This opens the embedded project as a new unsaved project. Save it to a new folder.
3. Later Photoshop changes affect the PSD layers independently. To bring those changes into a scene, choose Editable layers instead. Keep your .celproj in case an external editor removes the embedded data.

> [!TIP]
> Choose the merged import for a closer visual match if a Photoshop adjustment, live mask or layer style changes the editable result.

[Back to chapter contents](#in-this-chapter)

## Export an animation

Choose an output format, check the camera crop and render a movie with sound.

Shortcut `⌘ + ⌥ + M / Ctrl + Alt + M` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/export)

![Pluto editor · Export an animation](../../website/media/ui/docs/p6.10/camera-view.webp)

### Check the shot

Press J to inspect camera framing. Set scene duration to include the intended final pose. Preview loops and editor-only guides stay out of exported frames.

1. Choose a delivery preset, then check range, sound, alpha and dimensions. For a shareable movie with sound, choose File → Export MP4. For partial transparency, use transparent MOV, WebM or a PNG sequence. GIF is a silent loop.
2. Choose the current scene or all scenes as needed. Confirm the range, dimensions and output rate. A different export rate changes frame sampling.

### Write an MP4

Select whether to include audio. H.264 MP4 composites transparent areas over white. Enable a solid scene color for a different backdrop.

1. Choose a new filename in a writable folder. Start the export. Pluto renders a snapshot so you can continue editing.
2. Open the finished movie. Check the first and last frames, a scene transition and a spoken cue against the original timing.

> [!TIP]
> MP4 needs FFmpeg with H.264 and AAC support. If the encoder is unavailable, export a PNG sequence to preserve the rendered frames.

**Practice** · [Export a transparent animation](../university/finishing.md#export-a-transparent-animation)

[Back to chapter contents](#in-this-chapter)

## Animated GIF

Create a looping preview with control over palette size, edge transparency and dithering.

[Read online](https://complex1.github.io/Pluto-animation-app/#/docs/gif)

![Pluto editor · Animated GIF](../../website/media/ui/docs/p6.9/gif.webp)

### Tune the palette

Choose File → Export animated GIF. Select the range and output size. Scrub the preview to a frame with gradients and thin detail. Use Compare to see nearby source and GIF frames, and Timing to find the largest timing difference.

1. Set 4–256 colors and compare the preview. Higher Quality spends more time refining the palette.
2. Enable Dither to soften banding in gradients. Disable it for clean pixel art. Choose Loop forever for a repeating clip.

### Inspect transparent edges

GIF pixels are either transparent or opaque. At cutoff 128, alpha levels below 128 disappear and the remaining pixels become opaque.

1. For soft glows, try a matte that matches the destination background or use transparent MOV or WebM.
2. Check the effective rate and duration. GIF delays are measured in 10 ms units. Choose a fresh filename and export.

> [!TIP]
> Use Firefly to test the tail glow around the silhouette. GIF has no sound, and playback timing can vary between viewers.

**Practice** · [Export a transparent animation](../university/finishing.md#export-a-transparent-animation)

[Back to chapter contents](#in-this-chapter)

## Transparent video

Render translucent artwork and optional sound to ProRes 4444 or HEVC in MOV, or VP9 in WebM.

[Read online](https://complex1.github.io/Pluto-animation-app/#/docs/transparent-video)

![Pluto editor · Transparent video](../../website/media/ui/docs/p6.9/mov-alpha.webp)

### Prepare transparency

Choose File → Export transparent video. If the sampled preview is fully opaque, check the list of visible backgrounds. The preview preserves layer visibility. For a WebM file on Mac, Windows or Linux, select VP9 with alpha. For a MOV file, use ProRes 4444 or HEVC with alpha. HEVC requires compatible Apple VideoToolbox support. Leave Omit scene background enabled to remove the solid scene color from this export.

1. Hide any painted background layers you want to exclude. Choose the range and size. Keep the aspect ratio locked.
2. Switch between checkerboard, black and white backdrops to inspect glows and soft edges. These backdrops affect only the preview.

### Export the shot

Choose the output frame rate and whether to include audio. MOV uses AAC. WebM uses Opus. The preview is silent.

1. Export to a new .mov or .webm file. Check the result over a contrasting background in a compositor that reads alpha. Some players show transparent areas in black.
2. WebM requires FFmpeg with libvpx-vp9 and, for sound, libopus. If these are missing, try ProRes 4444 or a PNG sequence.

> [!TIP]
> A painted sky still fills the frame even when you omit the scene color. Toggle its layer eye before starting the export.

**Practice** · [Export a transparent animation](../university/finishing.md#export-a-transparent-animation)

[Back to chapter contents](#in-this-chapter)

## PNGs and image sequences

Import numbered frames, export a single still or render individual drawings and full frames.

Shortcut `⌘ + ⌥ + E / Ctrl + Alt + E` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/image-sequences)

![Pluto editor · PNGs and image sequences](../../website/media/ui/docs/p6.9/image-sequence.webp)

### Bring in frames

Place the playhead at the start of the sequence and choose File → Import image sequence. Check the numerical order in the preview before confirming.

1. Each selected image occupies one frame on a new top row starting at the playhead. The scene extends if needed.
2. For a single finished still, select the desired frame and choose File → Export current PNG.

### Render a sequence

Choose File → Export image sequence. Inspect the example filenames and source frames before saving. Timeline frames includes holds and blank frames in the final composite. Individual drawings samples each visible exposure once and names files by layer.

1. Use PNG, TIFF or TGA for alpha. JPEG and BMP use an opaque matte. Nearest pixel keeps hard edges when resizing. Nearest + sharp vectors keeps vector paths at output resolution. GIF, transparent video and sequence exports also support 2× antialiasing for outputs up to 2048 pixels per side.
2. Choose Step, first number and digit count. Source frame preserves frame numbers. In Firefly, exporting 24 frames with Step 3 creates eight images at frames 1, 4, 7, 10, 13, 16, 19 and 22.
3. Choose a new destination folder. Check file order and transparency in the receiving program.

> [!TIP]
> Use Timeline frames for a final shot with masks, blend interactions, live text, symbols or movies. Individual drawings isolates each drawing row.

**Practice** · [Export a transparent animation](../university/finishing.md#export-a-transparent-animation)

[Back to chapter contents](#in-this-chapter)
