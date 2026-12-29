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

### Start a project

On first launch, choose one storage folder in Home → Settings. Choose folder… lets you pick a drive. Use Documents keeps the library in Documents.

1. In Projects, choose New folder and name it Ball studies. Choose New project and check that Save in shows Ball studies.
2. Choose Traditional for the drawing timeline with Auto key off. Keyframing opens Motion with Auto key on. You can switch later.
3. If you have created shots before, Reuse offers up to eight recent setups. It restores camera dimensions, frame rate, duration, background and workflow. For an expanded canvas, confirm the restored margins.

### Set the shot length

A frame is one instant in time. A drawing can stay on screen for several frames. That span is called a hold.

1. Name the shot, set 1920 × 1080 at 12 fps and choose 36 frames for three seconds. Create the project. Pluto saves it in Ball studies.
2. Select Ink in Layers. Press B and draw a ball near the left side of the canvas. The first drawing holds through the shot.

### Draw a change

Make a new drawing where the action changes. The amber line marks the frame you are editing.

1. Click frame 7 on the timeline ruler and press A for a blank drawing. Press O to see the first pose faintly.
2. Draw the ball farther right. Press Space to play and again to pause. The ball changes position after half a second.
3. Choose File → Save project. To share a movie, choose File → Export MP4. Use File → Export editable project… to share an editable copy.

### Keep earlier versions

Save the project first. File → Project versions lists dated snapshots saved locally on this computer. Automatic snapshots are separate from crash recovery.

1. Set the interval in minutes and choose how many versions to keep. Off disables automatic capture. Save version takes a snapshot immediately.
2. Select a snapshot and choose Open copy. Save the restored project in a new location to keep the original intact. Copy important files to another drive for protection against disk failure.

> [!TIP]
> Try splitting a hold with S. You can correct the later frames without redrawing the first pose.

