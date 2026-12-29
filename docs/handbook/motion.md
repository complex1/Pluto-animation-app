<!-- Generated from website/data by node tools/handbook.cjs -->

# Motion

[Artist handbook](../README.md) · [Tool reference](../README.md#tool-reference) · [Pluto University](../README.md#pluto-university) · [Setup](../SETUP.md)

## In this chapter

- [Motion and keyframes](#motion-and-keyframes)
- [Select and retime keys](#select-and-retime-keys)
- [Easing and frame steps](#easing-and-frame-steps)
- [Bézier motion paths](#bézier-motion-paths)
- [Property loops](#property-loops)
- [Parenting and transform layers](#parenting-and-transform-layers)
- [Camera animation](#camera-animation)
- [Reusable symbols](#reusable-symbols)
- [Pose picker and markers](#pose-picker-and-markers)
- [Group playback](#group-playback)

## Motion and keyframes

Animate position, rotation, scale, pivot and opacity while preserving the underlying drawing.

Shortcut `K` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/keyframes)

![Pluto editor · Motion and keyframes](../../website/media/ui/docs/p8.4/drawer-motion.webp)

### Build a first move

Select a drawing that holds across at least 13 frames. Press K for Motion mode. Turn on Auto key and Anchor first for this exercise. Traditional projects start with Auto key off.

1. Go to frame 13 and drag inside the box. Pluto anchors the initial position on the layer’s first frame and records the new position at the playhead.
2. Pull a white corner for uniform scale, a side handle for one axis or the top handle to rotate. Move the pivot to choose the center of rotation.
3. Press Space to review. Press K again and extend the drawing if it vanishes before the end of the move.

### Control which values change

Click the diamond beside one property or press Cmd/Ctrl+K to toggle that key at the playhead. Shift+K records a complete pose.

1. With Auto key off, unkeyed properties stay static. Once opacity has a key, changing it writes at the playhead in both Layers and Motion. Other properties can adjust a lone key. The label under the values identifies which frame changes. Click it to edit an existing key on its own frame.
2. Press Option/Alt+Left or Right to jump between keys. Double-click a property lane to insert a key.

### Reuse a Bézier curve

Select a segment between two keys. Choose Custom to edit the curve in the drawer. Drag a handle to change the timing. Overshoot lets the curve travel beyond the endpoints.

1. Copy the curve, choose a different keyed property and open its Custom graph. Paste to apply the same timing. Motion, Effects, Bones, IK, Mesh, Morph and Puppet pins share this clipboard.
2. For exact timing enter X1, Y1, X2 and Y2 under the graph. X controls time and Y controls progress. The handles update on the main screen. Use Undo to restore the prior segment.

> [!TIP]
> With a timeline group selected in Motion mode, double-click visible artwork on the canvas to select its child. Double-click again to descend through a nested group. Motion mode clears the current pixel selection. To move one part within a hold, select it in Layers → Artwork and press K.

**Practice** · [Give a balloon a gentle dip](../university/animation.md#give-a-balloon-a-gentle-dip) · [Send a ripple down a scarf](../university/rigging.md#send-a-ripple-down-a-scarf)

[Back to chapter contents](#in-this-chapter)

## Select and retime keys

Move a pose, stretch an interval or copy selected values to another point in time.

Shortcut `K` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/key-editing)

![Pluto editor · Select and retime keys](../../website/media/ui/docs/p7.4/key-tracks.webp)

### Select the right diamonds

Open Motion and expand the relevant row. A property lane holds one animated value. A summary diamond represents the layer’s keys at that frame.

1. Drag a property diamond to retime one change. Drag a summary diamond to move all its keyed properties at that time.
2. Shift-drag a box around a group of keys. Cmd/Ctrl-click adds or removes individual diamonds.

### Compose a new timing pass

Use the Keys menu to reverse or stretch a selection. An edit that would collide with another key is refused.

1. Copy with Cmd/Ctrl+C. Move the playhead and paste with Cmd/Ctrl+V. Pasting replaces keys already at matching times.
2. Use Backspace to remove selected keys. Check both ends of the move. A property with its final key removed becomes static.

### Edit one property alongside the timeline

Select the layer or artwork part and choose Motion → Property keyframes, or use the corresponding button above the timeline. The strip follows your current selection.

1. Use the menu to select a property such as Opacity, an effect, a Puppet pin, a bone, an IK target, a mesh vertex or a path point. The list depends on the selected content. Create the initial target in its tool if needed.
2. Click the strip to seek. Use the arrows to visit the previous or next key. Drag a diamond to an empty frame inside the exposure. Use the diamond button to add or remove a key.
3. On a keyed frame choose Copy key, move to a destination and choose Paste key. Use the full timeline lanes for linked values that must move together.
4. Choose the outgoing easing on the earlier key and use the curve icon to tune it. Available actions depend on the property. Symbol action cues and audio gain use their own timing rules.

> [!TIP]
> Changing the length of a drawing and retiming motion keys are separate edits. Enable Move keys with drawings when both should travel together.

[Back to chapter contents](#in-this-chapter)

## Easing and frame steps

Control acceleration, overshoot and how often a motion value updates between keys.

Shortcut `Shift + E` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/easing)

![Pluto editor · Easing and frame steps](../../website/media/ui/docs/p3.3/curve.webp)

### Choose a transition

Select a property with two different keys. The easing at a key describes its movement toward the next one.

1. Try Sine for a gentle start and finish, Hold for an abrupt switch or Bounce for a settling movement.
2. Set Step to 2 to hold intermediate values for two frames. The final key still lands on its exact frame.

### Tune a preset

Choose an easing preset on the earlier key in Motion, an animation inspector or the Property keyframes strip. Use the curve button where available. The parameters follow the preset.

1. Set Strength from 0% for linear travel to 100% for the full preset. Hold, Linear and Custom use their own timing.
2. Try Back for overshoot, Bounce for rebounds or Elastic for a spring. Adjust the amount from 0% to 300%. For Elastic, Period sets the length of each oscillation as a fraction of the interval. A smaller number gives more oscillations.
3. Click Reset to restore the preset settings. The keys, frame step and custom Bézier handles stay in place. A curved position path shares the adjustment across X and Y.

### Draw the timing curve

In Motion press Shift+E for the inline curve controls. Time runs from left to right and progress increases upward.

1. Drag the curve handles or enter the X1, Y1, X2 and Y2 values. Make the start flatter to give the object more time to accelerate. Scrub the timeline to check the result.
2. Enable Overshoot to pass the endpoint where the property permits it. Copy curve and Paste curve reuse the timing across intervals of different lengths.

> [!TIP]
> A Bézier motion path controls the route across the canvas. Use the easing curve to change the speed along that route.

**Practice** · [Give a balloon a gentle dip](../university/animation.md#give-a-balloon-a-gentle-dip) · [Open a flower with vector keys](../university/finishing.md#open-a-flower-with-vector-keys)

[Back to chapter contents](#in-this-chapter)

## Bézier motion paths

Arc a layer, group, symbol or camera between two keyed positions.

Shortcut `K` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/motion-paths)

![Pluto editor · Bézier motion paths](../../website/media/ui/docs/p3.1/timeline.webp)

### Curve a route

In Motion mode, key one position and move to a different position on a later frame. Set the playhead between those keys.

1. Click Bézier path and check the interval shown in the control. Pluto pairs the X and Y keys at both ends.
2. Drag the spatial handles to shape the departure and arrival. For an exact arc, click the sliders beside Bézier path and enter Out X and Out Y at the departure and In X and In Y at the arrival. These offsets are in pixels. Check the gold dots along the route for the pivot’s path, including inherited movement.

### Refine the motion

Change easing for acceleration or Step to hold sampled values. The route keeps its shape.

1. Drag a position diamond to retime both coordinates together. Copying or stretching the interval carries its handles.
2. Click Bézier again to remove the curve and allow X and Y to travel with separate timing. Undo restores the curve.

> [!TIP]
> In Long swim, compare the body’s motion path with the repeating fin action. A longer swim can keep the same short fin cycle.

**Practice** · [Turn one fish into a school](../university/symbols.md#turn-one-fish-into-a-school)

[Back to chapter contents](#in-this-chapter)

## Property loops

Repeat a keyed value such as a pendulum rotation while the rest of the layer travels forward.

Shortcut `Shift + L` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/property-loops)

![Pluto editor · Property loops](../../website/media/ui/docs/p3.3/loop.webp)

### Choose the interval

Select a motion property with at least two keys and press Shift+L or choose Motion → Property loop. In the drawer, set End to the final key frame and Keys to the number of earlier keys to include. Check the range and choose Apply.

1. Try keys at frames 1, 4, 6 and 20. At frame 6, include one previous key. Frames 4, 5 and 6 repeat in order until the authored key at 20.
2. Check the seam. The loop includes both endpoints, so matching endpoints can create an extra beat.

### Coordinate several properties

Check additional motion properties in the drawer to align them to the same range. Pluto samples missing boundary values and inserts keys there.

1. Add a later key to interrupt the loop on that property. Other properties keep repeating until their own next keys.
2. Click the trash icon for Remove loop to keep the existing keys and stop the repetition.

> [!TIP]
> L sets a temporary playback range. Shift+L changes animated values in your project and the resulting export.

[Back to chapter contents](#in-this-chapter)

## Parenting and transform layers

Move a set of layers together while keeping their paint order and individual animation.

Shortcut `Shift + T` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/parenting)

![Pluto editor · Parenting and transform layers](../../website/media/ui/docs/p8.2/parents.webp)

### Add a shared control

Select the scene layers that should move together. Press Shift+T, name the transform and check its children. A transform layer holds spatial controls and uses one timeline row.

1. Press K and move or rotate the new parent. Select a child and key its own motion relative to the parent.
2. For an existing parent, select the child and press Cmd/Ctrl+Shift+H. Choose a drawing, group, symbol or transform.

### Preserve a pose

Keep current pose adds a fixed offset so the child stays put on the current frame. The rest of the shot follows the new parent.

1. Inspect the first and last poses after relinking. Turn off Keep current pose when you want the child’s local values applied directly.
2. Choose Stage to detach or Follow enclosing group to restore group motion. Detach children before deleting a parent.

> [!TIP]
> Parent links transfer spatial movement. Layer order, opacity, visibility and masks still come from the layer stack. A parent cannot follow its own child.

**Practice** · [Give a balloon a gentle dip](../university/animation.md#give-a-balloon-a-gentle-dip)

[Back to chapter contents](#in-this-chapter)

## Camera animation

Pan across a drawing, zoom into a detail and check the final shot boundaries.

Shortcut `Shift + C` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/camera)

![Pluto editor · Camera animation](../../website/media/ui/docs/p3.1/camera.webp)

### Frame the shot

Press Shift+C to add or select the camera. Use Camera → Camera guide to dim the area outside the shot.

1. At the start of the scene, place the camera over the opening shot and key its position. Move forward and drag the frame across the artwork.
2. Pull a corner to zoom uniformly. The scale describes the area being captured. At 50% on both axes the image appears twice as large.
3. Use the pivot and rotation controls for a roll. Equal X and Y scales preserve the proportions.

### Check the output

Click the preview icon beside Camera in Motion to keep a live thumbnail visible while framing. The number on the guide shows magnification. Press J for a read-only camera preview. Play with Space and watch the edges for empty canvas. Press J again to return to drawing.

1. Hide the camera guide with its eye if the overlay distracts you. Playback and export still follow the camera.
2. Camera → Remove camera restores the original framing. On an expanded canvas that shot remains inside the larger drawing.

> [!TIP]
> Extend the canvas before animating a long pan. In Alpine crossing, switch between the wide background and the moving crop with J.

**Practice** · [Pan across a wide landscape](../university/animation.md#pan-across-a-wide-landscape)

[Back to chapter contents](#in-this-chapter)

## Reusable symbols

Turn a drawing or group into a shared source and place several independently moving copies.

Shortcut `Shift + B` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/symbols)

![Pluto editor · Reusable symbols](../../website/media/ui/docs/p3.4/nested.webp)

### Create and place

Select a drawing layer, group or adjacent unlocked layers and press Shift+B. Choose Current exposure only to extract a single drawing for its original hold. Other drawings stay on the original row. Alternatively choose Symbols → New symbol for a blank source with its own canvas, timing and rate.

1. Open Symbols → Symbol library with Cmd/Ctrl+L to add another placement. Each instance can have its own position, blending and clipping. Choose Pass through to blend the source layers with the artwork below. A spatial filter or painted source background can isolate the result.
2. Press U on an instance or right-click its row in Pluto Live and choose Edit symbol. Press Cmd/Ctrl+Return to apply and move up one level. Linked placements update together.
3. Use the breadcrumbs to return through a nested symbol. Saving inside a source applies open source changes to the project.

### Set playback per instance

Press Shift+U to change the source, starting time, initial pose and playback mode.

1. Choose Once, Loop, Ping-pong, Hold last frame or Freeze pose. Use the source speed or advance a source frame for every scene frame.
2. Choose Symbols → Make independent before creating a unique variation. Nested references inside the new copy remain linked.

> [!TIP]
> A symbol cannot contain itself, even through another symbol. The library automatically hides choices that would create this loop.

**Practice** · [Turn one fish into a school](../university/symbols.md#turn-one-fish-into-a-school) · [Time a blink inside a walk cycle](../university/symbols.md#time-a-blink-inside-a-walk-cycle) · [Duck music beneath chimes](../university/audio.md#duck-music-beneath-chimes)

[Back to chapter contents](#in-this-chapter)

## Pose picker and markers

Build a set of mouth shapes, blinks or gestures and cue them by hand on a symbol instance.

Shortcut `P` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/poses)

![Pluto editor · Pose picker and markers](../../website/media/ui/docs/p3.2/CelStudio_P3.2.webp)

### Name the poses

Press U to enter a symbol source. Draw one mouth shape per frame or make a short sequence for a blink.

1. Press Shift+P and give the marker a unique name. Set the first and last frame to the same value for a still pose.
2. For a blink, mark the full range. Select Repeat until the next pose for a cycle. Press Cmd/Ctrl+Return to apply and return.

### Time the performance

Select an instance, press P and scrub to a cue. Click a thumbnail or press 1–9 while its numbered card is visible.

1. A diamond holds one frame. A solid underline marks a one-shot range. A dashed underline marks a repeating range. Drag a diamond to retime the action.
2. Use K to see Time alongside transform keys. Click Remove pose to clear a cue. A later pose can interrupt an earlier action.

> [!TIP]
> Placed cues keep the source frame numbers they were given. Reapply a marker after changing its range if an existing cue should follow the new timing.

**Practice** · [Time a blink inside a walk cycle](../university/symbols.md#time-a-blink-inside-a-walk-cycle)

[Back to chapter contents](#in-this-chapter)

## Group playback

Repeat a drawing sequence while moving its parent group through the scene.

Shortcut `⌥ / Alt + L` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/group-playback)

![Pluto editor · Group playback](../../website/media/ui/docs/p3.4/group.webp)

### Repeat a sequence

Select a group header and press Option/Alt+L. Choose the first and last source frames.

1. Set Once, Repeat or Ping-pong. Ping-pong reverses direction without showing either endpoint twice.
2. Clear Automatic end to set a custom Play through frame. Key the group itself to keep its movement independent of the repeating content.

### Loop part of a track

In drawing mode, select complete exposures on adjacent sibling rows. Choose Timeline → Loop selected drawings.

1. Include the complete mask chain in a group first if any row is clipped. Earlier and later exposures remain on their original tracks.
2. Use Edit frame to jump from a repeated preview to the underlying drawing before painting. Remove playback restores ordinary timing and keeps the original keys.

> [!TIP]
> For a walk, repeat the legs inside the group and animate the group’s position. The stride can stay consistent over a long travel distance.

**Practice** · [Time a blink inside a walk cycle](../university/symbols.md#time-a-blink-inside-a-walk-cycle)

[Back to chapter contents](#in-this-chapter)
