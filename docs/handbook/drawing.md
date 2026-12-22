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
- [Liquify](#liquify)

## Brush and stroke previews

Choose a brush by its stroke, then set the width, strength and smoothing for your line.

Shortcut `B` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/brush)

![Pluto editor · Brush and stroke previews](../../website/media/ui/docs/p8.4/brush-picker.webp)

### Pick a preset

The brush selector above Layers shows your current tip and a simulated preview. The width in its menu is the saved size for each preset.

1. Select an unlocked drawing on a pixel layer. Click the brush name, sample or arrow to open the list.
2. Type a brush or folder name. Click a preview or move with the arrow keys and press Return. Escape keeps your previous brush.
3. Press B to return to the brush after using another tool. Use [ and ] to change size.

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

1. Draw a simple star on the Sketchpad. In Tip, choose Use sketch as tip. You can also load an image. White applies paint and black leaves gaps.
2. Set Size to 60 px and Spacing to 115%. Clear the Sketchpad and drag a line to see separate stars.
3. Select Follow stroke direction to turn the tip as you draw a curve. Try a lower spacing for a continuous ribbon.

### Make a flat marker

In Pluto Live, select Rectangle under Tip or Dynamics → Shape. The tip is twice as wide as it is tall. You can use it for either stamp in a dual brush.

1. Try a size of 32 px and spacing of 3%. Draw a broad stroke, then set Angle to 90° to turn the tip sideways.
2. Adjust Compression or Stretch in Dynamics → Shape to make the tip narrower or longer.

### Match the surface

In Grain, capture a sketch or load an image. Depth sets how strongly the texture breaks up the paint.

1. Use Paper to anchor the pattern to the artwork, Stroke to carry the pattern from first contact or Stamp to repeat it inside each impression.
2. Compare Scale, brightness and contrast on the Sketchpad. Click Save and apply to keep the brush across projects.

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

### Separate buildup from coverage

Flow changes how quickly paint accumulates where dabs overlap. Opacity limits the coverage of a single stroke.

1. Choose Soft mist. Circle one spot without lifting, then paint a second stroke there and compare the buildup.
2. On the Color tab, vary Mix between the primary and secondary inks. Choose per-stroke variation for distinct lines or per-dab variation for a broken texture.

> [!TIP]
> Start with jitter at zero when testing pressure. Add random variation once the pressure response feels predictable.

