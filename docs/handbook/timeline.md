<!-- Generated from website/data by node tools/handbook.cjs -->

# Timeline

[Artist handbook](../README.md) · [Tool reference](../README.md#tool-reference) · [Pluto University](../README.md#pluto-university) · [Setup](../SETUP.md)

## In this chapter

- [Timeline and holds](#timeline-and-holds)
- [Scenes and frame rate](#scenes-and-frame-rate)
- [Playback and preview loops](#playback-and-preview-loops)
- [Retime several drawings](#retime-several-drawings)
- [Exposure sheet](#exposure-sheet)
- [Timing and spacing](#timing-and-spacing)
- [Onion skin](#onion-skin)
- [Shift & Trace](#shift--trace)
- [Inbetween Assist](#inbetween-assist)

## Timeline and holds

Create drawings, split a hold and change when a pose appears.

Shortcut `T` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/timeline)

![Pluto editor · Timeline and holds](../../website/media/ui/docs/p8.1/tracks.webp)

### Read the timeline

Time runs from left to right. A block is a drawing exposed for one or more frames. A gap is empty time.

1. Click a frame on a drawing row. Press A to begin a blank drawing, D to duplicate or Shift+D to extend a drawing.
2. Press S inside a hold to split it into independent drawings with matching artwork. Change the second pose and play with Space.
3. Use Left and Right to step through frames. Hold Shift with the arrows to jump between drawings.
4. Wide drawing blocks show thumbnails. Zoom the timeline in to reveal short drawings or toggle Drawing thumbnails in the timeline menu to see labels alone.

### Edit the exposure

Drag either end of a drawing to change its duration. Drag its center to move it into an empty span.

1. Right-click the block for drawing commands. Right-click the track name for layer actions. Press Escape to cancel an active drag.
2. Use Shift+Backspace to clear artwork while keeping the exposure. With no selected pixels, Backspace removes the drawing.

### Cut text, video or sound

Work in the drawing timeline. Drag the middle of a title, movie or waveform to move it. Drag an end to trim or extend it within the available material.

1. Click inside the clip where the second part should begin. Press S or use the scissors. Each part gets its own row.
2. Right-click a clip for Split at playhead or a cut at the clicked frame. Trim start to playhead and Trim end to playhead both keep the current frame.
3. Right-click a text or video band to enter a duration or start frame. For precise audio times, double-click the waveform.

> [!TIP]
> For animation on twos at 24 fps, give each drawing a two-frame hold. Twelve drawings then fill one second.

**Practice** · [Animate your first glint](../university/animation.md#animate-your-first-glint) · [Chart a flight in one second](../university/animation.md#chart-a-flight-in-one-second)

[Back to chapter contents](#in-this-chapter)

## Scenes and frame rate

Assemble a sequence of shots and control how long each shot plays.

Shortcut `⌘ / Ctrl + Shift + L` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/scenes)

![Pluto editor · Scenes and frame rate](../../website/media/ui/docs/p7.4/duration.webp)

### Manage scenes

Use the top scene selector to switch shots. Scene commands let you create, duplicate, rename, reorder and delete scenes.

1. Click the duration near playback or choose Scene → Scene duration. Enter frames or seconds and press Return.
2. Extend with blank time or continue the last holds. Shortening playback leaves later drawings and keys editable in the dimmed area.

### Change FPS and keep sound in sync

Click the fps value beside the frame counter or choose Scene → Project frame rate. Enter a rate from 1 to 36 fps. The change applies to all scenes. When editing a symbol source, the control changes that symbol’s own rate.

1. Leave Keep duration checked to retime drawings, keyframes and cues. A 48-frame shot at 24 fps becomes 24 frames at 12 fps. Both last two seconds. Audio clips keep their original sample positions.
2. Check the new frame count and seconds in the timeline. Each scene rounds to the nearest whole frame. If fewer frames would remove drawings or keys, review the count and cancel to choose a higher rate.
3. Turn Keep duration off to leave frame numbers unchanged. The animation will play faster or slower and can drift away from sound.
4. Press Return or click the checkmark to apply. Escape cancels the edit. Undo restores the previous rate and timing together.

### Move in a long scene

Press Cmd/Ctrl+G to jump to an exact frame. Extend and go adds time when the destination lies beyond the grid.

1. Use Home and End for the scene boundaries. In Pluto Live, the outer buttons beside Play jump to the first and last frames without changing the loop. The inner arrows step one frame at a time. Shift-scroll pans the timeline. Cmd/Ctrl-scroll zooms around the pointer.
2. Press Shift+End to add one second and continue trailing holds. Check the new final pose and sound cues.

> [!TIP]
> The 36 fps ceiling governs speed. A scene can contain up to 100,000 frames. For example, 360 frames at 36 fps lasts ten seconds.

[Back to chapter contents](#in-this-chapter)

## Playback and preview loops

Review a short passage repeatedly while preserving the full export range.

Shortcut `Space` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/playback)

![Pluto editor · Playback and preview loops](../../website/media/ui/docs/p7.4/timing-loop.webp)

### Isolate the action

Press Space to play or pause the active scene. Press L to choose the first and last frame. Once stops on the last frame. Loop repeats forward. Boomerang plays forward and backward, including sound, without repeating either endpoint.

1. Shift-drag across the frame numbers to define a loop. Drag either end handle to adjust the range.
2. Play through the loop and compare the last pose with the first. Use the buttons beside the loop values to take the current playhead as a boundary.

### Mark a beat or dialogue cue

Press Shift+P to add a frame marker. Name it, choose a color and enter a comment. Inside a symbol source, these cards define reusable poses.

1. Set the first and last frame to the same number for a single cue. For a range, check Loop to repeat it.
2. Double-click the marker strip to open the cards. Click a card to jump to a cue or set the preview range, then press Space. Hover over a marker to read its comment. Use Edit or Delete to revise the selected marker.

### Return to the scene

Double-click the ruler for full-scene playback. A preview loop only affects playback.

1. Choose Scene → Scene duration to move the actual playback and export endpoint. Use an export range to render only part of a shot.
2. For a heavy shot, try a second pass in the same playback session. Pluto reuses completed frames until you stop.

> [!TIP]
> Press J for the camera crop before watching a pan. Checking the crop makes it easier to catch characters leaving the frame too early.

[Back to chapter contents](#in-this-chapter)

## Retime several drawings

Move, reverse or stretch a passage and decide whether its animation keys follow.

[Read online](https://complex1.github.io/Pluto-animation-app/#/docs/retiming)

![Pluto editor · Retime several drawings](../../website/media/ui/docs/p7.4/tracks.webp)

### Select a passage

Shift-drag across exposures or drag from a gap. Shift-click extends from the playhead. Cmd/Ctrl-click adds or removes one drawing.

1. Drag a selected center to move the whole block. Pull an outer edge to resize its span. Use Timeline → Edit drawings for exact moves, reversal or retiming.
2. Turn on Magnet to shift connected neighbors into available gaps. Watch the proposed change and shifted neighbors. A red destination indicates a refused move.
3. Increase scene duration if there is too little room. Locked layers and conflicting exposures can prevent an entire batch edit.

### Bring keys along

Move keys with drawings starts off. Enable it under Timeline → Edit drawings to keep property keys attached to their exposures.

1. Copy, move or reverse a passage. The keys retain offsets from drawing starts. Retime selection scales these offsets with the new length.
2. Check the result in Motion mode. Keys in gaps, keys on other layers and the audio track keep their original timing.

> [!TIP]
> A trim that would lose a key is blocked. Move the key inside the proposed exposure or turn off Move keys with drawings to preserve scene timing.

**Practice** · [Retime a shot in the X-sheet](../university/animation.md#retime-a-shot-in-the-x-sheet)

[Back to chapter contents](#in-this-chapter)

## Exposure sheet

Edit holds vertically and match drawings to a timing path while watching the canvas.

Shortcut `Shift + X` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/exposure-sheet)

![Pluto editor · Exposure sheet](../../website/media/ui/docs/p7.7/sheet-range.webp)

### Read the sheet

Open Timeline → Exposure sheet. Frames run down each drawing layer’s column. Filled dots show painted drawings, hollow dots show blanks, lines indicate holds and dashes mark gaps.

1. Click a cell to select its drawing, then use the brush on the main canvas. Use Up and Down for frames or Left and Right to switch layers.
2. Double-click a gap to insert a blank drawing. Double-click inside a hold to split the drawing.
3. Drag the bottom bar of a hold to preview its new endpoint. Release to commit or press Escape to cancel.

### Set a rhythm

Shift-click a range in one column. Choose a hold of 1–4 frames or enter an exact count. Ripple shifts later drawings on that layer. Check the highlighted cells and frame shift before releasing. Match previews the range before you apply it. Disable it to keep their starts fixed.

1. In Wing beats, select the Plane column and press Cmd/Ctrl+A with the sheet focused.
2. Select Timing path 1 and click Match. The first drawing must begin on a mark. Each drawing then holds to the next mark or the end of the path.

> [!TIP]
> Option/Alt-click a frame number to pin it as an onion reference while editing another drawing.

**Practice** · [Retime a shot in the X-sheet](../university/animation.md#retime-a-shot-in-the-x-sheet)

[Back to chapter contents](#in-this-chapter)

## Timing and spacing

Plan the path, positions and holds of a hand-drawn movement on a separate overlay.

Shortcut `⌘ + ⌥ + T / Ctrl + Alt + T` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/timing-spacing)

![Pluto editor · Timing and spacing](../../website/media/ui/docs/p7.5/spacing.webp)

### Draw a path

Choose Timeline → Timing and spacing. Each scene has one timing layer that can hold several paths. Its marks stay visible over your artwork during drawing and playback.

1. Choose Draw on the canvas. Set the range or click 1 s for one second at the project rate. Set Step to 2 for drawings on twos.
2. Drag a freehand path. For a straight path, turn on Line or hold Shift while dragging. Release to switch to Edit.
3. Choose Draw again to add another path. Use the path list to return to an earlier one.

### Position and group points

In Edit, tap a clear spot on the line to add a point at the playhead. Drag the line between points to move the whole path.

1. Drag a point along the line. Hold Option/Alt to move it freely. A manual adjustment switches the distribution to Manual.
2. Drag a box from empty canvas to select several points. Shift-click to add or remove individual points. Drag a selected point to move the selection together.
3. Enter a frame in the F field on the canvas or click the diamond to assign every selected point to the playhead frame. For example, select two hand positions and assign both to frame 8.

### Adjust spacing and holds

Linear spreads points evenly. Ease In puts more points near the start, Ease Out near the finish and Ease In Out at both ends. Choose Custom and drag the curve handles in the drawer to preview the distribution.

1. Look under More for hidden actions on a narrow canvas. Review how many marks a Step change replaces before accepting. Changing the curve keeps frame assignments and holds. It brings the points back onto the path. Choose Manual to place points yourself. Changing Step or resetting the distribution replaces the points.
2. Mark a pose as Key, Breakdown or Between. Increasing Hold shifts later points on that path.
3. Create timed drawings adds a blank exposure for each distinct frame and its hold. Points sharing a frame use one drawing.

### Draw over the plan

The timing layer stays out of exports.

1. Click the checkmark or press B to draw on existing artwork.
2. Click the pinned timing row to return. Adjust opacity, lock the overlay or hide it with the eye.

> [!TIP]
> Later edits to the path leave existing drawings in place. Use Match in the exposure sheet to align them to your revised timing.

**Practice** · [Chart a flight in one second](../university/animation.md#chart-a-flight-in-one-second)

[Back to chapter contents](#in-this-chapter)

## Onion skin

Compare earlier and later poses using independent colors, opacity and frame counts.

Shortcut `O / Shift + O` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/onion-skin)

![Pluto editor · Onion skin](../../website/media/ui/docs/p7.6/onions.webp)

### Choose references

O toggles the overlay. Shift+O opens the settings drawer. Choose Active drawing layer or a specific visible pixel layer to keep a separate reference while drawing.

1. Choose Distinct drawings to skip repeated holds or Adjacent frames to count every frame, including gaps.
2. Choose up to eight references on each side. Adjust each side’s color and opacity. Use the stack control to fade distant poses.
3. Click the diamond beside the layer selector to pin the nearest painted poses on either side of a blank.
4. Use the layers icon beside the source selector to include additional visible drawing layers. The primary layer drives the timeline ticks, registration and pins.
5. Drag or resize a selection or an entire drawing with Transform. The neighboring poses stay in their original positions during the preview and until you apply or cancel.
6. Behind places references beneath the artwork. Wrap follows the current playback range across its boundaries. Link α matches the opacity of both directions.

### Pin a specific pose

Right-click the ruler for pin controls or hold Option/Alt and click a frame on the ruler. Repeat to unpin it. Use the same modifier on the playhead to clear both pins.

1. With the drawer open and canvas focused, hold 1, 2 or 3 to see the previous, current or next frame in isolation.
2. Release to return to your working view. Press O to inspect the new drawing without overlays.

> [!TIP]
> If the reference changes as you switch layers, choose a specific layer in the drawer. This is useful for inking over a locked rough pass.

**Practice** · [Draw the missing inbetween](../university/animation.md#draw-the-missing-inbetween)

[Back to chapter contents](#in-this-chapter)

## Shift & Trace

Align neighboring drawings by moving, rotating and scaling their temporary references.

Shortcut `Shift + O` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/shift-trace)

![Pluto editor · Shift & Trace](../../website/media/ui/docs/p7.6/trace.webp)

### Align a reference

Open Onion settings, select Shift & Trace and choose Previous or Next.

1. Drag on the canvas to move the chosen reference. Drag the crosshair onto a landmark such as a shoulder to set the pivot.
2. Pull the round handle to rotate and resize. Hold Shift for 15° increments or enter the angle and scale in the drawer.

### Draw and compare

The original poses keep their placement. Only the displayed reference moves.

1. Select Draw to ink the current drawing. Hold 1 or 3 with canvas focus to inspect the unshifted neighbors.
2. Use Escape to cancel a drag. The reset beside the pose controls restores only the chosen reference.

> [!TIP]
> Align the rib cage first when checking an arm swing. The remaining difference in the elbows and wrists becomes easier to read.

**Practice** · [Draw the missing inbetween](../university/animation.md#draw-the-missing-inbetween)

[Back to chapter contents](#in-this-chapter)

## Inbetween Assist

Position two reference drawings between key poses and sketch the missing inbetween by hand.

Shortcut `Shift + O` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/inbetween-assist)

![Pluto editor · Inbetween Assist](../../website/media/ui/docs/p7.6/assist-pins.webp)

### Match landmarks

In Between flights, select Ink at frame 11. Open Onion settings, choose Plane poses and Option/Alt-click frames 5 and 18 on the ruler.

1. Choose Assist → 1 point and tap the same landmark on both poses. The landmarks meet at the playhead’s fraction of the interval.
2. For rotation and scale, choose 2 points. Mark A and B on the first drawing and then the same A and B on the second. Try the nose and wingtip.

### Refine the arc

Use Free arc and drag the middle handle to bend the motion. Change Mix to favor one pose, or select a saved Timing path for position.

1. Use Back beside the pose to correct a misplaced point before aligning. Choose Edit pins to refine the original landmarks. Click Draw to keep the alignment while drawing on the blank cel.
2. Sketch the new pose, hide the references with O and play through the movement.

> [!TIP]
> Assist positions the reference overlays. You supply the new linework, so you can preserve a deliberate smear or change in silhouette.

**Practice** · [Draw the missing inbetween](../university/animation.md#draw-the-missing-inbetween)

[Back to chapter contents](#in-this-chapter)
