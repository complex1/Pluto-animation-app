<!-- Generated from website/data by node tools/handbook.cjs -->

# Essentials

[Artist handbook](../README.md) · [Tool reference](../README.md#tool-reference) · [Pluto University](../README.md#pluto-university) · [Setup](../SETUP.md)

## In this chapter

- [Your first animation](#your-first-animation)
- [Open, save and recover](#open-save-and-recover)
- [Workspace and drawers](#workspace-and-drawers)
- [Keyboard shortcuts](#keyboard-shortcuts)
- [Pan, zoom and rotate](#pan-zoom-and-rotate)
- [Canvas and camera size](#canvas-and-camera-size)
- [Reference boards](#reference-boards)

## Your first animation

Draw two poses, preview the change and save your first scene.

Shortcut `⌘ / Ctrl + N` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/getting-started)

![Pluto editor · Your first animation](../../website/media/ui/docs/p7.4/tracks.webp)

### Set the shot length

A frame is one instant in time. A drawing can stay on screen for several frames. That span is called a hold.

1. On Home, choose Projects and open the folder where you want to save your shot. Use New folder to create one if needed.
2. Choose New project. Name the shot, set 1920 × 1080 at 12 fps and choose 36 frames for three seconds. Pluto saves the new project in the current folder.
3. Select Ink in Layers. Press B and draw a ball near the left side of the canvas. The first drawing holds through the shot.

### Draw a change

Make a new drawing where the action changes. The amber line marks the frame you are editing.

1. Click frame 7 on the timeline ruler and press A for a blank drawing. Press O to see the first pose faintly.
2. Draw the ball farther right. Press Space to play and again to pause. The ball changes position after half a second.
3. Choose File → Save project. Keep the whole .celproj folder together. To share a movie, choose File → Export MP4.

> [!TIP]
> Try splitting a hold with S. You can correct the later frames without redrawing the first pose.

**Practice** · [Animate your first glint](../university/animation.md#animate-your-first-glint)

[Back to chapter contents](#in-this-chapter)

## Open, save and recover

Find recent work on Home, organize shots into folders, open samples and recover unsaved edits.

Shortcut `⌘ / Ctrl + Shift + O` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/projects)

![Pluto editor · Open, save and recover](../../website/media/ui/docs/home/recent.webp)

### Find a project on Home

Pluto opens on Home. From the editor, click the Pluto logo or choose File → Home. Choose Back to editor to resume the current shot with your edits intact.

1. Recent shows your most recently opened or saved project first. Pluto keeps thumbnails for the latest 64 projects. Search by name or switch between grid and list views to find a shot.
2. Choose Projects to browse your project folder. Open a subfolder to see the shots inside.
3. For a project elsewhere on your computer, choose Open project… on Home and select the entire .celproj folder.

### Choose where new shots go

Your project folder starts in Documents. Choose Change folder… on Home or in Settings to pick another location. Existing work stays where it is. If you disconnect a drive, Pluto remembers your choice. Reconnect it or choose another folder before creating a project.

1. In Projects, choose New folder and name it after a sequence, such as Opening. Pluto opens the new folder. Repeat to add another level if needed.
2. Choose New project and name your shot. Pluto saves it immediately in the folder you are viewing.
3. If you start a new project from Recent or the editor, Pluto saves it directly in your project folder.

### Start with a sample

A Pluto project is a folder ending in .celproj. Its manifest and artwork belong together.

1. Try the built-in demo on Home, or extract a downloaded ZIP and choose Open project… to select the .celproj folder. In the editor, use File → Open folder.
2. Choose File → Save as and give your working copy a new name. Make changes there to keep the sample intact.
3. Press Cmd/Ctrl+S. Check for Saved next to the project name before closing.
4. Large projects can contain up to 4,320 distinct image tiles and reference images. Identical tiles count once. Pluto uses a newer project format above 2,048 objects. If you share work with someone on an earlier build, keep a separate copy before expanding the project.

### Recover a session

Pluto checks for changes every 30 seconds between strokes. You can keep drawing while it writes a recovery copy in the background. Backed up means the local copy includes the current edit. If you add a stroke during a backup, the status stays Unsaved until a later backup or save includes it. Saved confirms that Pluto wrote the named project.

1. After an interruption, choose Recovery on Home and open the copy of your shot.
2. Check the latest drawing and choose File → Save as to save it separately. If another writer changed the original, keep both versions.

> [!TIP]
> A save does not preserve undo history, the playhead or a temporary pixel selection. Save a separate version before a major edit.

[Back to chapter contents](#in-this-chapter)

## Workspace and drawers

Arrange the canvas, tools, timeline and inspector for the hand you draw with.

Shortcut `⌘ / Ctrl + ,` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/workspace)

![Pluto editor · Workspace and drawers](../../website/media/ui/docs/p7.9/workspace.webp)

### Arrange the panels

The inspector keeps the brush selector and layer list together. The vertical strip along its inner edge opens one drawer at a time.

1. Open View → Workspace. Try Drawing, Animation or Left-handed, then adjust the inspector width and timeline height.
2. Choose Customize tools to reorder or hide drawing tools. Press + to save a named layout on this device.
3. Click a drawer icon to open it. Click another icon to switch drawers or click the active icon again to close it.

### Give the canvas more room

An open drawer can cover the edge of the drawing. Pin it to reserve its own space, then use Auto fit in Navigator.

1. Pin Effects and choose the pen to paint with the effect controls visible. Unpin to use the effect handles again.
2. Use Tab for the inspector, T for the timeline or F for a canvas-only view. Press the same key to return.
3. Choose View → Restore standard layout to bring back hidden controls.

> [!TIP]
> Apply or cancel a pixel transform before leaving that tool. Switching tools discards an unfinished transform.

[Back to chapter contents](#in-this-chapter)

## Keyboard shortcuts

Assign your own keys and check what each shortcut already does.

Shortcut `⌘ + ⌥ + K / Ctrl + Alt + K` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/shortcuts)

![Pluto editor · Keyboard shortcuts](../../website/media/ui/docs/p7.9/shortcuts.webp)

### Assign a command

Open View → Keyboard shortcuts. Shortcut assignments follow you across saved layouts on this device.

1. Search for a command name such as Brush or enter a key to see its current assignment.
2. Select the keycap and press the combination you want. Review any conflicting command before transferring its shortcut.
3. Test the shortcut with the canvas focused. A number field or text editor can receive keystrokes while you are typing.

### Review changes

Use Modified to narrow the list to your own assignments.

1. Reset one command if a new shortcut feels awkward. Reset the whole list only when you want every default binding back.

> [!TIP]
> The guides use default shortcuts. On Windows, Ctrl usually replaces Cmd and Alt replaces Option.

[Back to chapter contents](#in-this-chapter)

## Pan, zoom and rotate

Move around large drawings with a mouse or pen while keeping the shot in sight.

Shortcut `N` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/navigator)

![Pluto editor · Pan, zoom and rotate](../../website/media/ui/docs/p7.10/navigator-rotate.webp)

### Move the view

Open View → Navigator. Its blue outline shows which part of the artwork fits on your screen.

1. Click the miniature to center that area. Drag the blue outline to pan, or press H and drag on the main canvas.
2. Scroll to zoom. Use the sliders or type a percentage and angle for precise framing. Click 1:1 to inspect pixels at 100%.
3. Use Q and R to rotate, M to mirror horizontally and Shift+M to mirror vertically. These changes affect only your working view.

### Keep your place

Fit once keeps the current rotation and mirrors. Auto fit adjusts as you open and close panels.

1. Press C to center the artwork or 0 to reset the view. Drag Navigator by its title and resize it from a lower corner.
2. Collapse the panel with its chevron or press N to hide it. Save its placement in View → Workspace.

> [!TIP]
> Flip the view while checking a pose for balance. Press J to check what the camera will actually export.

**Practice** · [Sketch from a floating reference](../university/drawing.md#sketch-from-a-floating-reference)

[Back to chapter contents](#in-this-chapter)

## Canvas and camera size

Make room for a pan, a long background or artwork that begins outside the shot.

Shortcut `⌘ / Ctrl + Shift + C` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/canvas)

![Pluto editor · Canvas and camera size](../../website/media/ui/docs/p6.10/canvas-size.webp)

### Choose the frame

The camera rectangle sets the output dimensions. The drawing canvas can extend beyond it.

1. In a new project, set the camera size and enable Start with a larger drawing canvas. In an existing project, choose Camera → Extend canvas.
2. Drag the blue handles or enter dimensions. Add pixels to a specific side to leave room for an entrance. The amber outline shows the camera at the playhead.
3. Apply the change. It extends every scene while preserving the scale of existing artwork. Save to a new folder if prompted.

### Check the crop

The Alpine crossing sample uses a 3072 × 720 canvas behind a 1280 × 720 camera.

1. Press Shift+C to add or select a camera. Position it over the first view and animate its movement across the wide background.
2. Toggle J to compare the drawing canvas and camera preview. Playback and export use the camera view.

> [!TIP]
> Each camera dimension can reach 4096 px. Canvas dimensions can reach 16384 px, with a total limit of 33,554,432 pixels.

**Practice** · [Pan across a wide landscape](../university/animation.md#pan-across-a-wide-landscape)

[Back to chapter contents](#in-this-chapter)

## Reference boards

Float model sheets and color studies above the artwork, then draw through them.

Shortcut `Shift + I` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/references)

![Pluto editor · Reference boards](../../website/media/ui/docs/p7.8/board.webp)

### Build a board

Open View → Reference boards. The first image creates a board. The project stores the boards and their embedded images.

1. Drop an image, choose Add images or paste with Cmd/Ctrl+V. Use the camera button to capture a clean copy of the current frame.
2. In Arrange, drag an image into place. Pull a corner to resize it or the round handle to rotate it.
3. Scroll over the image to zoom into the reference. Hold Option/Alt and drag to pan its crop.

### Paint from a reference

Switch to Draw so a stroke over an image reaches your artwork.

1. Use the top grip to reposition a floating image or lock it. Close the drawer to leave the references visible.
2. Use the eyedropper beside Draw to sample the original reference color, even when its display opacity is low.
3. Press Shift+Z to hide or restore all references. Playback, camera preview and exported frames omit them.

> [!TIP]
> Keep shape studies and color studies on separate boards so you can switch tasks without rearranging the canvas.

**Practice** · [Sketch from a floating reference](../university/drawing.md#sketch-from-a-floating-reference)

[Back to chapter contents](#in-this-chapter)
