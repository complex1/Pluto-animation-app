<!-- Generated from website/data by node tools/handbook.cjs -->

# Effects

[Artist handbook](../README.md) · [Tool reference](../README.md#tool-reference) · [Pluto University](../README.md#pluto-university) · [Setup](../SETUP.md)

## In this chapter

- [Live effects](#live-effects)
- [Animate an effect](#animate-an-effect)
- [Stroke and drop shadow](#stroke-and-drop-shadow)
- [Blur, sharpness and adjustments](#blur-sharpness-and-adjustments)
- [Chroma key](#chroma-key)
- [Line Boil, pixelate, halftone and turbulence](#line-boil-pixelate-halftone-and-turbulence)
- [Perspective and warp](#perspective-and-warp)
- [Noise, spin and orientation](#noise-spin-and-orientation)
- [Parallax](#parallax)

## Live effects

Build a stack of filters and motion modifiers while working on the main canvas.

Shortcut `Shift + F` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/effects)

![Pluto editor · Live effects](../../website/media/ui/docs/p8.4/grade.webp)

### Add and arrange

Select a timeline layer, symbol or group, or choose a part or group in Artwork. Press Shift+F or click the sparkles beside Layers.

1. Click + to browse the gallery. Search for an effect by name or a term such as “outline” or “green screen”. Click a tile to add it.
2. Select a property. Drag its slider for a live preview or type a value. Release to commit or press Escape during the drag to cancel.
3. Undo and Redo stay inside the open tool. Motion, Paths and Text use the same behavior. Closing the drawer returns to project history with one edit for the changes you kept.
4. Double-click an effect to rename it. Use arrows to move one effect. Select several with Shift or Cmd/Ctrl to copy, paste or remove them together.

### Compare and commit

Motion modifiers run before image filters. Image filters run from top to bottom. A child’s stack is processed before its parent’s.

1. Use Before or drag the Split divider to compare against the layer without its stack. Draft halves the preview dimensions for faster feedback.
2. Effects → Effects preview quality sets Full, Half or Quarter resolution for the canvas preview. Sampling and exports use the original resolution.
3. Bypass effects preview leaves the export unchanged. An individual effect’s eye disables it in both preview and export.
4. In Timeline, Rasterize effects turns static filters into pixels for each drawing. Duplicate the row first if you need its editable artwork.
5. Press Cmd/Ctrl+T to move the filtered pixels. Filters are rendered in layer coordinates, so check the result if the camera or layer is scaled or rotated. For animated filters or live rigs, use Rasterize on the timeline layer to include the animation.
6. Use Effects → Bake frame to pixels for a still copy held across the scene. This uses an extra timeline row and keeps the original available.

### Rasterize one artwork layer

In Layers → Artwork, select one visible, unlocked part. Use Effects → Rasterize effects. Keep a copy for later changes to the source or its filters.

1. Check the part and its siblings. The selected part becomes pixels, while its motion, opacity, masks and sibling sources stay editable.
2. If the effect varies over time, Pluto splits the hold where rendered frames differ. Undo restores the original hold and effect controls.
3. A Puppet Warp rig, a transformed parent, linked audio or a filter that changes under movement can prevent a safe conversion. Check the command hint. Use a timeline copy for the complete animation and protect any sound before baking.

> [!TIP]
> Each stack can hold 16 entries. Bones and Mesh open separate rig controls outside those slots. Reset offers a property reset at the playhead. Resetting the entire effect asks before deleting its animation keys.

**Practice** · [Pull focus across a river](../university/finishing.md#pull-focus-across-a-river)

[Back to chapter contents](#in-this-chapter)

## Animate an effect

Place property keys, change their timing and compare the live result with the original scene.

Shortcut `⌘ / Ctrl + K` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/effect-keys)

![Pluto editor · Animate an effect](../../website/media/ui/docs/p7/timeline.webp)

### Key one value

In Afterglow, open Effects on Faint wishes and select Far focus. Select Radius at frame 1 and set it to 0 px.

1. Use the diamond to add a key if one is missing. With Auto key enabled, move to frame 24 and change Radius to 18 px.
2. Scrub the playhead between keys. Choose the earlier key and change its outgoing easing. Drag the later diamond to frame 32 for a slower focus shift.

### Manage keys

Cmd/Ctrl+K toggles the focused property’s key. Shift+K keys the visible controls for the selected effect. Option/Alt+Left and Right jump between keys.

1. Click a color swatch to edit RGBA. Its diamond keys the color and alpha together. The eyedropper samples the scene before this layer’s stack.
2. Choose Split to compare an intermediate frame. Switch back to Result before editing distortion handles.

> [!TIP]
> An animated parameter can receive a new key when edited at the playhead. Check the current frame before changing a value.

**Practice** · [Pull focus across a river](../university/finishing.md#pull-focus-across-a-river)

[Back to chapter contents](#in-this-chapter)

## Stroke and drop shadow

Frame a silhouette with a contour and create depth with a soft or crisp shadow.

[Read online](https://complex1.github.io/Pluto-animation-app/#/docs/stroke-shadow)

![Pluto editor · Stroke and drop shadow](../../website/media/ui/docs/p7/shadow.webp)

### Style the edge

Add Stroke in Effects. Choose Outer to preserve the interior, Inner to keep the existing footprint, or Center to straddle the edge.

1. Set width, opacity and color. Compare anti-aliasing on and off at 100% zoom.
2. In Afterglow, try the Gilded rim effect on the lantern. Animate the color with the diamond beside its swatch.

### Place the shadow

Add Drop shadow. Adjust the X and Y offsets, then set blur, color and alpha.

1. Use a global offset for a consistent screen direction. Choose local space when the shadow should turn with the layer.
2. With local offsets, enable Scale blur for softness that scales with the artwork. Reorder Stroke and Drop shadow to compare their edges.

> [!TIP]
> A small blur and short offset can separate overlapping shapes. Inspect the outline against both bright and dark parts of the background.

[Back to chapter contents](#in-this-chapter)

## Blur, sharpness and adjustments

Control depth of field, enhance details and grade the color of a layer or group.

[Read online](https://complex1.github.io/Pluto-animation-app/#/docs/focus-color)

![Pluto editor · Blur, sharpness and adjustments](../../website/media/ui/docs/p7/blur.webp)

### Choose a depth plane

Apply Gaussian blur to a distant layer and increase Radius while watching the edge of the subject.

1. Choose Expand for a blur that spreads beyond the original shape or Clip to contain it within the source bounds.
2. Add Sharpness to a detail layer. Adjust Amount and Radius at actual size. Reduce the amount if a bright halo forms.

### Shift the lighting

Add Adjustments. Hue rotates the colors, Saturation changes intensity, Brightness shifts light levels and Contrast widens or compresses their range.

1. In Afterglow, select Firelight. Scrub the shot to see its hue and brightness change.
2. Enable Split, then drag the divider across the light source. Check the middle of each transition as well as its first and last frames.

> [!TIP]
> Try a small change in brightness and saturation before a large hue shift. It can preserve the original palette while suggesting a change of light.

**Practice** · [Pull focus across a river](../university/finishing.md#pull-focus-across-a-river)

[Back to chapter contents](#in-this-chapter)

## Chroma key

Remove a colored backdrop and inspect the remaining silhouette over another layer.

[Read online](https://complex1.github.io/Pluto-animation-app/#/docs/chroma-key)

![Pluto editor · Chroma key](../../website/media/ui/docs/p7/library-fx.webp)

### Sample a background

Select the source layer and add Chroma key. For video intended in the final shot, check that Reference only is off.

1. Choose Pick. Sample a representative patch of the background away from the subject and edges.
2. Use Chromaticity to target a hue across changes in brightness. Use RGB to compare the full color value.

### Refine the boundary

Adjust Threshold until the background drops out. Increase Feather gradually to soften the transition.

1. Place a contrasting test color underneath the layer and scrub several frames. Look for holes in the subject and colored fringes.
2. If the lighting changes, key the sampled color, threshold or feather at the point of change. Hide the test background before transparent export.

> [!TIP]
> The picker samples the composited scene before the selected layer’s stack. Hide any foreground art covering the color you need.

[Back to chapter contents](#in-this-chapter)

## Line Boil, pixelate, halftone and turbulence

Animate the lines of a held drawing, add a heat shimmer or turn tones into graphic blocks and printed dots.

[Read online](https://complex1.github.io/Pluto-animation-app/#/docs/stylize)

![Pluto editor · Line Boil, pixelate, halftone and turbulence](../../website/media/ui/docs/p7/turbulence.webp)

### Make a drawing boil

Select a layer with a held drawing. Press Shift+F, click + and choose Line Boil in Distortion. Press Play. The default loop uses three variations held for two frames each, so it repeats every six frames without keyframes.

1. Set Amount to 1–2 px for a subtle wobble. Smaller Size values give lines a tighter wiggle. Larger values make broader bends.
2. Raise Hold frames to slow the changes. Set Variations to choose how many different shapes appear before the loop repeats. Try another Seed for a different pattern.
3. Apply Line Boil to a group to keep outlines and fills together. For moving outlines over still color, apply it to the ink layer alone.
4. Key Amount down to zero to settle on the original drawing. Use the effect’s eye to switch it off for both playback and export.

### Simplify tone

Add Pixelate and set the block size. Its grid can follow the center of the visible layer bounds or a precise pixel pivot.

1. For a print look, add Halftone. Set Ink to black or Color, then adjust the dot size, rotation and bleed.
2. Use Split to check how much facial detail survives. Compare the result at export size.

### Create a moving edge

Use Turbulent Displace to vary the surface. Size sets the scale of the pattern. Intensity controls the displacement and Seed picks a different starting pattern.

1. Choose Continuous for heat shimmer. Choose Discrete to change the pattern in steps and set Frames per evolution to control the timing.
2. Use zero frames per evolution to stop automatic motion. Set Evolution cycle to zero to remove a repeating pattern.

> [!TIP]
> Try Heat shimmer in Afterglow. Keep displacement small on thin outlines so the motion reads as vibration without breaking the silhouette.

[Back to chapter contents](#in-this-chapter)

## Perspective and warp

Animate a four-corner plane or deform a surface with a 4 × 4 control grid.

[Read online](https://complex1.github.io/Pluto-animation-app/#/docs/warp)

![Pluto editor · Perspective and warp](../../website/media/ui/docs/p7/perspective-fx.webp)

### Fit a plane

Add Perspective to an unlocked layer. Choose Result so the controls appear on the main canvas.

1. Drag a corner to fit one point. Drag an edge to move its two endpoints together. Use exact coordinates when aligning adjacent edges.
2. Key the corner positions, move the playhead and fit them again to animate the surface.

### Bend a region

Choose Warp for a flexible grid with 16 draggable points. The controls begin in output-page coordinates.

1. Move outer points to define the border, then pull interior points to bow the middle. Keep nearby grid lines from crossing.
2. Compare with Before and inspect the motion between poses. Reset a single property to keep other keys. Confirm a full reset only when you want to clear the whole effect’s keys.

> [!TIP]
> Use the Perspective effect when the surface must move over time. For a single permanent change to selected pixels, use Transform → Perspective.

[Back to chapter contents](#in-this-chapter)

## Noise, spin and orientation

Add a controlled shake, rotate continuously or make a drawing face its direction of travel.

[Read online](https://complex1.github.io/Pluto-animation-app/#/docs/motion-effects)

![Pluto editor · Noise, spin and orientation](../../website/media/ui/docs/p7/library-fx.webp)

### Shake or rotate

Add Noise to vary a transform channel or opacity. Choose Add, Replace or Multiply according to how the effect should combine with existing keys.

1. Set a range, seed and hold time. Longer holds keep the same variation visible across several frames.
2. Add Spin for continuous rotation. Set direction and turns per second. Key the rate to accelerate while retaining the angle already traveled.

### Follow a route

Animate position first. Add Orient Along Motion Path to turn the layer with its trajectory.

1. Use the rotation offset to align the character’s forward direction with the path. Let the layer hold its heading at rest if desired.
2. Scrub tight corners and stationary sections. Adjust the path handles or authored rotation where a turn looks abrupt.

> [!TIP]
> Noise changes the selected property. For texture that moves within the painted silhouette, try Turbulent Displace instead.

[Back to chapter contents](#in-this-chapter)

## Parallax

Separate depth planes by changing how strongly each layer follows a camera pan.

[Read online](https://complex1.github.io/Pluto-animation-app/#/docs/parallax)

![Pluto editor · Parallax](../../website/media/ui/docs/p6.2/depth.webp)

### Assign depth

Select a timeline row or switch to Layers → Artwork and select one part of a held drawing. Open Effects and add Parallax. The first application adds a camera if the scene needs one.

1. Animate camera position over several frames. At 0% depth the layer moves normally. At 100% the effect cancels the camera pan.
2. Try intermediate depths on distant scenery while keeping near objects closer to 0%. Put a tree and a mountain on different artwork layers in one drawing and give the mountain a higher depth. Camera scale and roll still apply.

### Anchor the composition

Go to the frame where the layers should line up. Use This effect to set a single origin. Choose All unlocked in the drawer or Camera → Reset parallax origin to check the list and scrub a before-and-after preview, then confirm.

1. Scrub toward both extremes. Press J for the camera view and check for exposed edges.
2. Extend the canvas and add background detail where movement reveals an empty edge.

> [!TIP]
> Compare two broad shapes first. Once their relative speed reads as depth, add smaller details to the corresponding layers.

[Back to chapter contents](#in-this-chapter)