**Practice** · [Animate your first glint](../university/animation.md#animate-your-first-glint)

[Back to chapter contents](#in-this-chapter)

## Open, save and recover

Set up a project library on any drive, find recent shots on Home, organize virtual folders, import a copy and recover unsaved edits.

Shortcut `⌘ / Ctrl + Shift + O` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/projects)

![Pluto editor · Open, save and recover](../../website/media/ui/docs/releases/1.38.1/projects.webp)

### Choose a library folder

Pluto opens Home → Settings on first use. Pick a storage location once. From the editor, click the Pluto logo or choose File → Home. Back to editor resumes your current shot.

1. Select Choose folder… and pick a writable folder on your computer or an external drive. Use Documents is a shortcut to your Documents folder.
2. In Projects, choose New folder and call it Opening. Repeat inside Opening to add a subfolder. Choose New project, check Save in and name your shot.
3. Recent lists the last projects you opened or saved, including earlier shortcuts. Search by name and switch between grid and list views.

### Move a project or folder

The folders under Projects exist inside Pluto. Moving a shot changes its place in the library while the artwork stays in place on disk.

1. In the ••• menu on a project or folder, choose Move to folder… and select a destination. Choose Projects for the top level. Tap Move.
2. To change a folder name, choose Rename… or press F2. The shots inside stay together.
3. To remove a folder, move its projects and subfolders elsewhere first. Then choose Delete empty folder… and confirm.

### Rename or remove a project

In Recent or Projects, right-click the project or tap •••. For an active saved project, choose Close and rename and resolve any unsaved edits. Close the project before moving it to Trash.

1. Choose Rename… or press F2. Enter a new title. The library keeps the same project package.
2. Choose Remove from Recent to clear just the shortcut. You can still find a library project in Projects.
3. Choose Move to Trash… or press Delete to remove the entire project. Check the name and location before confirming. If the drive lacks Trash support, Pluto leaves the project in place.

### Import a copy or open the original

A standalone Pluto project is a folder ending in .celproj. If you downloaded a sample ZIP, unzip it first. Select the whole .celproj folder when prompted.

1. To bring in a collection, open a destination in Projects and choose Import folder…. Select the source, review the count and confirm. Pluto recreates subfolders containing projects. Cancel between copies and run it again to skip unchanged originals.
2. To practice on an independent copy, choose Import copy… in Projects. Select the package, then choose a name and virtual folder. Pluto opens the copy and leaves the source untouched.
3. To work on the original, use Open project… on Home or File → Open folder… in the editor. Saving updates that external project.
4. Choose File → Save as… to branch from the open project. Enter a name and choose a folder in Save in. You continue editing the copy.

### Export an editable project

Choose File → Export editable project… to share one standalone .celproj. The current shot stays open.

1. Choose an unused name and location. Keep the manifest and artwork together by sending the entire exported folder.
2. Press Cmd/Ctrl+S to save the open project too. Check for Saved next to the project name before closing.
3. Large projects can contain up to 4,320 distinct image tiles and reference images. Identical tiles count once. Pluto uses a newer project format above 2,048 objects. If you share work with someone on an earlier build, keep a separate copy before expanding the project.

### Check a project and set its Home thumbnail

Move the playhead to the frame you want and choose File → Project information. Compare the stage and camera sizes, shot and project durations, library counts and saved storage.

1. For a saved project, use the current frame as its Home thumbnail. The cover stays pinned across saves. Choose Restore automatic thumbnail to let Pluto choose again.
2. Check Preview RAM and click Clear previews to release the canvas preview cache. Pluto rebuilds previews as you draw or play. Saved media, recovery copies, versions and Undo history remain intact.

### Switch libraries or move to another drive

The Pluto Library folder holds editable .celproj packages and a SQLite database called catalog.sqlite3. This catalog stores project metadata, virtual folders, thumbnails, pinned covers and recent activity.

1. Use Home → Settings → Switch library… to select a different storage folder. Existing projects stay on their original drive. If a drive disconnects, reconnect it to resume work.
2. To transfer a library, quit Pluto and copy the entire Pluto Library folder to the new drive. Open Pluto and choose the folder that contains Pluto Library. Check the projects and covers before retiring the original.
3. Workspace settings, brushes, recovery copies and version history stay with the local user profile.

### Recover a session

Pluto checks for changes every 30 seconds between strokes. You can keep drawing while it writes a recovery copy in the background. Backed up means the local copy includes the current edit. If you add a stroke during a backup, the status stays Unsaved until a later backup or save includes it. Saved confirms that Pluto wrote the named project.

1. After an interruption, choose Recovery on Home and open the copy of your shot.
2. In the version list, check the scene and date. Open copy starts an unsaved project. Check the latest drawing and choose File → Save as to save it separately. If another writer changed the original, keep both versions.

### Share with an earlier Pluto build

Choose File → Export compatibility copy to render the active scene as a separate project for an older editor.

1. Keep the original project for further edits. The copy contains flat rendered drawings and a mono mix. Individual effects, layer controls, rigs and animation keys remain in the original.
2. Open the copy in the destination editor. Check the frame rate, first and last poses and audio timing before sharing it.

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

### Customize appearance

Open View → Workspace and click the palette icon. Choose Light workspace for a pale timeline, layer list, drawing controls, inspectors and menus. Switching the workspace colors leaves the artwork and exported scene colors unchanged.

1. Adjust Symbol context to dim the enclosing artwork while editing a source. Adjust Outside camera or turn off darkening while editing. Playback still shows the camera output.
2. Choose drawing thumbnails, linked onion opacity and looping references. Save a named layout to reuse these settings.

### Save keyframing preferences

Open View → Workspace, click the palette icon and choose Keyframing preferences. These settings follow the active workspace on this computer.

1. Auto key starts animation when you edit a static value. Anchor first keeps the original value on the first frame. The matching buttons in Motion stay in sync.
2. Enable Anchor manually inserted Motion keys to keep the original value when you add the first key with a diamond, Key pose or a timeline double-click.
3. Choose Show all layers or Only keyed properties to narrow the timeline. The two timeline filters update these settings too.
4. Turn off Always show layer summary rows to hide the summary on a single unkeyed layer. Summaries stay visible for keyed layers, effects and filtered properties. Use Only properties of the selected effect to isolate its lanes and summary keys.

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

Right-click a tool and choose Edit shortcut, or open View → Keyboard shortcuts. Shortcut assignments follow you across saved layouts on this device.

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

Tap Fit to keep the current rotation and mirrors. Hold Fit to peek at the stage and release to return. Use Back to view after a tap. Auto fit adjusts as you open and close panels.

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
3. Apply the change. It extends every scene while preserving the scale of existing artwork. If prompted, choose a name and library folder for a copy.

### Remove space from the canvas

Cropping removes raster pixels outside the bounds in every scene before animation and effects. A later pose can lose artwork that moved in from outside. Undo restores the original canvas.

1. Choose Camera → Crop canvas. Drag an edge inward, type an inset or set a smaller width and height. Choose a placement to distribute the cut.
2. Keep part of the resting camera inside the new bounds. That part becomes the output. Turn on Show camera travel and choose a scene to check the camera bounds before choosing Crop all scenes. Shots longer than 4,096 frames use samples plus camera keys.
3. Use Background → Infinite background to fill beyond the canvas when the camera crosses an edge. Turn it off for transparency there. Inside a symbol source, turn off Include in symbols to hide the working background in placed instances.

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
2. In Arrange, drag an image into place. Use the opacity slider along its edge and tap Lock to draw through it. Unlock from the board. Pull a corner to resize it or the round handle to rotate it.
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
