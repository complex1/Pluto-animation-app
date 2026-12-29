<!-- Generated from website/data by node tools/handbook.cjs -->

# Layers

[Artist handbook](../README.md) · [Tool reference](../README.md#tool-reference) · [Pluto University](../README.md#pluto-university) · [Setup](../SETUP.md)

## In this chapter

- [Timeline and artwork layers](#timeline-and-artwork-layers)
- [Layer groups](#layer-groups)
- [Blending and opacity](#blending-and-opacity)
- [Masks and clipping](#masks-and-clipping)
- [Pixel transform](#pixel-transform)
- [Cut, copy and paste pixels](#cut-copy-and-paste-pixels)

## Timeline and artwork layers

Choose between a whole scene track and a layer inside one drawing.

Shortcut `⌘ / Ctrl + F` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/layers)

![Pluto editor · Timeline and artwork layers](../../website/media/ui/docs/p8.4/layers-1.webp)

### Choose the right level

Timeline lists scene rows across time. Artwork shows the parts of the current drawing. Painted layers, editable paths, text, symbols and groups share one hold. A scene can have up to 128 timeline rows and each drawing can have up to 128 artwork rows. Groups count toward the limit.

1. Move the playhead to a drawing. Select its row under Timeline, then switch to Artwork to edit one component.
2. Click + to add a layer above the selection, or use the duplicate icon to make a copy. Double-click its name or press F2 to rename it.
3. Use eyes for visibility and locks to protect artwork. Check parent locks when an edit is unavailable.

### Find and move artwork

Press Cmd/Ctrl+F to search the current list. Return selects the first match. Escape clears the filter.

1. Clear the search, then drag a row or use the arrows to change its order. Select several siblings with Shift or Cmd/Ctrl.
2. Use the three-dot menu to copy layers and paste them above another layer in the same tab.
3. In Pluto Live, right-click a row or open the three-dot menu. Merge down combines the selection with the next layer under the same parent. Rasterize turns editable content into pixel drawings. Timeline operations cover the animation. Artwork operations affect the current drawing, including its held frames.
4. Check the result before saving. Undo restores the original layers. Hover over disabled commands to see which lock, mask or dependency needs attention.

### Mix sources in one drawing

Extend the hold to cover the animation. A drawing can contain different source types without an extra timeline row.

1. In Layers → Artwork, select a part or open group. Use + for paint. Open the three-dot menu for Add vector paths, Add text or Place symbol. The symbol submenu lists existing sources.
2. Select text or a vector and choose Edit artwork. You can also draw with the brush on a vector child. Choose Edit symbol to change a shared source wherever it appears.
3. Return to Timeline before adding a title or vector that needs its own exposure. When sharing a project with older builds, keep a copy before saving these additions.

### Animate an artwork group or a single part

Select a part or group in Artwork to show its own Motion and Effects controls. Circles along the exposure mark artwork keys.

1. In Artwork select a painted part, such as an arm. Press K, enable Auto key and Anchor first, move the playhead within this drawing and change its rotation.
2. Choose a different part, open Effects and key its blur. The keys belong to the selected part inside this hold. Switch back to Timeline to affect the complete row.
3. Select the artwork group and key its position or blur. The nested parts keep their own keys. Switch back to Timeline to animate the entire row.

> [!TIP]
> When paint appears on several frames at once, those frames may share a drawing. Split the hold before changing the artwork.

**Practice** · [Animate your first glint](../university/animation.md#animate-your-first-glint)

[Back to chapter contents](#in-this-chapter)

## Layer groups

Organize related artwork, move several rows together and control their shared visibility.

[Read online](https://complex1.github.io/Pluto-animation-app/#/docs/groups)

![Pluto editor · Layer groups](../../website/media/ui/docs/p8.1/layer-search.webp)

### Create a group

Group siblings that belong to the same parent. A scene group can carry a shared transform or effect. An artwork group lives inside one drawing.

1. Select sibling layers in Layers. Open Group and move layers and choose Group selected siblings.
2. Rename the group and use the disclosure arrow to collapse or expand it. Add a layer while the group is expanded to place it inside.
3. Drag a row onto the middle of the group or use Move into group above or below. Use Move out of group to move it one level up.

### Inspect the composite

A group’s visibility and lock affect its children. Pass through lets the children interact with the underlying scene.

1. Toggle the group eye to check all its children at once. Set group opacity to fade them together.
2. In Pluto Live, right-click a group and choose Transform group to move, scale or rotate it with its children intact. A timeline group moves across all frames. Rasterize group replaces its layers with pixel drawings.
3. Check for masks, effects and motion before choosing Ungroup. An image filter isolates a pass-through group during rendering.

### Make a raster copy

In Timeline select visible top-level rows or groups. You can leave rows in between unselected. Pluto makes separate copies where needed to keep the stacking order intact.

1. Open the layer menu and choose Rasterize selection to new layer. Choose Merge all visible to new layer for the whole visible stack.
2. Include the clipping base and dependent layers when needed. Check the result where unselected layers overlap. Some blends and masks require the complete stack.
3. The original picture is hidden. An audible symbol can remain linked at 0% opacity to play its soundtrack. Listen before deleting or muting the source. Undo restores the original layers.

> [!TIP]
> For coordinated movement without changing the layer order, use a transform parent. A group also changes how the layers composite.

[Back to chapter contents](#in-this-chapter)

## Blending and opacity

Preview a blend mode and adjust transparency on one or several layers.

[Read online](https://complex1.github.io/Pluto-animation-app/#/docs/blend-modes)

![Pluto editor · Blending and opacity](../../website/media/ui/docs/p8.1/layers.webp)

### Preview the blend

Select a layer and open Blend. Hover over a mode to see it against the layers below. Click to apply or press Escape to dismiss.

1. Use Multiply for shadows that darken the colors beneath. Try Screen on a light texture to lift the highlights.
2. Drag Opacity to blend the result. Click the percentage, enter a number from 0 to 100 and press Return. Escape cancels an unfinished edit.

### Fade a layer or one part

In Layers, choose Timeline for the entire row or Artwork for a part inside the current drawing. A change to Opacity stays constant until you add the first key.

1. At the start of the fade, set Opacity to 100% and click the diamond beside it.
2. Move the playhead to the end of the fade and drag Opacity to 0%. Pluto adds the second key automatically. Scrub back to preview the fade.
3. Click the filled diamond to remove a key. If the control is unavailable on a repeated frame, return to its source frame. Keep artwork keys within the drawing’s exposure.

### Match multiple layers

Select several sibling rows. Mixed indicates different blend modes. A dash can mean their opacity values differ.

1. Choose a shared mode or value. Undo once to roll back a single slider drag.
2. Enable Lock alpha for the timeline layer or artwork when repainting an existing silhouette. Disable it before painting into transparent areas.

> [!TIP]
> In Moon tide, try Screen at 85% on Bioluminescence. Compare it with Normal at the same opacity to isolate the effect of blending.

[Back to chapter contents](#in-this-chapter)

## Masks and clipping

Restrict artwork to a silhouette while keeping the source paint editable.

[Read online](https://complex1.github.io/Pluto-animation-app/#/docs/masks)

![Pluto editor · Masks and clipping](../../website/media/ui/docs/p8.4/drawer-masks.webp)

### Clip to a painted base

Place the content immediately above the shape you want it to follow. Both should be siblings in the same layer scope.

1. Select the upper layer and open Masks. Enable Clip to layer below. The drawer previews the mask silhouette.
2. Choose Show to include the source paint in the image or Hide to keep only its transparency as the mask. Invert reveals the opposite area and hides the source.
3. Check the stack after reordering. Consecutive clipped siblings can share the same painted base.

### Build a mask from a selection

Select an unlocked pixel artwork layer. Use V or the wand to mark the region you want to keep.

1. Choose From selection in Masks. Edit the resulting artwork mask to refine the boundary.
2. Turn off clipping on a single row to detach it. Release mask detaches every row using that mask and keeps the mask artwork.

> [!TIP]
> In Golden hour, inspect Window beneath Flight and Alpine dusk. Both use the same circular opening. Hiding its artwork preserves the cutout.

[Back to chapter contents](#in-this-chapter)

## Pixel transform

Move, rotate, skew or change the perspective of pixels within a held drawing.

Shortcut `⌘ / Ctrl + T` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/transform)

![Pluto editor · Pixel transform](../../website/media/ui/docs/releases/1.38.1/onion-transform.webp)

### Position the artwork

Make a pixel selection to limit the edit or leave it empty for the entire active artwork layer. Press Cmd/Ctrl+T and check the drawing’s frame span in the drawer.

1. Press Cmd/Ctrl+T again or choose Select all ink to replace the selection with the occupied pixels of this artwork. Choose Animate to switch to Motion.
2. Turn on onion skin in the timeline to line up a pose. As you move or resize the selected drawing, the neighboring drawings stay fixed. Use Apply below the box to keep the change or Cancel to discard it.
3. Drag inside the box to move. Drag the crosshair to reposition the pivot or the blue dot to rotate. Enter exact values in the drawer.
4. Normal preserves the current proportions. Free lets you pull a side or set width and height independently.
5. Skew slides an edge using its diamond. Perspective moves one corner at a time. Keep the corners from crossing.

### Commit the result

Combine modes on a single preview. The magnet uses visible pixels after effects, masks and deformation. Dashed guides show edge and center alignment. The moving outline is measured when the drag begins.

1. Use Bilinear for smooth edges or Nearest for hard pixel boundaries. Check the canvas edges because pixels beyond them are trimmed on Apply.
2. Use Undo and Redo to step through moves, rotation, scale, skew and perspective changes without leaving Transform. Undo stops at the starting pose. Apply saves one project edit and Cancel discards the preview.
3. Press Escape during a drag to restore the previous pose. Reset restores the initial shape. In Pluto Live, click Apply or Cancel below the bounding box. Return applies the change and Escape discards the preview when the pointer is idle.
4. Choose Transform group for a timeline group. Perspective works across the stage even with a moving camera or an extended canvas. It needs a free effect slot and a valid four-corner mapping.

> [!TIP]
> When changing layers, frames or tools with a pending transform, choose Apply, Discard or Stay. Stay keeps the current selection and preview.

[Back to chapter contents](#in-this-chapter)

## Cut, copy and paste pixels

Move part of a drawing to another artwork layer or merge a copy into existing paint.

[Read online](https://complex1.github.io/Pluto-animation-app/#/docs/pixel-clipboard)

![Pluto editor · Cut, copy and paste pixels](../../website/media/ui/docs/p6.1/lasso.webp)

### Copy a region

Focus the canvas on an unlocked painted drawing. A pixel selection limits the affected region.

1. Use the lasso or wand. Press Cmd/Ctrl+C to copy or Cmd/Ctrl+X to remove the selected paint and copy it.
2. Choose the destination and press Cmd/Ctrl+V to paste as new artwork. Pasting on an empty frame creates a drawing.

### Merge or clear

The pixel, layer and timeline drawing clipboards are separate within the editor.

1. Use Cmd/Ctrl+Shift+V to merge into the active artwork. Paste as a separate layer first when you need independent positioning.
2. Backspace or Delete with selected pixels clears the region while preserving the clipboard. Use Cmd/Ctrl+D to deselect.

> [!TIP]
> Check that the canvas has focus before pressing Backspace. With no pixel selection the shortcut can delete the drawing.

[Back to chapter contents](#in-this-chapter)
