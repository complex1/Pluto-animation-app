# Pluto project library

**Pluto 1.38.1** · [Choose storage](#choose-storage-once) · [Import a collection](#bring-in-existing-work) · [Organize projects](#work-in-projects)

Choose one folder for Pluto to manage. You can then organize scenes and shots inside the app. Each project stays editable as a `.celproj` package.

## Choose storage once

Open **Home → Settings → Choose folder…**. Pick a writable folder on your Mac or an external drive, or choose **Use Documents**. Pluto remembers the location on this computer. If the drive is disconnected, reconnect it and refresh Home. Pluto keeps your selection and won't create a replacement library on a different drive.

![Choose one location for the library in Pluto Settings](releases/1.38.1/choose-library.png)

## Work in Projects

- **New folder** opens the folder you create. Use it again for a subfolder. Use the breadcrumbs to go back up.
- **New project** starts in the folder you're viewing. From Recent or the editor it starts at the top of Projects. **Save in** lets you choose another virtual folder.
- Use **… → Move to folder…** on a project or folder. Nested contents follow their parent. Folder moves and renames update the catalog only.
- **Rename…** on a project updates its title in the catalog and its own manifest. The underlying package stays put. If the project is open, Pluto offers to close it first.
- **Remove from Recent** leaves the project in Projects. **Move to Trash…** moves the actual package to the system Trash after confirmation. You can delete only empty virtual folders.
- **File → Save as…** creates an independent project in your library and continues working on the copy. **File → Export editable project…** writes a separate, portable `.celproj` and keeps the current project open.

![Virtual folders and projects in Pluto Home](releases/1.38.1/projects.png)

## Bring in existing work

Open the destination in **Projects**, choose **Import folder…** and select the folder containing the old projects. Review the count and destination, then tap **Import**. A source such as `Animation/Season 1/Shot.celproj` becomes **Season 1 / Shot** under the destination when you choose `Animation`. Empty directories, linked folders, managed storage and version snapshots are skipped.

Pluto creates editable copies of the latest saved revisions. It leaves the original packages and their history untouched. A nested package saved inside another package appears in a separate **(nested)** folder. Names already in use get a suffix. Repeating a scan of the same location skips unchanged projects, even after moving the copies inside Pluto. A changed original imports as another copy.

You can cancel between projects and run the import again. Completed copies remain available. Check the results for projects that were locked, damaged or needed recovery. Open those separately and save a healthy copy before trying again.

**Projects → Import copy…** lets you pick an existing `.celproj` package, give the new copy a title, and choose a virtual folder. Pluto opens the new project with its own identity. The original and its history stay where they are.

**Open project…** opens an existing package in place. Saving a regular external project updates that external file. Existing Recent entries remain available. Selecting a storage location does not scan unrelated files or move older projects into the library.

## Switch drives or back up a library

**Settings → Switch library…** opens or creates a separate library at the selected location. To move the same library, quit Pluto, copy the entire **Pluto Library** folder to the other drive, then choose its **parent** in Settings. Verify your folders and open a project on the new drive before making changes to the old copy.

The chosen location contains one **Pluto Library** directory. Inside it, `catalog.sqlite3` holds the folder tree, project titles, dimensions, timing, recent activity and thumbnails. The **Projects** directory holds the editable `.celproj` packages in a flat collection with stable identifiers. Each package retains its own manifest, embedded objects and any previous revision. Exporting an individual project doesn't require sending the catalog.

If the catalog is missing, explicitly selecting the location again indexes readable managed packages at the top of Projects. Restore a complete backup to recover the original folder hierarchy, recent activity and pinned covers. Pluto will not silently replace a damaged database. Back up the entire library with Pluto closed.

Workspace settings, brushes, local recovery and version history, and the Recent list for external projects remain on the computer. Keep a separate backup of external projects and any local data you need.
