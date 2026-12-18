<!-- Generated from website/data by node tools/handbook.cjs -->

# Vector & text

[Artist handbook](../README.md) · [Tool reference](../README.md#tool-reference) · [Pluto University](../README.md#pluto-university) · [Setup](../SETUP.md)

## In this chapter

- [Vector paths and shapes](#vector-paths-and-shapes)
- [Gradient fills](#gradient-fills)
- [Path morphing](#path-morphing)
- [Text and typography](#text-and-typography)
- [Text and path reveals](#text-and-path-reveals)
- [Import SVG artwork](#import-svg-artwork)

## Vector paths and shapes

Construct editable contours, draw with pressure and refine Bézier handles on the canvas.

Shortcut `Shift + N` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/paths)

![Pluto editor · Vector paths and shapes](../../website/media/ui/docs/p7.2/paths.webp)

### Create a contour

Choose Graphics → Draw paths to start a new path layer. On an existing vector layer, press Y to edit.

1. Use the Pen to click corners or drag to pull out curved segments. Click the first point to close the contour or press Return to leave it open.
2. Try Pencil, Rectangle, Ellipse or Star for another starting shape. Use Subpath for an additional contour or hole.
3. With Select, drag an anchor or an entire path. Shift-click selects multiple points. Option/Alt lets you move a handle independently.

### Ink a vector drawing

Choose Graphics → New vector layer to create a separate row. Press B for the brush, G to fill a closed contour or E to cut an area.

1. Enable Pressure shapes before drawing to turn pressure variation into an editable outline. A uniform stroke has a centerline with adjustable width.
2. Set fill, stroke, caps and joins. Choose Separate paths for independent rows or Combine paths to merge compatible rows.

> [!TIP]
> Edit the contour before adding a rig or mesh. Bound and mesh-deformed geometry can be read-only in the path editor.

**Practice** · [Open a flower with vector keys](../university/finishing.md#open-a-flower-with-vector-keys)

[Back to chapter contents](#in-this-chapter)

## Gradient fills

Shade a vector shape with a linear, radial or conical gradient containing up to 32 stops.

Shortcut `⌘ + ⌥ + D / Ctrl + Alt + D` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/gradients)

![Pluto editor · Gradient fills](../../website/media/ui/docs/p7.1/gradient.webp)

### Place a gradient

Open Graphics → Gradient on a vector layer and select a path on the canvas. The + in the header can instead add a new full-canvas vector rectangle using both inks.

1. Choose Linear, Radial or Conical. Drag across the shape to position the ramp. Move the handles to adjust direction or radius.
2. Click the ramp or the + beneath it to add a stop. Drag an interior stop or set its numerical position. Edit its color and alpha inline.

### Control the edges

A gradient needs at least two stops. Select an interior stop and press minus to remove it. Reverse flips the colors.

1. For Linear or Radial, choose Pad for a solid edge, Reflect for mirrored bands or Repeat for a repeating ramp.
2. For Conical, drag the second handle to rotate the seam. Hide the handles with the eye to inspect the result.

> [!TIP]
> The path’s fill spans all frames, even when its shape morphs. Check several poses before settling on a highlight position.

[Back to chapter contents](#in-this-chapter)

## Path morphing

Animate selected anchors and handles so a single vector contour changes shape over time.

Shortcut `⌘ / Ctrl + Shift + Y` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/morph)

![Pluto editor · Path morphing](../../website/media/ui/docs/p7.2/morph.webp)

### Create a second shape

Select an unlocked vector layer. In Bloom, try Heart petals. Open Graphics → Morph paths and select the contour.

1. Move to a later frame. Drag a square anchor and its adjacent handles, or drag a round handle by itself. The first later edit anchors the original position at the layer start.
2. Shift-click to select more points. Add key records selected points and handles. Key all records the current path.

### Refine the transition

Use the overlapping circles to compare nearby outlines. Set outgoing Easing on a keyed point. Hold keeps the earlier shape until the next key.

1. Move pose transfers all point keys on that frame to an empty frame. Remove key affects only the selected points. The trash button clears the frame’s point keys across the layer.
2. Duplicate the layer and choose Freeze at this frame to keep a static copy you can cut or reshape freely.

> [!TIP]
> A morph needs a stable number of points. Add enough anchors before animating and adjust only those needed for each pose.

**Practice** · [Open a flower with vector keys](../university/finishing.md#open-a-flower-with-vector-keys)

[Back to chapter contents](#in-this-chapter)

## Text and typography

Set an editable title, position a text box and control line breaks, tracking and outlines.

Shortcut `⌘ / Ctrl + Shift + T` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/text)

![Pluto editor · Text and typography](../../website/media/ui/docs/p7.2/title.webp)

### Set type

Click the Text icon or choose Graphics → New text. Enter one or more lines in the text field.

1. Set the family, style, size, tracking, line height and alignment. Choose fill and outline colors.
2. Drag the box to position it. Pull a handle to reflow lines. Enlarge the box if part of the title overflows.

### Revise an existing title

Select the text layer and press Y. Click a letter on the canvas to place the insertion point, then type in the linked field.

1. Use Add font for a local TTF, OTF or TTC file. Check glyphs, line breaks and alignment in the finished shot.
2. Press Shift+Y to time the reveal or K to move the whole title.

> [!TIP]
> Loaded fonts last for the current session. Projects store the font family name. Install the same font on each computer to preserve layout.

[Back to chapter contents](#in-this-chapter)

## Text and path reveals

Reveal a line of type character by character or animate a vector outline along its length.

Shortcut `Shift + Y` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/reveal)

![Pluto editor · Text and path reveals](../../website/media/ui/docs/p7.2/reveal.webp)

### Set the range

Select a title or vector row. Choose Graphics → Animate reveal and select Instant, Reveal or Hide.

1. Set the first and last frame of the transition. Both ends count toward its duration. Use the target buttons to take a value from the playhead.
2. Scrub the range. Characters appear with their original line breaks. A vector contour draws along its length while the fill fades.

### Layer the movement

Use Motion mode to animate the layer’s position or opacity independently of the reveal.

1. Compare the first readable frame with your sound cue. Adjust the reveal range to leave enough time for reading.
2. For staggered elements, place them on separate layers and set a different start frame for each.

> [!TIP]
> For a handwriting effect, build open stroked paths in the order the pen should travel. Preview the stroke direction before adding motion.

[Back to chapter contents](#in-this-chapter)

## Import SVG artwork

Bring shapes and paths into Pluto for editing, animation and reuse.

[Read online](https://complex1.github.io/Pluto-animation-app/#/docs/svg)

![Pluto editor · Import SVG artwork](../../website/media/ui/docs/p4/paths.webp)

### Prepare the illustration

Use static SVG paths, basic shapes and linear or radial fills. Flatten unsupported appearance features in the source editor when preserving their look matters.

1. Drop the SVG onto the canvas or choose File → Import SVG. Check warnings about embedded images, masks, CSS, live text and animation.
2. Compare the outline and gradient stops against the source design. Imported groups are flattened.

### Make elements independent

Select the vector layer and press Y to inspect points and styling.

1. Use Graphics → Separate paths to create a group of editable rows if there is room. Adjust movement and timing on individual rows.
2. Choose Combine paths only where the settings, animation keys and links can be retained.

> [!TIP]
> Save an untouched vector copy before adding a morph or binding the artwork. It gives you editable source geometry for later variations.

[Back to chapter contents](#in-this-chapter)
