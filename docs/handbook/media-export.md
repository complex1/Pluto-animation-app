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

Open Symbols → Project assets from a scene. The browser can preview each source before you place it.

1. Create a folder for a character, scene or type of media. Click Import files or drop images, movies and sound onto the folder.
2. Search or filter the collection. Rename, move or duplicate items to keep the working library easy to scan.

### Place another instance

Move to the desired frame. Choose an item, check its preview and click Place at frame.

1. Use Edit source to change shared artwork. A still image is an editable one-frame symbol. Placing a sound reuses the full recording even if another clip was trimmed.
2. Select a placement and press Shift+U for its instance settings. Check its timing before placing the next asset.

> [!TIP]
> Store one master cycle and place multiple instances. Each placement can have its own timing without a duplicate copy of the media.

[Back to chapter contents](#in-this-chapter)

## Import and mix audio

Place a track at a cue, scrub the waveform, trim a clip and automate the level.

Shortcut `⌘ + ⌥ + I / Ctrl + Alt + I` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/audio)

![Pluto editor · Import and mix audio](../../website/media/ui/docs/p3.5/sound.webp)

### Place and sync

Move the playhead to the desired start and choose Sound → Import sound. Supported sources include WAV, MP3, AIFF, M4A, AAC, FLAC, OGG and Opus.

1. Press Space to listen. Enable Sound → Scrub audio and drag across the waveform to find a consonant or beat.
2. Click a clip label or choose Sound → Edit sound. Adjust start, trim or split the clip, then preview it.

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

Position the playhead at the intended start. Choose Sound → Record voice, select an input and name the take.

1. Click Record. Allow microphone access if prompted. Speak a short test phrase while checking the peak meter.
2. Click Stop and review with Play. Choose Discard to try the line again.

### Place the best version

Add take places the recording at the original playhead. A long take can extend the scene. Undo removes the placement and its extension together.

1. Open Sound → Edit sound to trim extra silence or fade a breath. Apply the edit and play with the animation.
2. If you are animating speech, scrub the waveform for cue frames and place your mouth shapes with the Pose picker.

> [!TIP]
> A take can run up to 120 seconds. Record long dialogue in separate phrases so you can replace one line without repeating the whole performance.

