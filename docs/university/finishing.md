<!-- Generated from website/data by node tools/handbook.cjs -->

# Finishing lessons

[Artist handbook](../README.md) · [Tool reference](../README.md#tool-reference) · [Pluto University](../README.md#pluto-university) · [Setup](../SETUP.md)

## In this chapter

- [Pull focus across a river](#pull-focus-across-a-river) · Intermediate · 9 min
- [Open a flower with vector keys](#open-a-flower-with-vector-keys) · Advanced · 14 min
- [Export a transparent animation](#export-a-transparent-animation) · Beginner · 8 min

Extract your practice ZIP. In Pluto, use **Home → Projects → Import copy…** to select the whole `.celproj` folder. Choose a name and destination for your practice copy.

## Pull focus across a river

Blur the distant lanterns over time, retime the focus change and compare the result against the untouched scene.

**Intermediate** · 9 min · [Follow online](https://complex1.github.io/Pluto-animation-app/#/university/animate-effects)

Practice with [Afterglow](https://complex1.github.io/Pluto-animation-app/#/projects/afterglow) · [Project ZIP](https://complex1.github.io/Pluto-animation-app/media/projects/afterglow.zip) · [Repository copy](../../website/media/projects/afterglow.zip)

![Pluto editor · Pull focus across a river](../../website/media/ui/docs/p7/blur.webp)

### 1. Find the background lights

Open Afterglow and choose Faint wishes in Layers. Press Shift+F to open Effects. Select Far focus, the Gaussian blur already on this layer. Check that the layer name at the top of the drawer still reads Faint wishes.

### 2. Set a sharp start

Go to frame 1, enable Auto key and set Radius to 0 px. The sample already has a key here. Check for a filled diamond beside Radius. Clicking an existing diamond would remove that key.

### 3. Soften the distance

Go to frame 24 and drag Radius to 18 px. Release to set the key. Scrub back toward the first frame. Watch the distant lights soften while the foreground crane stays clear.

### 4. Delay the change

Expand the Far focus property lanes if needed. Drag the Radius diamond at frame 24 to frame 32. Leave the key at frame 48 in place so the lights sharpen again after the blur peaks.

### 5. Compare the two views

Choose Split in the Effects drawer and drag its divider across the lanterns. Switch back to Result and press Space to judge the change at full speed. Press Shift+F to close the drawer.

![Pluto editor · Compare the two views](../../website/media/ui/docs/p7/splitfx.webp)

> [!TIP]
> To create the effect on another layer, open Effects, click + and search for Gaussian blur. Set the first Radius value and insert a diamond before moving to your second frame.

**Tool guides** · [Live effects](../handbook/effects.md#live-effects) · [Animate an effect](../handbook/effects.md#animate-an-effect) · [Blur, sharpness and adjustments](../handbook/effects.md#blur-sharpness-and-adjustments)

[Back to chapter contents](#in-this-chapter)

## Open a flower with vector keys

Move a petal tip and its curve handles independently, then ease into the next pose without redrawing the flower.

**Advanced** · 14 min · [Follow online](https://complex1.github.io/Pluto-animation-app/#/university/morph-paths)

Practice with [Bloom](https://complex1.github.io/Pluto-animation-app/#/projects/bloom) · [Project ZIP](https://complex1.github.io/Pluto-animation-app/media/projects/bloom.zip) · [Repository copy](../../website/media/projects/bloom.zip)

![Pluto editor · Open a flower with vector keys](../../website/media/ui/docs/p7.2/morph.webp)

### 1. Isolate one petal

Play Bloom from frame 1 and pause on frame 72. Select Heart petals and choose Graphics → Morph paths. Pick Path 1 in the list. Locate the square anchor at the upper tip of the petal.

### 2. Change the pose

Drag the tip a short distance outward. The adjacent round handles move with it. A diamond marks the frame with point keys. Scrub backward and forward to see which part of the petal changes.

### 3. Shape the curve

Return to frame 72. Pull one round handle slightly toward the center of the petal. The curve changes while the tip stays put. Toggle the overlapping circles to compare neighboring outlines and look for a kink at the tip.

### 4. Control the opening speed

With the tip selected, use the previous key arrow. Change the outgoing easing to Hold and step toward the new pose. Then try Sine across the same interval. Compare the sudden opening against the gradual change.

### 5. Judge the whole bloom

Play the shot with all petal layers visible. Check that the edited tip clears the next petal as it opens. Open Gradient on Heart petals and inspect how the highlight sits against the new silhouette.

![Pluto editor · Judge the whole bloom](../../website/media/ui/docs/p7.1/gradient.webp)

> [!TIP]
> Fill and gradient edits affect every frame. To experiment on a single static pose, duplicate the layer first and use Freeze at this frame on the copy.

**Tool guides** · [Vector paths and shapes](../handbook/vector-text.md#vector-paths-and-shapes) · [Path morphing](../handbook/vector-text.md#path-morphing) · [Easing and frame steps](../handbook/motion.md#easing-and-frame-steps)

[Back to chapter contents](#in-this-chapter)

## Export a transparent animation

Turn a two-second firefly loop into a transparent movie, an animated GIF or eight numbered stills.

**Beginner** · 8 min · [Follow online](https://complex1.github.io/Pluto-animation-app/#/university/export-animation)

Practice with [Firefly](https://complex1.github.io/Pluto-animation-app/#/projects/firefly) · [Project ZIP](https://complex1.github.io/Pluto-animation-app/media/projects/firefly.zip) · [Repository copy](../../website/media/projects/firefly.zip)

![Pluto editor · Export a transparent animation](../../website/media/ui/docs/p6.9/mov-alpha.webp)

### 1. Inspect the loop

Open Firefly. Choose File → Export animated GIF and keep the range at frames 1–24. Play the preview at 12 fps and pause on a frame where the wings spread. Check the start and end of the loop.

![Pluto editor · Inspect the loop](../../website/media/ui/docs/p6.9/gif.webp)

### 2. Compare transparent edges

Switch the format to Transparent video. Alternate between black and white preview backgrounds and inspect the glow at the tail. Omit the scene color and hide painted background layers if your own scene needs a clear backdrop.

### 3. Choose the delivery format

For compositing, choose ProRes 4444 in MOV to keep the soft edges. To export a transparent WebM, use VP9 with alpha and check the glow in a player that supports it. For a small silent animation, switch to GIF and enable Loop forever. Adjust the alpha cutoff if the glow becomes a hard fringe. Check the preview again.

### 4. Try a frame sequence

For a still-image handoff, switch to Image sequence and choose PNG. Keep the full scene as the source and set Step to 3. The 24-frame range now yields eight files, starting at frames 1, 4 and 7. Set the initial number and digit count.

![Pluto editor · Try a frame sequence](../../website/media/ui/docs/p6.9/image-sequence.webp)

### 5. Write and verify

Switch back to the format you need. Pick a fresh file or folder name, click Export and wait for completion. Open the output to check its duration and edges. For a PNG sequence, count the files and verify the first and last frame.

> [!TIP]
> An animated GIF has one transparent palette entry. A transparent MOV or WebM can keep intermediate opacity in the wings and tail. The preview backdrop helps inspect those edges and stays out of the file.

**Tool guides** · [Export an animation](../handbook/media-export.md#export-an-animation) · [Transparent video](../handbook/media-export.md#transparent-video) · [Animated GIF](../handbook/media-export.md#animated-gif) · [PNGs and image sequences](../handbook/media-export.md#pngs-and-image-sequences)

[Back to chapter contents](#in-this-chapter)
