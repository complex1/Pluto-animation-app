<!-- Generated from website/data by node tools/handbook.cjs -->

# Drawing

[Artist handbook](../README.md) · [Tool reference](../README.md#tool-reference) · [Pluto University](../README.md#pluto-university) · [Setup](../SETUP.md)

## In this chapter

- [Brush and stroke previews](#brush-and-stroke-previews)
- [Brush Studio](#brush-studio)
- [Brush library and packs](#brush-library-and-packs)
- [Pen pressure and stroke replay](#pen-pressure-and-stroke-replay)
- [Brush dynamics](#brush-dynamics)
- [Wet Mix and Dual Brush](#wet-mix-and-dual-brush)
- [Eraser](#eraser)
- [Fill](#fill)
- [Shapes](#shapes)
- [Shape Assist](#shape-assist)
- [Lasso and shape selections](#lasso-and-shape-selections)
- [Magic wand](#magic-wand)
- [Puppet Warp](#puppet-warp)
- [Liquify](#liquify)

## Brush and stroke previews

Choose a brush by its stroke, then set the width, strength and smoothing for your line.

Shortcut `B` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/brush)

![Pluto editor · Brush and stroke previews](../../website/media/ui/docs/p8.4/brush-picker.webp)

### Pick a preset

The brush selector above Layers shows your current tip and a simulated preview. The width in its menu is the saved size for each preset.

1. Select an unlocked drawing on a pixel layer. Click the brush name, sample or arrow to open the list.
2. Choose All, Recent or Favorites. Type a brush or folder name. Click a preview or move with the arrow keys and press Return. Escape keeps your previous brush.
3. The output button beside the brush name shows the target. Use it to override the next stroke. Press B to return to the brush after using another tool. Use [ and ] to change size.

### Tune the stroke

Drag Strength to control ink coverage. Raise Smooth if small hand movements make an uneven line.

1. Open the wrench and type your own Max size in Brush Studio, up to 16,384 px. Set Min size to the same value for a fixed width. The Size slider and bracket keys stay within this brush’s range.
2. Type an exact size beside the canvas slider. For large brushes, Brush Studio shows the preview and sketchpad at a reduced scale. The canvas uses the full size.
3. Use Dynamics → Size to control how pressure changes each stamp. Save a new preset or update your brush, then apply it to keep the settings.
4. For a stylus, choose Draw → Pressure curve to tune light and heavy contact. Compare a soft entrance and a firm finish on the same line.
5. Try Draw → Blend in linear light when layering translucent colors. Hold Option/Alt to sample nearby paint and X to swap inks.

> [!TIP]
> Use a pixel drawing for grain and textured tips. On a vector layer the brush draws an editable path in solid ink.

**Practice** · [Fit an orbit by hand](../university/drawing.md#fit-an-orbit-by-hand)

[Back to chapter contents](#in-this-chapter)

## Brush Studio

Turn a sketch into a tip and add paper grain or a traveling texture.

Shortcut `⌘ / Ctrl + B` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/brush-studio)

![Pluto editor · Brush Studio](../../website/media/ui/docs/p6.3.1/sketchtip.webp)

### Create a stamp

Open the wrench beside the brush preview and choose + New brush. Give it a name so it is easy to find in the dropdown.

1. In Tip, choose Follow layer, Pixel, Vector shape or Vector stroke. Choose artwork of the matching type before drawing. Follow layer uses the current layer and the Pressure shapes option.
2. Draw a simple star on the Sketchpad. In Tip, choose Use sketch as tip. You can also load an image. White applies paint and black leaves gaps.
3. Set Size to 60 px and Spacing to 115%. Clear the Sketchpad and drag a line to see separate stars.
4. Select Follow stroke direction to turn the tip as you draw a curve. Try a lower spacing for a continuous ribbon.

### Make a flat marker

In Pluto Live, select Rectangle under Tip or Dynamics → Shape. The tip is twice as wide as it is tall. You can use it for either stamp in a dual brush.

1. Try a size of 32 px and spacing of 3%. Draw a broad stroke, then set Angle to 90° to turn the tip sideways.
2. Adjust Compression or Stretch in Dynamics → Shape to make the tip narrower or longer.

### Match the surface

In Grain, capture a sketch or load an image. Depth sets how strongly the texture breaks up the paint.

1. Use Paper to anchor the pattern to the artwork, Stroke to carry the pattern from first contact or Stamp to repeat it inside each impression.
2. Set grain pressure, tilt, speed and depth jitter independently for each stamp. In Color, set the blend mode, Draw behind, Anti-aliasing, Pixel Perfect, Fill closed strokes or Falloff.
3. Open Dynamics → Pressure curve to adjust this brush’s response. With smoothing enabled, Max lag limits the distance from the tip. Raise Catch-up for faster response during quick sweeps.
4. Compare Scale, brightness and contrast on the Sketchpad. Click Save and apply to keep the brush across projects.

> [!TIP]
> When editing an existing preset, use Save as new followed by Apply to keep the original. Sketchpad strokes stay out of your artwork.

**Practice** · [Blend two colors with wet brushes](../university/drawing.md#blend-two-colors-with-wet-brushes)

[Back to chapter contents](#in-this-chapter)

## Brush library and packs

Import brushes, organize a collection and share texture settings.

[Read online](https://complex1.github.io/Pluto-animation-app/#/docs/brush-library)

![Pluto editor · Brush library and packs](../../website/media/ui/docs/p6.6/library.webp)

### Bring in brushes

In Brush Studio, choose Import or drag a file onto the brush list. Pluto can load its native .celbrush and .celbrushes files and convert supported Photoshop ABR brushes.

1. Check which brushes you want to bring in and click Add brushes. Inspect the previews and try the new tips on the Sketchpad.
2. Click Apply to keep the imported folder and activate your selected brush. Cancel discards pending library changes.

### Check a Photoshop ABR import

Pluto reads supported sampled and computed tips from ABR versions 1, 2, 6, 7, 9 and 10. Review the import warnings before adding the brushes.

1. Compare size, hardness, spacing, roundness, angle and flips. Where available, Pluto maps pen controls for size, opacity and flow, along with scatter, color variation, embedded textures and dual tips.
2. Test a light stroke and a firm one over the same color. Stroke response and texture blending can differ. Groups are omitted, values may be limited to Pluto’s ranges and controls such as fade or roundness dynamics may be lost.
3. Check the Grain and Dual Brush tabs. A missing pattern leaves the grain out. A missing second tip leaves the primary brush usable. Unsupported dual blend modes use Multiply.
4. Inspect fine detail at full size. Computed tips use grayscale approximations. Pluto converts 16-bit masks to 8-bit and reduces large masks to 512 px on the longest side. Tips over 16,384 px per side or 32 megapixels are skipped.

### Organize and share

The full library has Favorites, Recent and custom folders. Search for a name, folder or property such as grain.

1. Click a star to mark a favorite. Use + beside the folder picker to create a folder, then Move to and drag your brushes into order.
2. Choose Export for one preset or Export pack to share the filtered list. Textures travel with the brush. Share the ink colors separately as a .celpalette.

> [!TIP]
> Check an imported brush at two sizes before using it in a shot. ABR conversion can approximate settings from the original brush.

[Back to chapter contents](#in-this-chapter)

## Pen pressure and stroke replay

Inspect a recorded stroke, tune the pressure curve and replay a saved pen or mouse gesture.

[Read online](https://complex1.github.io/Pluto-animation-app/#/docs/input-monitor)

### Check the input

Click the Input monitor and stroke traces icon beneath Layers. Choose Brush and make one continuous stroke from light pressure to a firmer finish.

1. Check whether the monitor identifies a pen or mouse. Compare the pressure values with the thickness of the line.
2. Choose Draw → Pressure curve. Lowering the exponent makes light marks thicker. Draw a fresh stroke to judge the change.

### Save a test stroke

Replay stroke shows an isolated playback of the latest gesture. A trace stores samples and brush settings, including tip textures, colors and the variation seed.

1. Click Save trace and choose a JSON file. Click Load trace to open the recording for replay.
2. Toggle Replay stroke off to return to drawing. Save the project separately to preserve the actual artwork.

> [!TIP]
> A wet brush samples paint beneath the stroke. Recreate the same starting surface when comparing a wet trace. Selections and symmetry copies belong to the artwork.

[Back to chapter contents](#in-this-chapter)

## Brush dynamics

Map pressure, tilt, speed and barrel rotation to changes in a stroke.

[Read online](https://complex1.github.io/Pluto-animation-app/#/docs/brush-dynamics)

![Pluto editor · Brush dynamics](../../website/media/ui/docs/p6.4/scatter.webp)

### Control the marks

Open Draw → Brush dynamics. Each dab is a single impression of the tip. Spacing controls how often impressions land along the stroke.

1. Start with Ink spray. Increase Count and Spread, then compare Radial with Across stroke. Try Tip → Spacing at 60% to see individual clusters.
2. Select Chisel and adjust Compression and Stretch. Enable Follow stroke direction to turn the nib along the curve.
3. Assign one input at a time to size, opacity, flow, scatter or shape. Draw a slow line and then a quick one on the Sketchpad.

### Shape the pressure response

In Brush Studio, open Dynamics → Pressure curve or choose Edit pressure curve in Color. This graph belongs to the preset. Compare its effect with the All brushes response using the Input monitor test strip. Both tips share it before their individual dynamics take effect.

1. Click the graph to add a point. Drag it or type percentages in In and Out. For a fuller line at light pressure, try 20% in and 35% out, then draw from light to firm on the Sketchpad.
2. Use the arrow keys to nudge a point. Right-click an interior point or select it and press Delete to remove it. The graph holds up to 32 points including the two endpoints.
3. Choose Reset section for a straight response. Save and apply the preset to keep your changes. Draw → Pressure curve adjusts the overall pen response separately.

### Separate buildup from coverage

Flow changes how quickly paint accumulates where dabs overlap. Opacity limits the coverage of a single stroke.

1. Choose Soft mist. Circle one spot without lifting, then paint a second stroke there and compare the buildup.
2. On the Color tab, vary Mix between the primary and secondary inks. Choose per-stroke variation for distinct lines or per-dab variation for a broken texture.

> [!TIP]
> Start with jitter at zero when testing pressure. Add random variation once the pressure response feels predictable.

**Practice** · [Paint a textured wing highlight](../university/drawing.md#paint-a-textured-wing-highlight)

[Back to chapter contents](#in-this-chapter)

## Wet Mix and Dual Brush

Mix paint with both brush tips, smudge existing color or push vector points.

[Read online](https://complex1.github.io/Pluto-animation-app/#/docs/wet-mix)

![Pluto editor · Wet Mix and Dual Brush](../../website/media/ui/docs/p6.3/wet.webp)

### Blend paint

Choose Draw → Wet mix and select Wet wash. On the Sketchpad, click Add paint to give the brush something to pick up.

1. Drag through the swatches. Raise Wetness to carry color farther. Change Load to set the starting supply and Attack to introduce fresh ink throughout the stroke.
2. Try Wet blender from a painted area into blank space. Its default settings use the pigment already on the drawing.

### Combine two tips

Open Draw → Dual brush and enable Dual Brush. Each tip can pick up pigment from its own area of the drawing.

1. Choose Dual bristle. Adjust Relative size, then edit the secondary tip, grain, spacing or dynamics.
2. In Wet Mix, choose Paint, enable Mix paint with Dual Brush and raise Wetness above zero. Drag through two colors. Clear the checkbox for a dry dual stroke while keeping your Wet Mix settings.
3. Try Dual ribbon for an open center that leaves the underlying paint visible. Choose Save as new and Apply to keep your variation.

### Smudge paint or reshape a path

Select the fingertip icon for Smudge. The brush panel shows Carry on pixels or Push points on vectors. A diamond and frame number indicate where moving points will create morph keys. On a pixel layer, start inside a painted patch and drag outward. Smudge carries existing pigment without adding either active ink.

1. Open the wrench and choose Wet Mix → Smudge. Click Add paint on the Sketchpad. Raise Carry to pull color farther. Adjust Pressure and Jitter, then choose a blend mode or keep Use stroke blend.
2. Try a textured brush or two tips together. Smudge uses the preset’s tips, spacing, grain and dynamics. Save and apply the preset, then use the toolbar to switch between Brush and Smudge.
3. On an unlocked vector layer, drag over anchors and handles to push them. Size sets the affected area and strength controls the pull. Use a lasso to limit the area. If the layer already has morph keys, the moved points are keyed at the current frame.

> [!TIP]
> Use the practice layer in Ink and water to compare brushes against identical swatches. A blender with no fresh ink leaves a blank area untouched.

**Practice** · [Blend two colors with wet brushes](../university/drawing.md#blend-two-colors-with-wet-brushes)

[Back to chapter contents](#in-this-chapter)

## Eraser

Erase textured pixels, cut across a vector or remove an entire path.

Shortcut `E` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/eraser)

![Pluto editor · Eraser](../../website/media/ui/docs/p4.1/morph.webp)

### Erase paint

On pixel drawings the eraser uses the active brush texture and keeps its own size.

1. Select the exact artwork layer that holds the paint. Press E and change the eraser diameter with [ and ].
2. Drag across the edge. Use a lasso first if nearby areas must stay untouched. Press B to resume painting at your previous brush size.

### Cut vector artwork

On a static vector path the eraser can separate an outline from its fill. Animated strokes support reversible cuts.

1. Press E and select Cut on the canvas. Drag across a static vector path. Press Escape during the drag to cancel. Press Y afterward to inspect the new endpoints.
2. Select Trim and touch an overrun to hide it up to the nearest crossing. Restore cuts reveals the hidden portion, including on an unanimated path.
3. Choose Whole path to highlight complete paths under the eraser. Releasing removes the highlighted paths and their point animation. Press Escape during the drag to cancel. Choose Cut to resume partial cuts.

### Cut and restore a moving stroke

On a path with animated points, a partial cut hides part of the stroke across its poses. The fill and morph keys stay intact. A fill without a stroke has no outline to cut.

1. Scrub to a pose where the unwanted section is easy to reach. Drag the eraser across it or use Trim to intersections. Scrub again to check how the gap moves.
2. Choose Restore cuts on the canvas to show all hidden sections of a path. If several paths have cuts, choose the path number. You can also press Y, select the path and choose Restore cuts. Use Undo to reverse a whole path deletion.

> [!TIP]
> Check whether the drawing spans multiple frames. Press S to split its hold before erasing a detail that should change only later.

[Back to chapter contents](#in-this-chapter)

## Fill

Color an enclosed area using outlines from the same artwork or a different layer.

Shortcut `G` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/fill)

![Pluto editor · Fill](../../website/media/ui/docs/p2/CelStudio_P2.webp)

### Set a pixel boundary

The active artwork receives the paint. Use Boundary to choose which outlines stop the fill.

1. Select a color layer beneath the ink. Disable Lock alpha when you want paint to reach transparent pixels.
2. Press Shift+G or expand Fill options in the sidebar. Set Boundary to Selected artwork, All visible layers or a specific ink row or artwork. The canvas stays active.
3. Automatic paints behind a fully transparent region and over a painted one. Enable Smart recolor to retain existing opacity on painted regions. Paint behind and Erase ignore this option.
4. Choose a blend mode, then click inside the target region. Changes in the sidebar apply to the next fill.

### Fix leaks and seams

Hold to preview the region. Drag right to include more shades or left for fewer. Release to apply or press Escape to cancel.

1. In Pluto Live, press G on a pixel layer. Drag Threshold in the sidebar or type a value from 0 to 255. Start at 0 for an exact match and increase it to include similar neighboring colors.
2. If color leaks through a break in the line, increase Close gaps by a pixel or two. Check narrow spaces around the outline. Retry reopens the most recent unchanged fill at its original seed. Preview the new boundary and gap settings, then replace the fill in a single Undo step.
3. Use Expand to tuck the fill under the ink, Anti-alias to smooth stepped edges, and Soften for a gradual transition.

### Fill between vector strokes

Select an unlocked vector layer without morph keys and press G. Open Fill options and turn on Fill enclosed regions. The new shape goes on the selected vector layer.

1. Choose Selected vector for outlines on this layer or All visible vectors to include lines from other visible vector layers and artwork. Click inside the space bounded by the strokes.
2. Start with Gap at 0 px. If the region is open, Pluto briefly marks nearby gaps it can identify. Increase Gap just enough to bridge the opening, up to 64 px, then click again. The original lines stay in place.
3. Enable Merge adjacent fills to join neighboring regions of the same color. To change the linework, enable Recolor connected lines and click a stroke.
4. On a layer with morph keys, use Fill on an existing closed contour. For a new region between animated outlines, choose a separate static vector layer and All visible vectors.

> [!TIP]
> In Ready for takeoff, select Pip → Color and use Pip’s Ink artwork as the boundary. This keeps each color change separate from the linework.

[Back to chapter contents](#in-this-chapter)

## Shapes

Draw straight lines, three-point arcs and closed shapes directly on a pixel or vector layer in Pluto Live.

Shortcut `Shift + S` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/shapes)

![Pluto editor · Shapes](../../website/media/ui/docs/shapes/arc.webp)

[Sunset practice ZIP](../../website/downloads/Sunset.zip) · Unzip the project, choose **Home → Projects → Import copy…** and select `Sunset.celproj`. Open Paths to edit the shapes.

### Choose a shape

Press Shift+S or choose Draw → Shapes. You can also click the overlapping square and circle in the tool strip. The shape controls appear above Layers.

1. Choose Line, Arc, Rectangle, Square, Ellipse, Circle, Triangle or Polygon. Right-click the Shapes button to switch from a menu.
2. Drag between opposite corners for a closed shape. Hold Shift to keep a rectangle square, make an ellipse circular or give a triangle equal sides. Polygon supports 3 to 32 sides. Hold Shift for a regular polygon.
3. Choose Outline or Fill for the primary color. Fill + outline uses the secondary color inside and the primary color around the edge. Set Size for the outline and Strength for the paint.

### Draw a three-point arc

The first drag sets the two ends. The third point sits on the curve.

1. Choose Arc. Drag a line and release. Hold Shift during this drag to snap the line to 45° increments.
2. Move your mouse or hover the pen to preview the curve. Click or tap to set the bend. You can also press, drag and release to place it.
3. Press Escape to discard the preview. Undo removes the finished shape in a single step.

### Choose the layer

Pixel layers paint the current drawing. Vector layers keep editable paths.

1. On a pixel layer, pick a brush for the outline. A textured brush shows the geometry during a drag and applies its texture when you pause or release. Selections and alpha lock limit the painted area.
2. On a vector layer, draw with a solid outline or fill. Open Paths to adjust the resulting nodes and style.

> [!TIP]
> For a freehand start, press B and hold at the end of a stroke to use Shape Assist.

[Back to chapter contents](#in-this-chapter)

## Shape Assist

Pause at the end of a brush stroke to fit a line, curve, polygon, rectangle or ellipse.

Shortcut `Shift + H` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/shape-assist)

![Pluto editor · Shape Assist](../../website/media/ui/docs/p6.7/shape-circle.webp)

### Fit a stroke

Enable Shape Assist under the brush controls. The default hold time is half a second. You can also hold with Eraser or Smudge.

1. Press B. Sketch a shape and keep the tip down at the end until the fitted shape appears.
2. While holding, drag to scale and rotate. Lift the pen to adjust individual handles. Release before the delay when you want to keep drawing freehand.

### Refine the result

Use the shape buttons or keys 1 through 6 to compare interpretations, including a polyline or closed polygon.

1. Try Circle for an ellipse or Square for a rectangle. Move handles to line up the shape with your design.
2. Press Return to accept the fitted shape or Escape to keep the original freehand stroke. Undo removes the whole stroke.

> [!TIP]
> Trace the practice ring in Orbit. If slow turns keep triggering a fit, increase the hold delay before tracing again.

**Practice** · [Fit an orbit by hand](../university/drawing.md#fit-an-orbit-by-hand)

[Back to chapter contents](#in-this-chapter)

## Lasso and shape selections

Isolate pixels, move sections of vector strokes or adjust individual points with a lasso or shape selection.

Shortcut `V` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/selection)

![Pluto editor · Lasso and shape selections](../../website/media/ui/docs/p6.1/polygon.webp)

### Make a selection

Right-click the lasso to choose a shape or press Shift+V to show selection controls beside the canvas. Drag Feather or type an exact pixel value. V recalls the last lasso or shape in this session.

1. For freehand, drag around a region and release. For a rectangle or ellipse, drag between the opposite corners of its bounds.
2. For Polygon, click each corner. Undo point, Close and Cancel appear beside the last point. Close needs three points. Backspace or right-click removes the last point. Click the first point, double-click or press Return to close the polygon.
3. Set Feather before selecting. A value of 0 gives a hard boundary. Higher values soften it up to 32 px.

### Combine or edit

Choose Replace, Add, Subtract or Intersect. Hold Shift to add, Option/Alt to subtract or both to intersect. For a polygon, hold the modifiers at the first point.

1. Use Duplicate & Move under the selection to place a copy in a new artwork layer. Cancel discards it. Open More to adjust a rectangle or ellipse, or refine the original wand pick. Paint, erase or fill inside the region. Use Cmd/Ctrl+T to move selected paint or Backspace with the canvas focused to clear it.
2. Use Edit → Preview paste to compare a new artwork layer with a merge. You can use a copied selection or an image from the system clipboard. Press Cmd/Ctrl+Shift+I to invert. Press Cmd/Ctrl+D to deselect and resume painting across the artwork.

### Move vector sections or points

On visible, unlocked vector artwork, right-click the lasso to switch Lasso vector points on or off. Draw a selection and drag inside it.

1. Leave point mode off to move a region on a static layer. A fully enclosed path moves intact. A crossing stroke splits at the boundary and keeps editable Bézier segments. The fill moves separately from the outline.
2. Turn on Lasso vector points to move only the anchors and handles inside the boundary. This keeps the path connected.
3. Use point mode on a layer with morph keys. Dragging adds or updates keys for the moved points at the playhead and preserves neighboring poses. Region cuts and deletion are unavailable on that layer.

> [!TIP]
> If you can no longer paint after intersecting two selections, the overlap may be empty. Deselect and make the region again.

**Practice** · [Paint a textured wing highlight](../university/drawing.md#paint-a-textured-wing-highlight)

[Back to chapter contents](#in-this-chapter)

## Magic wand

Select connected or scattered areas of similar color with a live tolerance preview.

Shortcut `⌥ / Alt + W` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/magic-wand)

![Pluto editor · Magic wand](../../website/media/ui/docs/p6.1/wand.webp)

### Sample the right layer

Enable All visible layers to choose a region from the composite image. Disable it to sample only the current artwork.

1. Select the artwork you want to edit. Press Option/Alt+W and hold over a representative color.
2. Drag right to include more shades or left to narrow the range. Release to select.

### Choose what belongs together

Contiguous limits the selection to the connected patch under your pointer.

1. Turn off Contiguous to collect separated matching patches. Try this for gold accents scattered through a costume.
2. Set Add or Subtract in the inspector to refine the result. Switch to B to paint through the selection. Press Cmd/Ctrl+D when finished.

> [!TIP]
> Try selecting the bird in Kingfisher from All visible layers while painting on its empty practice layer. The original bird stays intact.

[Back to chapter contents](#in-this-chapter)

## Puppet Warp

Pin a painted character, animate a pose and shape the timing directly on the canvas.

Shortcut `⌘ / Ctrl + Shift + P` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/puppet-warp)

![Pluto editor · Puppet Warp](../../website/media/ui/docs/puppet/warp.webp)

### Set up a drawing

Each painted artwork layer in a drawing can have its own mesh, pins and keys. They share the drawing’s hold. Extend the hold to cover the frames you want to animate.

1. Choose an unlocked, painted artwork layer. For just a sleeve or scarf, make a lasso or Magic wand selection first. With no selection, the whole artwork layer is used.
2. Click the pin directly below Effects on the right or choose Edit → Puppet Warp. The drawer opens in Animate mode. The sliders icon reveals mesh settings and the option to switch to Pixels.
3. You can also right-click a painted layer in Layers → Artwork and choose Animate with Puppet Warp. Use the artwork picker at the top of the drawer to switch parts. A pin icon marks parts with saved pins. Show and unlock a part before editing it.
4. Keep the defaults or choose Triangles or Rectangles. Increase Density (4–48) for smaller cells or Expansion (0–64 px) to reach past the edges. Click Fit to frame the mesh beside the drawer.
5. Click the shoulder, elbow and wrist. Each pin holds its point until you move it. A single pin moves its connected patch as a unit. You can place up to 64 pins.

### Animate a wave

On a drawing held for 48 frames, pose the wrist on frame 15, wave the hand, then return it to the starting position on frame 48. The original artwork stays editable.

1. Select the wrist on the canvas or pick it from the pin list. Turn on Auto key, scrub the main timeline to frame 15 and drag the wrist upward. Pluto keys only the coordinates you change. With first-frame anchoring enabled, the original pose stays on frame 1.
2. Turn the ring or type a Rotation angle. Hold Shift to snap to 15° steps. On frames 22, 28 and 34, alternate the wrist angle. These keys change rotation independently of position.
3. Go to frame 48 and click Restore selected pins to return the wrist to rest. Press Play on the main timeline to watch the wave. Pause to continue editing.

### Animate a second part

Switch from the arm to another painted part, such as a scarf. The canvas shows both poses while the timeline follows the selected part.

1. Add pins to the scarf and key its movement a few frames after the wrist. The scarf can move independently while the wrist keeps its original keys.
2. Undo and Redo step through edits in this open drawer, including edits to different parts. Close the drawer to keep the session as one project edit.

### Edit keys and timing

As in Effects, the diamond beside a property toggles a key at the playhead. Auto key is shared with Effects and Motion. Turn it off to adjust an unkeyed property across the drawing. Once a property has keys, editing it still writes a key.

1. Select one pin to show Position X, Position Y and Rotation on the main timeline. Click a property in the drawer or its track on the timeline. The arrows beside the easing menu jump to the previous or next key for that property.
2. Double-click a track to add a key. Drag a diamond to change its time or drag the top diamond to move all of that pin’s keys at that frame together. Keep keys within the drawing’s hold. Select keys to copy, paste or delete them.
3. Click the diamond for one property, or use Key all to capture every pin. Shift-click pins on the canvas to key several together with a property diamond.
4. Choose Hold for a stepped change, Linear for constant speed or Custom for a Bézier curve on the selected property.
5. Scrub between two keys and drag a curve handle to preview the pose. Release to commit one Undo step. You can also enter the four control coordinates or allow overshoot. Easing applies from a key to the next one. At the last key it edits the preceding interval.
6. With a pin selected on the canvas, use the arrow keys to nudge it. Hold Shift for ten-pixel steps. Option/Alt-click or Backspace removes the pin and its keys. Reset in mesh settings removes all pins and keys from this artwork.
7. Close the drawer and save normally. Reopen Puppet Warp to edit the pins and the saved selection. Use Rig → Edit rest artwork to paint the source, then turn it off to see the posed result.

### Apply a single pose

For a one-time pixel edit, open the sliders menu and select Pixels before placing pins. Use the eye to compare, then Apply or press Return to commit the drawing and any moved selection as one edit. Cancel discards the preview. In Pixels mode apply before switching frames.

1. To convert an existing animation into individual raster drawings, use Rasterize on the timeline layer. Keep a copy if you want to edit those pins again.

> [!TIP]
> Projects saved with live puppet pins require a Pluto build that supports animated Puppet Warp. Exported images and video include the animation without the mesh or pin controls.

[Back to chapter contents](#in-this-chapter)

## Liquify

Push, swirl and reshape painted pixels directly on the main canvas.

Shortcut `⌘ / Ctrl + Shift + X` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/liquify)

![Pluto editor · Liquify](../../website/media/ui/docs/p7.3/liquify-twirl.webp)

### Shape a silhouette

Select a painted pixel drawing and click the spiral. Check the layer and frame range in the drawer. Each stroke affects the full hold.

1. Adjust the brush with [ and ]. Use Push to move a broad shape in the direction of the drag.
2. Choose Twirl CW or CCW and hold over a curl. Use Pinch to pull pixels inward or Expand to spread them outward.
3. Release to commit each stroke. Escape cancels an active stroke. Cmd/Ctrl+Z undoes one finished stroke while the drawer is open. Closing the drawer groups the session into one project edit.

### Recover detail

Check the held frame range first. Use Split here to keep earlier frames intact. Hold Compare to see your starting image. Use a smaller brush to recover fine shapes around an edge.

1. Set Reconstruct to about 20% intensity. Brush over an area gradually until its original shape begins to return.
2. Use Reset to restore the starting image in one undoable edit.

> [!TIP]
> Try a 390 px clockwise twirl on a crest in Tidal curves. Split the drawing first if the curl should appear only later in the shot.

[Back to chapter contents](#in-this-chapter)