**Practice** · [Sync a sound to a frame](../university/audio.md#sync-a-sound-to-a-frame)

[Back to chapter contents](#in-this-chapter)

## Video import and tracing

Bring in a movie as a drawing reference, a visible animated layer or a source of sound.

[Read online](https://complex1.github.io/Pluto-animation-app/#/docs/video)

![Pluto editor · Video import and tracing](../../website/media/ui/docs/p3.5/video.webp)

### Choose what to import

Drop a local MP4, MOV or M4V on the canvas or choose File → Import video. Set the source range, picture size and frame rate.

1. Choose Video and linked audio to keep them together, or Audio only to extract sound. Pluto reads the first picture and audio streams.
2. Leave Place at frame unchecked to keep the clip in Assets for later. Shorten the range or reduce resolution if the import is too large.

### Trace or include

A default movie placement plays once at 45% opacity with Reference only enabled. It stays out of the final render.

1. Add a drawing row above the clip. Step through the action, creating a new drawing at each change of pose.
2. To include the movie and its sound, clear Reference only in Sound or Instance settings. Check opacity in Layers and preview the shot.

> [!TIP]
> Imports can span 120 seconds at 1–36 fps. Pluto embeds opaque JPEG frames and mono audio. Save the complete .celproj folder before moving the original movie.

[Back to chapter contents](#in-this-chapter)

## Layered PSD exchange

Bring a layered painting into a scene or send one frame to another editor with its layer structure.

[Read online](https://complex1.github.io/Pluto-animation-app/#/docs/psd)

![Pluto editor · Layered PSD exchange](../../website/media/ui/docs/p6.8/psd-import.webp)

### Import a painting

Drop an 8-bit RGB PSD onto the canvas or choose File → Import PSD. Compare Editable layers with Merged image in the preview.

1. Use New project at original size or Current scene. Center and crop preserves pixel size. Fit inside scales the entire painting proportionally.
2. Review the result. In a current scene, multiple layers become a group and hold from the playhead through the last frame. Check masks and blend modes.

### Deliver a layered frame

Choose the frame and open File → Export layered PSD. Review the preview and compatibility report before saving.

1. Check which artwork will become pixels. Text, vectors, rig poses, symbols and spatial effects render at the chosen time. A filtered folder can be flattened.
2. Use Copy report to keep the compatibility notes, then Save PSD. Keep the .celproj for editing motion, live effects and sound.

> [!TIP]
> Choose the merged import for a closer visual match if a Photoshop adjustment, live mask or layer style changes the editable result.

[Back to chapter contents](#in-this-chapter)

## Export an animation

Choose an output format, check the camera crop and render a movie with sound.

Shortcut `⌘ + ⌥ + M / Ctrl + Alt + M` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/export)

![Pluto editor · Export an animation](../../website/media/ui/docs/p6.10/camera-view.webp)

### Check the shot

Press J to inspect camera framing. Set scene duration to include the intended final pose. Preview loops and editor-only guides stay out of exported frames.

1. For a shareable movie with sound, choose File → Export MP4. For partial transparency, use transparent MOV or a PNG sequence. GIF is a silent loop.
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

Choose File → Export animated GIF. Select the range and output size. Scrub the preview to a frame with gradients and thin detail.

1. Set 4–256 colors and compare the preview. Higher Quality spends more time refining the palette.
2. Enable Dither to soften banding in gradients. Disable it for clean pixel art. Choose Loop forever for a repeating clip.

### Inspect transparent edges

GIF pixels are either transparent or opaque. At cutoff 128, alpha levels below 128 disappear and the remaining pixels become opaque.

1. For soft glows, try a matte that matches the destination background or use transparent MOV.
2. Check the effective rate and duration. GIF delays are measured in 10 ms units. Choose a fresh filename and export.

> [!TIP]
> Use Firefly to test the tail glow around the silhouette. GIF has no sound, and playback timing can vary between viewers.

**Practice** · [Export a transparent animation](../university/finishing.md#export-a-transparent-animation)

[Back to chapter contents](#in-this-chapter)

## Transparent video

Export a ProRes 4444 MOV with soft edges, translucent effects and optional sound.

[Read online](https://complex1.github.io/Pluto-animation-app/#/docs/transparent-video)

![Pluto editor · Transparent video](../../website/media/ui/docs/p6.9/mov-alpha.webp)

### Prepare transparency

Choose File → Export transparent MOV. Leave Omit scene background enabled to remove the solid scene color from this export.

1. Hide any painted background layers you want to exclude. Choose the range and size. Keep the aspect ratio locked.
2. Switch between checkerboard, black and white backdrops to inspect glows and soft edges. These backdrops affect only the preview.

### Export the shot

Choose the output frame rate and whether to include AAC audio. The preview is silent.

1. Export to a new .mov file. Check the result over a contrasting background in a compositor that reads alpha.
2. If your FFmpeg installation lacks a compatible ProRes 4444 encoder, choose an image sequence with PNG to retain partial transparency.

> [!TIP]
> A painted sky still fills the frame even when you omit the scene color. Toggle its layer eye before starting the export.

**Practice** · [Export a transparent animation](../university/finishing.md#export-a-transparent-animation)

[Back to chapter contents](#in-this-chapter)

## PNGs and image sequences

Import numbered frames, export a single still or render individual drawings and full frames.

Shortcut `⌘ + ⌥ + E / Ctrl + Alt + E` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/image-sequences)

![Pluto editor · PNGs and image sequences](../../website/media/ui/docs/p6.9/image-sequence.webp)

### Bring in frames

Place the playhead at the start of the sequence and choose File → Import PNG sequence. Check the numerical order in the preview before confirming.

1. Each PNG occupies one frame on a new top row starting at the playhead. The scene extends if needed.
2. For a single finished still, select the desired frame and choose File → Export current PNG.

### Render a sequence

Choose File → Export image sequence. Timeline frames includes holds and blank frames in the final composite. Individual drawings samples each visible exposure once and names files by layer.

1. Use PNG, TIFF or TGA for alpha. JPEG and BMP use an opaque matte. Nearest pixel keeps hard edges when resizing.
2. Choose Step, first number and digit count. Source frame preserves frame numbers. In Firefly, exporting 24 frames with Step 3 creates eight images at frames 1, 4, 7, 10, 13, 16, 19 and 22.
3. Choose a new destination folder. Check file order and transparency in the receiving program.

> [!TIP]
> Use Timeline frames for a final shot with masks, blend interactions, live text, symbols or movies. Individual drawings isolates each drawing row.

**Practice** · [Export a transparent animation](../university/finishing.md#export-a-transparent-animation)

[Back to chapter contents](#in-this-chapter)
