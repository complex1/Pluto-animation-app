<!-- Generated from website/data by node tools/handbook.cjs -->

# Color & guides

[Artist handbook](../README.md) · [Tool reference](../README.md#tool-reference) · [Pluto University](../README.md#pluto-university) · [Setup](../SETUP.md)

## In this chapter

- [Color picker](#color-picker)
- [Color Studio and palettes](#color-studio-and-palettes)
- [Paper and backgrounds](#paper-and-backgrounds)
- [Rulers and measurement](#rulers-and-measurement)
- [Grids and perspective](#grids-and-perspective)
- [Fisheye perspective](#fisheye-perspective)
- [Symmetry](#symmetry)

## Color picker

Compare a sample with your current ink or average several pixels of a textured brush.

Shortcut `I` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/color-picker)

![Pluto editor · Color picker](../../website/media/ui/docs/p6.1/picker.webp)

### Pick from the drawing

Press I. The picker controls appear beneath the brush selector.

1. Choose a single pixel for flat colors. Use a 3 × 3 or 5 × 5 average to smooth out grain or thin highlights.
2. Press and drag over the canvas to compare the sampled color with your current one. Release to set the primary color. Hold Shift for secondary.

### Sample while painting

Hold Option/Alt with Brush, Eraser or Fill to sample a color temporarily.

1. Sample a shadow and release the modifier to continue with your previous tool. Press X to swap the two inks.
2. For an image on a reference board, use the eyedropper beside Draw in the References drawer.

> [!TIP]
> Take a sample a few pixels inside a shape. A soft, antialiased edge can mix in background color.

**Practice** · [Paint a textured wing highlight](../university/drawing.md#paint-a-textured-wing-highlight) · [Sketch from a floating reference](../university/drawing.md#sketch-from-a-floating-reference)

[Back to chapter contents](#in-this-chapter)

## Color Studio and palettes

Mix two inks and share solids, ink pairs and complete gradients in one palette.

Shortcut `⌘ + ⌥ + C / Ctrl + Alt + C` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/color-studio)

![Pluto editor · Color Studio and palettes](../../website/media/ui/docs/p7.1/colors.webp)

### Mix a color

Click the two-color sample beside the swap arrows or choose Draw → Color studio. The wheel, classic picker, HSV, RGB and hex values describe the same ink.

1. Choose Primary or Secondary. Adjust hue and saturation, then set opacity or type a value such as #FEA56B or #FEA56B80 with alpha.
2. Use the sliders icon for compact controls. Press X to swap primary and secondary. The ten most recent colors are available in the drawer.

### Build a palette

Open the three-dot menu and create a palette. Each palette holds up to 30 entries and is shared with Graphics → Gradient.

1. Click + to save one color or use the two-color swatch to store a pair. Drag entries into order and right-click to replace or remove one.
2. Choose a pair and use Mix on the Color tab in Brush Studio to blend its endpoints. Each ink keeps its own opacity.
3. Save a full gradient from the Gradient drawer. To reuse it from Color Studio, select an editable vector path, right-click the swatch and choose Apply gradient to vector.
4. Choose Export palette to share all entries in a .celpalette file. Use Import palette to add the collection on another computer.

### Keep a picker over the canvas

Right-click the two-color swatch beside the brush or choose Draw → Floating color picker. The picker stays inside the editor while you work in Motion, Effects or another drawer.

1. Drag the title to reposition the panel. The swap icon switches which ink you edit. A value updates the corresponding swatch immediately.
2. Use the eyedropper to sample the canvas or adjust the RGBA controls. Close the picker to reveal the area beneath it.

> [!TIP]
> Save a light and shadow pair for each character material. One click recalls both colors for the next scene.

**Practice** · [Blend two colors with wet brushes](../university/drawing.md#blend-two-colors-with-wet-brushes)

[Back to chapter contents](#in-this-chapter)

## Paper and backgrounds

Choose transparency, a solid color or a locked image behind your drawings.

[Read online](https://complex1.github.io/Pluto-animation-app/#/docs/background)

![Pluto editor · Paper and backgrounds](../../website/media/ui/docs/p7.1/background.webp)

### Set the page color

White paper can act as a viewing aid over transparent artwork. Choose the intended background before checking the export.

1. Open Edit → Background color or the Background drawer. Pick a solid color and check it behind the linework.
2. Use Edit → Transparent background when the artwork must composite over another scene. Hide opaque background layers as well.

### Place a painted background

A background image is an embedded layer. You can keep foreground animation independent of it.

1. Drop a PNG, JPEG, BMP, TIFF, HEIF, GIF or WebP onto the canvas or choose File → Import background. Adjust its scale and offset.
2. Inspect the locked bottom row. Select an unlocked row above it before drawing. Use its eye to check the foreground silhouette.

> [!TIP]
> Export a test PNG to inspect transparency. An ordinary MP4 composites transparent areas over white.

[Back to chapter contents](#in-this-chapter)

## Rulers and measurement

Lay out straight, curved, elliptical or parallel strokes and measure a span on the canvas.

Shortcut `⌘ + ⌥ + R / Ctrl + Alt + R` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/rulers)

![Pluto editor · Rulers and measurement](../../website/media/ui/docs/p6.11/rulers.webp)

### Place a ruler

Choose Graphics → Ruler toolbar. Add up to 32 rulers per canvas. In Edit, drag the body to move one or pull its handles to reshape it.

1. Choose Straight for a line through two endpoints. Choose Parallel to keep the same angle for lines starting anywhere.
2. For Curve, move the diamond to bend the line between its endpoints. For Ellipse or Rectangle, adjust center, radii and angle.
3. Use Measure to read distance in pixels and angle clockwise from horizontal. Open the three-dot menu for precise dimensions. Preview on the canvas, then accept or cancel.

### Draw along an edge

Press Return to leave Edit. Show controls visibility. Snap attracts strokes to a visible edge. Freehand 1× ignores snap and guide constraints for one stroke.

1. Start within 12 screen pixels of an assisted edge. Hold Shift when rotating a ruler for 15° steps.
2. Hide a ruler to keep its position without snapping. In Edit, Delete removes the selected ruler.

> [!TIP]
> A nearby edge takes priority over a parallel ruler. Parallel rulers take priority over perspective guides. Check both when a stroke follows an unexpected direction.

**Practice** · [Draw a fisheye skyline](../university/drawing.md#draw-a-fisheye-skyline)

[Back to chapter contents](#in-this-chapter)

## Grids and perspective

Lay out a square grid, isometric space or one-, two- or three-point perspective.

Shortcut `⌘ + ⌥ + G / Ctrl + Alt + G` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/guides)

![Pluto editor · Grids and perspective](../../website/media/ui/docs/p7.1/guides.webp)

### Set the construction

Choose Graphics → Drawing guides. Use square grids for regular spacing or isometric grids for parallel views of objects.

1. Choose one vanishing point for a corridor, two for a street corner or three for looking up at a tower.
2. Select Handles. Drag the center and vanishing points. Use edge handles for offscreen points or enter their exact positions.
3. Set the grid spacing and guide colors so the construction remains visible against your artwork.

### Paint with assistance

Show controls the overlay. Assist constrains a stroke to a guide direction. You can adjust them independently.

1. Choose Draw to activate the setup. Test a line on a spare layer. Return to Handles to move the perspective points.
2. Save the project. The setup is shared by its scenes, and a symbol source can have a separate setup. Guide lines stay out of renders.

> [!TIP]
> Start a perspective drawing with the horizon near the viewer’s eye level. Place the vanishing points well apart for a quieter perspective.

**Practice** · [Draw a fisheye skyline](../university/drawing.md#draw-a-fisheye-skyline)

[Back to chapter contents](#in-this-chapter)

## Fisheye perspective

Build a curved five-point perspective using a circular 180° lens.

[Read online](https://complex1.github.io/Pluto-animation-app/#/docs/fisheye)

![Pluto editor · Fisheye perspective](../../website/media/ui/docs/p7.1/fisheye.webp)

### Position the lens

Open Graphics → Fisheye perspective. The lens center and four opposing rim points define two families of arcs and the depth rays. Use Auto to pick the closest direction as you draw or lock Arc X, Arc Y or Ray.

1. Drag the center over your focal point. Pull a rim handle to change the lens radius and orientation. Hold Shift to rotate in 15° steps.
2. Set spacing and choose distinct colors for the two arc families and depth rays. Use the numerical fields for an exact center and radius.

### Follow a curve

Enable Drawing assist and choose Draw. The first deliberate movement of a stroke inside the lens picks the nearest arc or depth direction.

1. Begin along a curved building edge. Try another stroke toward the lens center to follow a depth ray.
2. Start outside the lens to draw freehand. Disable snapping on competing parallel rulers if they take over your strokes.

> [!TIP]
> Open Skyward and draw on its top practice layer. Turn the guide off briefly to check whether the street still reads as a continuous curve.

**Practice** · [Draw a fisheye skyline](../university/drawing.md#draw-a-fisheye-skyline)

[Back to chapter contents](#in-this-chapter)

## Symmetry

Reflect a pen stroke across an axis or repeat it around a center.

Shortcut `Shift + R` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/symmetry)

![Pluto editor · Symmetry](../../website/media/ui/docs/p7.1/symmetry.webp)

### Set the axes

Open Graphics → Symmetry. Use vertical, horizontal or angled reflection for mirrored designs, or try four quadrants, octagon, rotation and kaleidoscope.

1. Choose Handles and drag the center onto your design. Turn an axis with its handle. Shift snaps the angle in 15° steps.
2. Set the sector count where available. Enable Preview copies to check the repetition before making a mark.

### Draw and erase

Choose Draw. Brush and Eraser create real copies on pixel and vector artwork. The preview example and axis overlay stay out of exports.

1. Draw a short stroke in one sector. Use Cmd/Ctrl+Z to undo it and its copies together.
2. Toggle Axes to hide the construction. Press Shift+R to switch symmetry itself on or off. Save the project to keep the setup.

> [!TIP]
> Tap the copy count to pause symmetry for a catchlight, then tap Paused to resume. Hiding the axes alone keeps the copies active.

[Back to chapter contents](#in-this-chapter)