**Practice** · [Paint a textured wing highlight](../university/drawing.md#paint-a-textured-wing-highlight)

[Back to chapter contents](#in-this-chapter)

## Wet Mix and Dual Brush

Carry pigment through existing paint or combine two brush tips for a more complex edge.

[Read online](https://complex1.github.io/Pluto-animation-app/#/docs/wet-mix)

![Pluto editor · Wet Mix and Dual Brush](../../website/media/ui/docs/p6.3/wet.webp)

### Blend paint

Choose Draw → Wet mix and select Wet wash. On the Sketchpad, click Add paint to give the brush something to pick up.

1. Drag through the swatches. Raise Wetness to carry color farther. Change Load to set the starting supply and Attack to introduce fresh ink throughout the stroke.
2. Try Wet blender from a painted area into blank space. Its default settings use the pigment already on the drawing.

### Combine two tips

Open Draw → Dual brush. Dual mode temporarily pauses Wet Mix and preserves its settings.

1. Choose Dual bristle. Adjust Relative size, then edit the secondary tip, grain, spacing or dynamics.
2. Try Dual ribbon for an open center that leaves the underlying paint visible. Choose Save as new and Apply to keep your variation.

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

On a vector layer the eraser cuts through strokes and filled areas. A cut can separate an outline from its fill.

1. Drag across a static vector path. Press Escape during the drag to cancel. Press Y afterward to inspect the new endpoints.
2. Enable Graphics → Erase whole paths to remove complete paths on contact. Disable it to return to partial cuts.
3. For a path with animated points, duplicate the layer and freeze a copy at the required frame before cutting it.

> [!TIP]
> Check whether the drawing spans multiple frames. Press S to split its hold before erasing a detail that should change only later.

[Back to chapter contents](#in-this-chapter)

## Fill

Color an enclosed area using outlines from the same artwork or a different layer.

Shortcut `G` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/fill)

![Pluto editor · Fill](../../website/media/ui/docs/p2/CelStudio_P2.webp)

### Set a boundary

The active artwork receives the paint. Boundaries determines which outlines stop it.

1. Select a color layer beneath the ink. Disable Lock alpha when you want paint to reach transparent pixels.
2. Press Shift+G. Choose Selected artwork, All visible layers or a specific ink row or artwork under Boundaries.
3. Choose Paint over, Paint behind or Erase. Confirm the settings, then press inside the target region with G.

### Fix leaks and seams

Hold to preview the region. Drag right to include more shades or left for fewer. Release to apply or press Escape to cancel.

1. In Pluto Live, press G on a pixel layer. Drag Threshold in the sidebar or type a value from 0 to 255. Start at 0 for an exact match and increase it to include similar neighboring colors.
2. If color leaks through a break in the line, increase the “Close gaps up to” value by a pixel or two. Check narrow spaces around the outline.
3. Use Expand to tuck the fill under the ink. Use Soften edges for a gradual transition.

> [!TIP]
> In Ready for takeoff, select Pip → Color and use Pip’s Ink artwork as the boundary. This keeps each color change separate from the linework.

[Back to chapter contents](#in-this-chapter)

## Shapes

Draw straight lines, three-point arcs and closed shapes directly on a pixel or vector layer in Pluto Live.

Shortcut `Shift + S` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/shapes)

![Pluto editor · Shapes](../../website/media/ui/docs/shapes/arc.webp)

[Sunset practice ZIP](../../website/downloads/Sunset.zip) · Unzip the project, choose **File → Open folder** and select `Sunset.celproj`. Open Paths to edit the shapes.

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

Enable Shape Assist under the brush controls. The default hold time is half a second.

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

Isolate pixels with freehand, rectangular, elliptical and polygonal selections.

Shortcut `V` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/selection)

![Pluto editor · Lasso and shape selections](../../website/media/ui/docs/p6.1/polygon.webp)

### Make a selection

Right-click the lasso to choose a shape or press Shift+V for selection settings. V recalls the last lasso or shape in this session.

1. For freehand, drag around a region and release. For a rectangle or ellipse, drag between the opposite corners of its bounds.
2. For Polygon, click each corner. Backspace or right-click removes the last point. Click the first point, double-click or press Return to close the polygon.
3. Set Feather before selecting. A value of 0 gives a hard boundary. Higher values soften it up to 32 px.

### Combine or edit

Choose Replace, Add, Subtract or Intersect. Hold Shift to add, Option/Alt to subtract or both to intersect. For a polygon, hold the modifiers at the first point.

1. Paint, erase or fill inside the region. Use Cmd/Ctrl+T to move selected paint or Backspace with the canvas focused to clear it.
2. Press Cmd/Ctrl+Shift+I to invert. Press Cmd/Ctrl+D to deselect and resume painting across the artwork.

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

## Liquify

Push, swirl and reshape painted pixels directly on the main canvas.

Shortcut `⌘ / Ctrl + Shift + X` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/liquify)

![Pluto editor · Liquify](../../website/media/ui/docs/p7.3/liquify-twirl.webp)

### Shape a silhouette

Select a painted pixel drawing and click the spiral. Check the layer and frame range in the drawer. Each stroke affects the full hold.

1. Adjust the brush with [ and ]. Use Push to move a broad shape in the direction of the drag.
2. Choose Twirl CW or CCW and hold over a curl. Use Pinch to pull pixels inward or Expand to spread them outward.
3. Release to commit each stroke. Escape cancels an active stroke. Cmd/Ctrl+Z undoes a finished stroke.

### Recover detail

Hold Compare to see your starting image. Use a smaller brush to recover fine shapes around an edge.

1. Set Reconstruct to about 20% intensity. Brush over an area gradually until its original shape begins to return.
2. Use Reset to restore the starting image in one undoable edit.

> [!TIP]
> Try a 390 px clockwise twirl on a crest in Tidal curves. Split the drawing first if the curl should appear only later in the shot.

[Back to chapter contents](#in-this-chapter)
