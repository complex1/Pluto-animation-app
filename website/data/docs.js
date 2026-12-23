// Pluto source build tool reference. Screenshots are addressed by their original project paths.
window.PLUTO_DOCS = [
  {
    "id": "getting-started",
    "title": "Your first animation",
    "category": "Essentials",
    "summary": "Draw two poses, preview the change and save your first scene.",
    "shortcut": "⌘ / Ctrl + N",
    "image": "docs/p7.4/tracks.png",
    "sections": [
      {
        "heading": "Set the shot length",
        "body": "A frame is one instant in time. A drawing can stay on screen for several frames. That span is called a hold.",
        "steps": [
          "On Home, choose Projects and open the folder where you want to save your shot. Use New folder to create one if needed.",
          "Choose New project. Name the shot, set 1920 × 1080 at 12 fps and choose 36 frames for three seconds. Pluto saves the new project in the current folder.",
          "Select Ink in Layers. Press B and draw a ball near the left side of the canvas. The first drawing holds through the shot."
        ]
      },
      {
        "heading": "Draw a change",
        "body": "Make a new drawing where the action changes. The amber line marks the frame you are editing.",
        "steps": [
          "Click frame 7 on the timeline ruler and press A for a blank drawing. Press O to see the first pose faintly.",
          "Draw the ball farther right. Press Space to play and again to pause. The ball changes position after half a second.",
          "Choose File → Save project. Keep the whole .celproj folder together. To share a movie, choose File → Export MP4."
        ]
      }
    ],
    "tip": "Try splitting a hold with S. You can correct the later frames without redrawing the first pose."
  },
  {
    "id": "projects",
    "title": "Open, save and recover",
    "category": "Essentials",
    "summary": "Find recent work on Home, organize shots into folders, open samples and recover unsaved edits.",
    "shortcut": "⌘ / Ctrl + Shift + O",
    "image": "docs/home/recent.png",
    "sections": [
      {
        "heading": "Find a project on Home",
        "body": "Pluto opens on Home. From the editor, click the Pluto logo or choose File → Home. Choose Back to editor to resume the current shot with your edits intact.",
        "steps": [
          "Recent shows your most recently opened or saved project first. Pluto keeps thumbnails for the latest 64 projects. Search by name or switch between grid and list views to find a shot.",
          "Choose Projects to browse your project folder. Open a subfolder to see the shots inside.",
          "For a project elsewhere on your computer, choose Open project… on Home and select the entire .celproj folder."
        ]
      },
      {
        "heading": "Choose where new shots go",
        "body": "Your project folder starts in Documents. Choose Change folder… on Home or in Settings to pick another location. Existing work stays where it is. If you disconnect a drive, Pluto remembers your choice. Reconnect it or choose another folder before creating a project.",
        "steps": [
          "In Projects, choose New folder and name it after a sequence, such as Opening. Pluto opens the new folder. Repeat to add another level if needed.",
          "Choose New project and name your shot. Pluto saves it immediately in the folder you are viewing.",
          "If you start a new project from Recent or the editor, Pluto saves it directly in your project folder."
        ]
      },
      {
        "heading": "Start with a sample",
        "body": "A Pluto project is a folder ending in .celproj. Its manifest and artwork belong together.",
        "steps": [
          "Try the built-in demo on Home, or extract a downloaded ZIP and choose Open project… to select the .celproj folder. In the editor, use File → Open folder.",
          "Choose File → Save as and give your working copy a new name. Make changes there to keep the sample intact.",
          "Press Cmd/Ctrl+S. Check for Saved next to the project name before closing.",
          "Large projects can contain up to 4,320 distinct image tiles and reference images. Identical tiles count once. Pluto uses a newer project format above 2,048 objects. If you share work with someone on an earlier build, keep a separate copy before expanding the project."
        ]
      },
      {
        "heading": "Recover a session",
        "body": "Pluto checks for changes every 30 seconds between strokes. You can keep drawing while it writes a recovery copy in the background. Backed up means the local copy includes the current edit. If you add a stroke during a backup, the status stays Unsaved until a later backup or save includes it. Saved confirms that Pluto wrote the named project.",
        "steps": [
          "After an interruption, choose Recovery on Home and open the copy of your shot.",
          "Check the latest drawing and choose File → Save as to save it separately. If another writer changed the original, keep both versions."
        ]
      }
    ],
    "tip": "A save does not preserve undo history, the playhead or a temporary pixel selection. Save a separate version before a major edit."
  },
  {
    "id": "workspace",
    "title": "Workspace and drawers",
    "category": "Essentials",
    "summary": "Arrange the canvas, tools, timeline and inspector for the hand you draw with.",
    "shortcut": "⌘ / Ctrl + ,",
    "image": "docs/p7.9/workspace.png",
    "sections": [
      {
        "heading": "Arrange the panels",
        "body": "The inspector keeps the brush selector and layer list together. The vertical strip along its inner edge opens one drawer at a time.",
        "steps": [
          "Open View → Workspace. Try Drawing, Animation or Left-handed, then adjust the inspector width and timeline height.",
          "Choose Customize tools to reorder or hide drawing tools. Press + to save a named layout on this device.",
          "Click a drawer icon to open it. Click another icon to switch drawers or click the active icon again to close it."
        ]
      },
      {
        "heading": "Give the canvas more room",
        "body": "An open drawer can cover the edge of the drawing. Pin it to reserve its own space, then use Auto fit in Navigator.",
        "steps": [
          "Pin Effects and choose the pen to paint with the effect controls visible. Unpin to use the effect handles again.",
          "Use Tab for the inspector, T for the timeline or F for a canvas-only view. Press the same key to return.",
          "Choose View → Restore standard layout to bring back hidden controls."
        ]
      }
    ],
    "tip": "Apply or cancel a pixel transform before leaving that tool. Switching tools discards an unfinished transform."
  },
  {
    "id": "shortcuts",
    "title": "Keyboard shortcuts",
    "category": "Essentials",
    "summary": "Assign your own keys and check what each shortcut already does.",
    "shortcut": "⌘ + ⌥ + K / Ctrl + Alt + K",
    "image": "docs/p7.9/shortcuts.png",
    "sections": [
      {
        "heading": "Assign a command",
        "body": "Open View → Keyboard shortcuts. Shortcut assignments follow you across saved layouts on this device.",
        "steps": [
          "Search for a command name such as Brush or enter a key to see its current assignment.",
          "Select the keycap and press the combination you want. Review any conflicting command before transferring its shortcut.",
          "Test the shortcut with the canvas focused. A number field or text editor can receive keystrokes while you are typing."
        ]
      },
      {
        "heading": "Review changes",
        "body": "Use Modified to narrow the list to your own assignments.",
        "steps": [
          "Reset one command if a new shortcut feels awkward. Reset the whole list only when you want every default binding back."
        ]
      }
    ],
    "tip": "The guides use default shortcuts. On Windows, Ctrl usually replaces Cmd and Alt replaces Option."
  },
  {
    "id": "navigator",
    "title": "Pan, zoom and rotate",
    "category": "Essentials",
    "summary": "Move around large drawings with a mouse or pen while keeping the shot in sight.",
    "shortcut": "N",
    "image": "docs/p7.10/navigator-rotate.png",
    "sections": [
      {
        "heading": "Move the view",
        "body": "Open View → Navigator. Its blue outline shows which part of the artwork fits on your screen.",
        "steps": [
          "Click the miniature to center that area. Drag the blue outline to pan, or press H and drag on the main canvas.",
          "Scroll to zoom. Use the sliders or type a percentage and angle for precise framing. Click 1:1 to inspect pixels at 100%.",
          "Use Q and R to rotate, M to mirror horizontally and Shift+M to mirror vertically. These changes affect only your working view."
        ]
      },
      {
        "heading": "Keep your place",
        "body": "Fit once keeps the current rotation and mirrors. Auto fit adjusts as you open and close panels.",
        "steps": [
          "Press C to center the artwork or 0 to reset the view. Drag Navigator by its title and resize it from a lower corner.",
          "Collapse the panel with its chevron or press N to hide it. Save its placement in View → Workspace."
        ]
      }
    ],
    "tip": "Flip the view while checking a pose for balance. Press J to check what the camera will actually export."
  },
  {
    "id": "canvas",
    "title": "Canvas and camera size",
    "category": "Essentials",
    "summary": "Make room for a pan, a long background or artwork that begins outside the shot.",
    "shortcut": "⌘ / Ctrl + Shift + C",
    "image": "docs/p6.10/canvas-size.png",
    "sections": [
      {
        "heading": "Choose the frame",
        "body": "The camera rectangle sets the output dimensions. The drawing canvas can extend beyond it.",
        "steps": [
          "In a new project, set the camera size and enable Start with a larger drawing canvas. In an existing project, choose Camera → Extend canvas.",
          "Drag the blue handles or enter dimensions. Add pixels to a specific side to leave room for an entrance. The amber outline shows the camera at the playhead.",
          "Apply the change. It extends every scene while preserving the scale of existing artwork. Save to a new folder if prompted."
        ]
      },
      {
        "heading": "Check the crop",
        "body": "The Alpine crossing sample uses a 3072 × 720 canvas behind a 1280 × 720 camera.",
        "steps": [
          "Press Shift+C to add or select a camera. Position it over the first view and animate its movement across the wide background.",
          "Toggle J to compare the drawing canvas and camera preview. Playback and export use the camera view."
        ]
      }
    ],
    "tip": "Each camera dimension can reach 4096 px. Canvas dimensions can reach 16384 px, with a total limit of 33,554,432 pixels."
  },
  {
    "id": "references",
    "title": "Reference boards",
    "category": "Essentials",
    "summary": "Float model sheets and color studies above the artwork, then draw through them.",
    "shortcut": "Shift + I",
    "image": "docs/p7.8/board.png",
    "sections": [
      {
        "heading": "Build a board",
        "body": "Open View → Reference boards. The first image creates a board. The project stores the boards and their embedded images.",
        "steps": [
          "Drop an image, choose Add images or paste with Cmd/Ctrl+V. Use the camera button to capture a clean copy of the current frame.",
          "In Arrange, drag an image into place. Pull a corner to resize it or the round handle to rotate it.",
          "Scroll over the image to zoom into the reference. Hold Option/Alt and drag to pan its crop."
        ]
      },
      {
        "heading": "Paint from a reference",
        "body": "Switch to Draw so a stroke over an image reaches your artwork.",
        "steps": [
          "Use the top grip to reposition a floating image or lock it. Close the drawer to leave the references visible.",
          "Use the eyedropper beside Draw to sample the original reference color, even when its display opacity is low.",
          "Press Shift+Z to hide or restore all references. Playback, camera preview and exported frames omit them."
        ]
      }
    ],
    "tip": "Keep shape studies and color studies on separate boards so you can switch tasks without rearranging the canvas."
  },
  {
    "id": "brush",
    "title": "Brush and stroke previews",
    "category": "Drawing",
    "summary": "Choose a brush by its stroke, then set the width, strength and smoothing for your line.",
    "shortcut": "B",
    "image": "docs/p8.4/brush-picker.png",
    "sections": [
      {
        "heading": "Pick a preset",
        "body": "The brush selector above Layers shows your current tip and a simulated preview. The width in its menu is the saved size for each preset.",
        "steps": [
          "Select an unlocked drawing on a pixel layer. Click the brush name, sample or arrow to open the list.",
          "Type a brush or folder name. Click a preview or move with the arrow keys and press Return. Escape keeps your previous brush.",
          "Press B to return to the brush after using another tool. Use [ and ] to change size."
        ]
      },
      {
        "heading": "Tune the stroke",
        "body": "Drag Strength to control ink coverage. Raise Smooth if small hand movements make an uneven line.",
        "steps": [
          "Open the wrench and type your own Max size in Brush Studio, up to 16,384 px. Set Min size to the same value for a fixed width. The Size slider and bracket keys stay within this brush’s range.",
          "Type an exact size beside the canvas slider. For large brushes, Brush Studio shows the preview and sketchpad at a reduced scale. The canvas uses the full size.",
          "Use Dynamics → Size to control how pressure changes each stamp. Save a new preset or update your brush, then apply it to keep the settings.",
          "For a stylus, choose Draw → Pressure curve to tune light and heavy contact. Compare a soft entrance and a firm finish on the same line.",
          "Try Draw → Blend in linear light when layering translucent colors. Hold Option/Alt to sample nearby paint and X to swap inks."
        ]
      }
    ],
    "tip": "Use a pixel drawing for grain and textured tips. On a vector layer the brush draws an editable path in solid ink."
  },
  {
    "id": "brush-studio",
    "title": "Brush Studio",
    "category": "Drawing",
    "summary": "Turn a sketch into a tip and add paper grain or a traveling texture.",
    "shortcut": "⌘ / Ctrl + B",
    "image": "docs/p6.3.1/sketchtip.png",
    "sections": [
      {
        "heading": "Create a stamp",
        "body": "Open the wrench beside the brush preview and choose + New brush. Give it a name so it is easy to find in the dropdown.",
        "steps": [
          "Draw a simple star on the Sketchpad. In Tip, choose Use sketch as tip. You can also load an image. White applies paint and black leaves gaps.",
          "Set Size to 60 px and Spacing to 115%. Clear the Sketchpad and drag a line to see separate stars.",
          "Select Follow stroke direction to turn the tip as you draw a curve. Try a lower spacing for a continuous ribbon."
        ]
      },
      {
        "heading": "Make a flat marker",
        "body": "In Pluto Live, select Rectangle under Tip or Dynamics → Shape. The tip is twice as wide as it is tall. You can use it for either stamp in a dual brush.",
        "steps": [
          "Try a size of 32 px and spacing of 3%. Draw a broad stroke, then set Angle to 90° to turn the tip sideways.",
          "Adjust Compression or Stretch in Dynamics → Shape to make the tip narrower or longer."
        ]
      },
      {
        "heading": "Match the surface",
        "body": "In Grain, capture a sketch or load an image. Depth sets how strongly the texture breaks up the paint.",
        "steps": [
          "Use Paper to anchor the pattern to the artwork, Stroke to carry the pattern from first contact or Stamp to repeat it inside each impression.",
          "Compare Scale, brightness and contrast on the Sketchpad. Click Save and apply to keep the brush across projects."
        ]
      }
    ],
    "tip": "When editing an existing preset, use Save as new followed by Apply to keep the original. Sketchpad strokes stay out of your artwork."
  },
  {
    "id": "brush-library",
    "title": "Brush library and packs",
    "category": "Drawing",
    "summary": "Import brushes, organize a collection and share texture settings.",
    "shortcut": "",
    "image": "docs/p6.6/library.png",
    "sections": [
      {
        "heading": "Bring in brushes",
        "body": "In Brush Studio, choose Import or drag a file onto the brush list. Pluto can load its native .celbrush and .celbrushes files and convert supported Photoshop ABR brushes.",
        "steps": [
          "Check which brushes you want to bring in and click Add brushes. Inspect the previews and try the new tips on the Sketchpad.",
          "Click Apply to keep the imported folder and activate your selected brush. Cancel discards pending library changes."
        ]
      },
      {
        "heading": "Organize and share",
        "body": "The full library has Favorites, Recent and custom folders. Search for a name, folder or property such as grain.",
        "steps": [
          "Click a star to mark a favorite. Use + beside the folder picker to create a folder, then Move to and drag your brushes into order.",
          "Choose Export for one preset or Export pack to share the filtered list. Textures travel with the brush. Share the ink colors separately as a .celpalette."
        ]
      }
    ],
    "tip": "Check an imported brush at two sizes before using it in a shot. ABR conversion can approximate settings from the original brush."
  },
  {
    "id": "input-monitor",
    "title": "Pen pressure and stroke replay",
    "category": "Drawing",
    "summary": "Inspect a recorded stroke, tune the pressure curve and replay a saved pen or mouse gesture.",
    "shortcut": "",
    "image": "",
    "sections": [
      {
        "heading": "Check the input",
        "body": "Click the Input monitor and stroke traces icon beneath Layers. Choose Brush and make one continuous stroke from light pressure to a firmer finish.",
        "steps": [
          "Check whether the monitor identifies a pen or mouse. Compare the pressure values with the thickness of the line.",
          "Choose Draw → Pressure curve. Lowering the exponent makes light marks thicker. Draw a fresh stroke to judge the change."
        ]
      },
      {
        "heading": "Save a test stroke",
        "body": "Replay stroke shows an isolated playback of the latest gesture. A trace stores samples and brush settings, including tip textures, colors and the variation seed.",
        "steps": [
          "Click Save trace and choose a JSON file. Click Load trace to open the recording for replay.",
          "Toggle Replay stroke off to return to drawing. Save the project separately to preserve the actual artwork."
        ]
      }
    ],
    "tip": "A wet brush samples paint beneath the stroke. Recreate the same starting surface when comparing a wet trace. Selections and symmetry copies belong to the artwork."
  },
  {
    "id": "brush-dynamics",
    "title": "Brush dynamics",
    "category": "Drawing",
    "summary": "Map pressure, tilt, speed and barrel rotation to changes in a stroke.",
    "shortcut": "",
    "image": "docs/p6.4/scatter.png",
    "sections": [
      {
        "heading": "Control the marks",
        "body": "Open Draw → Brush dynamics. Each dab is a single impression of the tip. Spacing controls how often impressions land along the stroke.",
        "steps": [
          "Start with Ink spray. Increase Count and Spread, then compare Radial with Across stroke. Try Tip → Spacing at 60% to see individual clusters.",
          "Select Chisel and adjust Compression and Stretch. Enable Follow stroke direction to turn the nib along the curve.",
          "Assign one input at a time to size, opacity, flow, scatter or shape. Draw a slow line and then a quick one on the Sketchpad."
        ]
      },
      {
        "heading": "Separate buildup from coverage",
        "body": "Flow changes how quickly paint accumulates where dabs overlap. Opacity limits the coverage of a single stroke.",
        "steps": [
          "Choose Soft mist. Circle one spot without lifting, then paint a second stroke there and compare the buildup.",
          "On the Color tab, vary Mix between the primary and secondary inks. Choose per-stroke variation for distinct lines or per-dab variation for a broken texture."
        ]
      }
    ],
    "tip": "Start with jitter at zero when testing pressure. Add random variation once the pressure response feels predictable."
  },
  {
    "id": "wet-mix",
    "title": "Wet Mix and Dual Brush",
    "category": "Drawing",
    "summary": "Carry pigment through existing paint or combine two brush tips for a more complex edge.",
    "shortcut": "",
    "image": "docs/p6.3/wet.png",
    "sections": [
      {
        "heading": "Blend paint",
        "body": "Choose Draw → Wet mix and select Wet wash. On the Sketchpad, click Add paint to give the brush something to pick up.",
        "steps": [
          "Drag through the swatches. Raise Wetness to carry color farther. Change Load to set the starting supply and Attack to introduce fresh ink throughout the stroke.",
          "Try Wet blender from a painted area into blank space. Its default settings use the pigment already on the drawing."
        ]
      },
      {
        "heading": "Combine two tips",
        "body": "Open Draw → Dual brush. Dual mode temporarily pauses Wet Mix and preserves its settings.",
        "steps": [
          "Choose Dual bristle. Adjust Relative size, then edit the secondary tip, grain, spacing or dynamics.",
          "Try Dual ribbon for an open center that leaves the underlying paint visible. Choose Save as new and Apply to keep your variation."
        ]
      }
    ],
    "tip": "Use the practice layer in Ink and water to compare brushes against identical swatches. A blender with no fresh ink leaves a blank area untouched."
  },
  {
    "id": "eraser",
    "title": "Eraser",
    "category": "Drawing",
    "summary": "Erase textured pixels, cut across a vector or remove an entire path.",
    "shortcut": "E",
    "image": "docs/p4.1/morph.png",
    "sections": [
      {
        "heading": "Erase paint",
        "body": "On pixel drawings the eraser uses the active brush texture and keeps its own size.",
        "steps": [
          "Select the exact artwork layer that holds the paint. Press E and change the eraser diameter with [ and ].",
          "Drag across the edge. Use a lasso first if nearby areas must stay untouched. Press B to resume painting at your previous brush size."
        ]
      },
      {
        "heading": "Cut vector artwork",
        "body": "On a vector layer the eraser cuts through strokes and filled areas. A cut can separate an outline from its fill.",
        "steps": [
          "Drag across a static vector path. Press Escape during the drag to cancel. Press Y afterward to inspect the new endpoints.",
          "Enable Graphics → Erase whole paths to remove complete paths on contact. Disable it to return to partial cuts.",
          "For a path with animated points, duplicate the layer and freeze a copy at the required frame before cutting it."
        ]
      }
    ],
    "tip": "Check whether the drawing spans multiple frames. Press S to split its hold before erasing a detail that should change only later."
  },
  {
    "id": "fill",
    "title": "Fill",
    "category": "Drawing",
    "summary": "Color an enclosed area using outlines from the same artwork or a different layer.",
    "shortcut": "G",
    "image": "docs/p2/CelStudio_P2.png",
    "sections": [
      {
        "heading": "Set a boundary",
        "body": "The active artwork receives the paint. Boundaries determines which outlines stop it.",
        "steps": [
          "Select a color layer beneath the ink. Disable Lock alpha when you want paint to reach transparent pixels.",
          "Press Shift+G. Choose Selected artwork, All visible layers or a specific ink row or artwork under Boundaries.",
          "Choose Paint over, Paint behind or Erase. Confirm the settings, then press inside the target region with G."
        ]
      },
      {
        "heading": "Fix leaks and seams",
        "body": "Hold to preview the region. Drag right to include more shades or left for fewer. Release to apply or press Escape to cancel.",
        "steps": [
          "In Pluto Live, press G on a pixel layer. Drag Threshold in the sidebar or type a value from 0 to 255. Start at 0 for an exact match and increase it to include similar neighboring colors.",
          "If color leaks through a break in the line, increase the “Close gaps up to” value by a pixel or two. Check narrow spaces around the outline.",
          "Use Expand to tuck the fill under the ink. Use Soften edges for a gradual transition."
        ]
      }
    ],
    "tip": "In Ready for takeoff, select Pip → Color and use Pip’s Ink artwork as the boundary. This keeps each color change separate from the linework."
  },
  {
    "id": "shapes",
    "title": "Shapes",
    "category": "Drawing",
    "summary": "Draw straight lines, three-point arcs and closed shapes directly on a pixel or vector layer in Pluto Live.",
    "shortcut": "Shift + S",
    "image": "docs/shapes/arc.png",
    "practice": "downloads/Sunset.zip",
    "sections": [
      {
        "heading": "Choose a shape",
        "body": "Press Shift+S or choose Draw → Shapes. You can also click the overlapping square and circle in the tool strip. The shape controls appear above Layers.",
        "steps": [
          "Choose Line, Arc, Rectangle, Square, Ellipse, Circle, Triangle or Polygon. Right-click the Shapes button to switch from a menu.",
          "Drag between opposite corners for a closed shape. Hold Shift to keep a rectangle square, make an ellipse circular or give a triangle equal sides. Polygon supports 3 to 32 sides. Hold Shift for a regular polygon.",
          "Choose Outline or Fill for the primary color. Fill + outline uses the secondary color inside and the primary color around the edge. Set Size for the outline and Strength for the paint."
        ]
      },
      {
        "heading": "Draw a three-point arc",
        "body": "The first drag sets the two ends. The third point sits on the curve.",
        "steps": [
          "Choose Arc. Drag a line and release. Hold Shift during this drag to snap the line to 45° increments.",
          "Move your mouse or hover the pen to preview the curve. Click or tap to set the bend. You can also press, drag and release to place it.",
          "Press Escape to discard the preview. Undo removes the finished shape in a single step."
        ]
      },
      {
        "heading": "Choose the layer",
        "body": "Pixel layers paint the current drawing. Vector layers keep editable paths.",
        "steps": [
          "On a pixel layer, pick a brush for the outline. A textured brush shows the geometry during a drag and applies its texture when you pause or release. Selections and alpha lock limit the painted area.",
          "On a vector layer, draw with a solid outline or fill. Open Paths to adjust the resulting nodes and style."
        ]
      }
    ],
    "tip": "For a freehand start, press B and hold at the end of a stroke to use Shape Assist."
  },
  {
    "id": "shape-assist",
    "title": "Shape Assist",
    "category": "Drawing",
    "summary": "Pause at the end of a brush stroke to fit a line, curve, polygon, rectangle or ellipse.",
    "shortcut": "Shift + H",
    "image": "docs/p6.7/shape-circle.png",
    "sections": [
      {
        "heading": "Fit a stroke",
        "body": "Enable Shape Assist under the brush controls. The default hold time is half a second.",
        "steps": [
          "Press B. Sketch a shape and keep the tip down at the end until the fitted shape appears.",
          "While holding, drag to scale and rotate. Lift the pen to adjust individual handles. Release before the delay when you want to keep drawing freehand."
        ]
      },
      {
        "heading": "Refine the result",
        "body": "Use the shape buttons or keys 1 through 6 to compare interpretations, including a polyline or closed polygon.",
        "steps": [
          "Try Circle for an ellipse or Square for a rectangle. Move handles to line up the shape with your design.",
          "Press Return to accept the fitted shape or Escape to keep the original freehand stroke. Undo removes the whole stroke."
        ]
      }
    ],
    "tip": "Trace the practice ring in Orbit. If slow turns keep triggering a fit, increase the hold delay before tracing again."
  },
  {
    "id": "selection",
    "title": "Lasso and shape selections",
    "category": "Drawing",
    "summary": "Isolate pixels with freehand, rectangular, elliptical and polygonal selections.",
    "shortcut": "V",
    "image": "docs/p6.1/polygon.png",
    "sections": [
      {
        "heading": "Make a selection",
        "body": "Right-click the lasso to choose a shape or press Shift+V for selection settings. V recalls the last lasso or shape in this session.",
        "steps": [
          "For freehand, drag around a region and release. For a rectangle or ellipse, drag between the opposite corners of its bounds.",
          "For Polygon, click each corner. Backspace or right-click removes the last point. Click the first point, double-click or press Return to close the polygon.",
          "Set Feather before selecting. A value of 0 gives a hard boundary. Higher values soften it up to 32 px."
        ]
      },
      {
        "heading": "Combine or edit",
        "body": "Choose Replace, Add, Subtract or Intersect. Hold Shift to add, Option/Alt to subtract or both to intersect. For a polygon, hold the modifiers at the first point.",
        "steps": [
          "Paint, erase or fill inside the region. Use Cmd/Ctrl+T to move selected paint or Backspace with the canvas focused to clear it.",
          "Press Cmd/Ctrl+Shift+I to invert. Press Cmd/Ctrl+D to deselect and resume painting across the artwork."
        ]
      }
    ],
    "tip": "If you can no longer paint after intersecting two selections, the overlap may be empty. Deselect and make the region again."
  },
  {
    "id": "magic-wand",
    "title": "Magic wand",
    "category": "Drawing",
    "summary": "Select connected or scattered areas of similar color with a live tolerance preview.",
    "shortcut": "⌥ / Alt + W",
    "image": "docs/p6.1/wand.png",
    "sections": [
      {
        "heading": "Sample the right layer",
        "body": "Enable All visible layers to choose a region from the composite image. Disable it to sample only the current artwork.",
        "steps": [
          "Select the artwork you want to edit. Press Option/Alt+W and hold over a representative color.",
          "Drag right to include more shades or left to narrow the range. Release to select."
        ]
      },
      {
        "heading": "Choose what belongs together",
        "body": "Contiguous limits the selection to the connected patch under your pointer.",
        "steps": [
          "Turn off Contiguous to collect separated matching patches. Try this for gold accents scattered through a costume.",
          "Set Add or Subtract in the inspector to refine the result. Switch to B to paint through the selection. Press Cmd/Ctrl+D when finished."
        ]
      }
    ],
    "tip": "Try selecting the bird in Kingfisher from All visible layers while painting on its empty practice layer. The original bird stays intact."
  },
  {
    "id": "liquify",
    "title": "Liquify",
    "category": "Drawing",
    "summary": "Push, swirl and reshape painted pixels directly on the main canvas.",
    "shortcut": "⌘ / Ctrl + Shift + X",
    "image": "docs/p7.3/liquify-twirl.png",
    "sections": [
      {
        "heading": "Shape a silhouette",
        "body": "Select a painted pixel drawing and click the spiral. Check the layer and frame range in the drawer. Each stroke affects the full hold.",
        "steps": [
          "Adjust the brush with [ and ]. Use Push to move a broad shape in the direction of the drag.",
          "Choose Twirl CW or CCW and hold over a curl. Use Pinch to pull pixels inward or Expand to spread them outward.",
          "Release to commit each stroke. Escape cancels an active stroke. Cmd/Ctrl+Z undoes a finished stroke."
        ]
      },
      {
        "heading": "Recover detail",
        "body": "Hold Compare to see your starting image. Use a smaller brush to recover fine shapes around an edge.",
        "steps": [
          "Set Reconstruct to about 20% intensity. Brush over an area gradually until its original shape begins to return.",
          "Use Reset to restore the starting image in one undoable edit."
        ]
      }
    ],
    "tip": "Try a 390 px clockwise twirl on a crest in Tidal curves. Split the drawing first if the curl should appear only later in the shot."
  },
  {
    "id": "color-picker",
    "title": "Color picker",
    "category": "Color & guides",
    "summary": "Compare a sample with your current ink or average several pixels of a textured brush.",
    "shortcut": "I",
    "image": "docs/p6.1/picker.png",
    "sections": [
      {
        "heading": "Pick from the drawing",
        "body": "Press I. The picker controls appear beneath the brush selector.",
        "steps": [
          "Choose a single pixel for flat colors. Use a 3 × 3 or 5 × 5 average to smooth out grain or thin highlights.",
          "Press and drag over the canvas to compare the sampled color with your current one. Release to set the primary color. Hold Shift for secondary."
        ]
      },
      {
        "heading": "Sample while painting",
        "body": "Hold Option/Alt with Brush, Eraser or Fill to sample a color temporarily.",
        "steps": [
          "Sample a shadow and release the modifier to continue with your previous tool. Press X to swap the two inks.",
          "For an image on a reference board, use the eyedropper beside Draw in the References drawer."
        ]
      }
    ],
    "tip": "Take a sample a few pixels inside a shape. A soft, antialiased edge can mix in background color."
  },
  {
    "id": "color-studio",
    "title": "Color Studio and palettes",
    "category": "Color & guides",
    "summary": "Edit the two active inks, save reusable color pairs and share a palette.",
    "shortcut": "⌘ + ⌥ + C / Ctrl + Alt + C",
    "image": "docs/p7.1/colors.png",
    "sections": [
      {
        "heading": "Mix a color",
        "body": "Click the two-color sample beside the swap arrows or choose Draw → Color studio. The wheel, classic picker, HSV, RGB and hex values describe the same ink.",
        "steps": [
          "Choose Primary or Secondary. Adjust hue and saturation, then set opacity or type a value such as #FEA56B or #FEA56B80 with alpha.",
          "Use the sliders icon for compact controls. Press X to swap primary and secondary. The ten most recent colors are available in the drawer."
        ]
      },
      {
        "heading": "Build a palette",
        "body": "Open the three-dot menu and create a palette. A single entry can hold a matched pair with separate opacity values.",
        "steps": [
          "Click + to save one color or use the two-color swatch to store a pair. Drag entries into order and right-click to replace or remove one.",
          "Choose a pair and use Mix on the Color tab in Brush Studio to blend its endpoints. Export a .celpalette to share your inks."
        ]
      }
    ],
    "tip": "Save a light and shadow pair for each character material. One click recalls both colors for the next scene."
  },
  {
    "id": "background",
    "title": "Paper and backgrounds",
    "category": "Color & guides",
    "summary": "Choose transparency, a solid color or a locked image behind your drawings.",
    "shortcut": "",
    "image": "docs/p7.1/background.png",
    "sections": [
      {
        "heading": "Set the page color",
        "body": "White paper can act as a viewing aid over transparent artwork. Choose the intended background before checking the export.",
        "steps": [
          "Open Edit → Background color or the Background drawer. Pick a solid color and check it behind the linework.",
          "Use Edit → Transparent background when the artwork must composite over another scene. Hide opaque background layers as well."
        ]
      },
      {
        "heading": "Place a painted background",
        "body": "A background image is an embedded layer. You can keep foreground animation independent of it.",
        "steps": [
          "Drop a PNG or JPEG onto the canvas or choose File → Import background. Adjust its scale and offset.",
          "Inspect the locked bottom row. Select an unlocked row above it before drawing. Use its eye to check the foreground silhouette."
        ]
      }
    ],
    "tip": "Export a test PNG to inspect transparency. An ordinary MP4 composites transparent areas over white."
  },
  {
    "id": "rulers",
    "title": "Rulers and measurement",
    "category": "Color & guides",
    "summary": "Lay out straight, curved, elliptical or parallel strokes and measure a span on the canvas.",
    "shortcut": "⌘ + ⌥ + R / Ctrl + Alt + R",
    "image": "docs/p6.11/rulers.png",
    "sections": [
      {
        "heading": "Place a ruler",
        "body": "Choose Graphics → Ruler toolbar. Add up to 32 rulers per canvas. In Edit, drag the body to move one or pull its handles to reshape it.",
        "steps": [
          "Choose Straight for a line through two endpoints. Choose Parallel to keep the same angle for lines starting anywhere.",
          "For Curve, move the diamond to bend the line between its endpoints. For Ellipse, adjust center, radii and angle.",
          "Use Measure to read distance in pixels and angle clockwise from horizontal. Open the three-dot menu for precise dimensions."
        ]
      },
      {
        "heading": "Draw along an edge",
        "body": "Press Return to leave Edit. Show controls visibility. Snap attracts strokes to a visible edge.",
        "steps": [
          "Start within 12 screen pixels of an assisted edge. Hold Shift when rotating a ruler for 15° steps.",
          "Hide a ruler to keep its position without snapping. In Edit, Delete removes the selected ruler."
        ]
      }
    ],
    "tip": "A nearby edge takes priority over a parallel ruler. Parallel rulers take priority over perspective guides. Check both when a stroke follows an unexpected direction."
  },
  {
    "id": "guides",
    "title": "Grids and perspective",
    "category": "Color & guides",
    "summary": "Lay out a square grid, isometric space or one-, two- or three-point perspective.",
    "shortcut": "⌘ + ⌥ + G / Ctrl + Alt + G",
    "image": "docs/p7.1/guides.png",
    "sections": [
      {
        "heading": "Set the construction",
        "body": "Choose Graphics → Drawing guides. Use square grids for regular spacing or isometric grids for parallel views of objects.",
        "steps": [
          "Choose one vanishing point for a corridor, two for a street corner or three for looking up at a tower.",
          "Select Handles. Drag the center and vanishing points. Use edge handles for offscreen points or enter their exact positions.",
          "Set the grid spacing and guide colors so the construction remains visible against your artwork."
        ]
      },
      {
        "heading": "Paint with assistance",
        "body": "Show controls the overlay. Assist constrains a stroke to a guide direction. You can adjust them independently.",
        "steps": [
          "Choose Draw to activate the setup. Test a line on a spare layer. Return to Handles to move the perspective points.",
          "Save the project. The setup is shared by its scenes, and a symbol source can have a separate setup. Guide lines stay out of renders."
        ]
      }
    ],
    "tip": "Start a perspective drawing with the horizon near the viewer’s eye level. Place the vanishing points well apart for a quieter perspective."
  },
  {
    "id": "fisheye",
    "title": "Fisheye perspective",
    "category": "Color & guides",
    "summary": "Build a curved five-point perspective using a circular 180° lens.",
    "shortcut": "",
    "image": "docs/p7.1/fisheye.png",
    "sections": [
      {
        "heading": "Position the lens",
        "body": "Open Graphics → Fisheye perspective. The lens center and four opposing rim points define two families of arcs and the depth rays.",
        "steps": [
          "Drag the center over your focal point. Pull a rim handle to change the lens radius and orientation. Hold Shift to rotate in 15° steps.",
          "Set spacing and choose distinct colors for the two arc families and depth rays. Use the numerical fields for an exact center and radius."
        ]
      },
      {
        "heading": "Follow a curve",
        "body": "Enable Drawing assist and choose Draw. The first deliberate movement of a stroke inside the lens picks the nearest arc or depth direction.",
        "steps": [
          "Begin along a curved building edge. Try another stroke toward the lens center to follow a depth ray.",
          "Start outside the lens to draw freehand. Disable snapping on competing parallel rulers if they take over your strokes."
        ]
      }
    ],
    "tip": "Open Skyward and draw on its top practice layer. Turn the guide off briefly to check whether the street still reads as a continuous curve."
  },
  {
    "id": "symmetry",
    "title": "Symmetry",
    "category": "Color & guides",
    "summary": "Reflect a pen stroke across an axis or repeat it around a center.",
    "shortcut": "Shift + R",
    "image": "docs/p7.1/symmetry.png",
    "sections": [
      {
        "heading": "Set the axes",
        "body": "Open Graphics → Symmetry. Use vertical, horizontal or angled reflection for mirrored designs, or try four quadrants, octagon, rotation and kaleidoscope.",
        "steps": [
          "Choose Handles and drag the center onto your design. Turn an axis with its handle. Shift snaps the angle in 15° steps.",
          "Set the sector count where available. Enable Preview copies to check the repetition before making a mark."
        ]
      },
      {
        "heading": "Draw and erase",
        "body": "Choose Draw. Brush and Eraser create real copies on pixel and vector artwork. The preview example and axis overlay stay out of exports.",
        "steps": [
          "Draw a short stroke in one sector. Use Cmd/Ctrl+Z to undo it and its copies together.",
          "Toggle Axes to hide the construction. Press Shift+R to switch symmetry itself on or off. Save the project to keep the setup."
        ]
      }
    ],
    "tip": "Switch symmetry off before painting a single catchlight or another deliberate asymmetry. Hiding the axes alone keeps the copies active."
  },
  {
    "id": "layers",
    "title": "Timeline and artwork layers",
    "category": "Layers",
    "summary": "Choose between a whole scene track and a layer inside one drawing.",
    "shortcut": "⌘ / Ctrl + F",
    "image": "docs/p8.4/layers-1.png",
    "sections": [
      {
        "heading": "Choose the right level",
        "body": "Timeline lists scene rows across time. Artwork lists the components of the current drawing, such as ink, paint and highlights.",
        "steps": [
          "Move the playhead to a drawing. Select its row under Timeline, then switch to Artwork to edit one component.",
          "Click + to add a layer above the selection, or use the duplicate icon to make a copy. Double-click its name or press F2 to rename it.",
          "Use eyes for visibility and locks to protect artwork. Check parent locks when an edit is unavailable."
        ]
      },
      {
        "heading": "Find and move artwork",
        "body": "Press Cmd/Ctrl+F to search the current list. Return selects the first match. Escape clears the filter.",
        "steps": [
          "Clear the search, then drag a row or use the arrows to change its order. Select several siblings with Shift or Cmd/Ctrl.",
          "Use the three-dot menu to copy layers and paste them above another layer in the same tab.",
          "In Pluto Live, right-click a row or open the three-dot menu. Merge down combines the selection with the next layer under the same parent. Rasterize turns editable content into pixel drawings. Timeline operations cover the animation. Artwork operations affect the current drawing, including its held frames.",
          "Check the result before saving. Undo restores the original layers. Hover over disabled commands to see which lock, mask or dependency needs attention."
        ]
      }
    ],
    "tip": "When paint appears on several frames at once, those frames may share a drawing. Split the hold before changing the artwork."
  },
  {
    "id": "groups",
    "title": "Layer groups",
    "category": "Layers",
    "summary": "Organize related artwork, move several rows together and control their shared visibility.",
    "shortcut": "",
    "image": "docs/p8.1/layer-search.png",
    "sections": [
      {
        "heading": "Create a group",
        "body": "Group siblings that belong to the same parent. A scene group can carry a shared transform or effect. An artwork group lives inside one drawing.",
        "steps": [
          "Select sibling layers in Layers. Open Group and move layers and choose Group selected siblings.",
          "Rename the group and use the disclosure arrow to collapse or expand it. Add a layer while the group is expanded to place it inside.",
          "Drag a row onto the middle of the group or use Move into group above or below. Use Move out of group to move it one level up."
        ]
      },
      {
        "heading": "Inspect the composite",
        "body": "A group’s visibility and lock affect its children. Pass through lets the children interact with the underlying scene.",
        "steps": [
          "Toggle the group eye to check all its children at once. Set group opacity to fade them together.",
          "In Pluto Live, right-click a group and choose Transform group to move, scale or rotate it with its children intact. A timeline group moves across all frames. Rasterize group replaces its layers with pixel drawings.",
          "Check for masks, effects and motion before choosing Ungroup. An image filter isolates a pass-through group during rendering."
        ]
      }
    ],
    "tip": "For coordinated movement without changing the layer order, use a transform parent. A group also changes how the layers composite."
  },
  {
    "id": "blend-modes",
    "title": "Blending and opacity",
    "category": "Layers",
    "summary": "Preview a blend mode and adjust transparency on one or several layers.",
    "shortcut": "",
    "image": "docs/p8.1/layers.png",
    "sections": [
      {
        "heading": "Preview the blend",
        "body": "Select a layer and open Blend. Hover over a mode to see it against the layers below. Click to apply or press Escape to dismiss.",
        "steps": [
          "Use Multiply for shadows that darken the colors beneath. Try Screen on a light texture to lift the highlights.",
          "Drag Opacity to blend the result. Click the percentage, enter a number from 0 to 100 and press Return. Escape cancels an unfinished edit."
        ]
      },
      {
        "heading": "Match multiple layers",
        "body": "Select several sibling rows. Mixed indicates different blend modes. A dash can mean their opacity values differ.",
        "steps": [
          "Choose a shared mode or value. Undo once to roll back a single slider drag.",
          "Enable Lock alpha for the timeline layer or artwork when repainting an existing silhouette. Disable it before painting into transparent areas."
        ]
      }
    ],
    "tip": "In Moon tide, try Screen at 85% on Bioluminescence. Compare it with Normal at the same opacity to isolate the effect of blending."
  },
  {
    "id": "masks",
    "title": "Masks and clipping",
    "category": "Layers",
    "summary": "Restrict artwork to a silhouette while keeping the source paint editable.",
    "shortcut": "",
    "image": "docs/p8.4/drawer-masks.png",
    "sections": [
      {
        "heading": "Clip to a painted base",
        "body": "Place the content immediately above the shape you want it to follow. Both should be siblings in the same layer scope.",
        "steps": [
          "Select the upper layer and open Masks. Enable Clip to layer below. The drawer previews the mask silhouette.",
          "Choose Show to include the source paint in the image or Hide to keep only its transparency as the mask. Invert reveals the opposite area and hides the source.",
          "Check the stack after reordering. Consecutive clipped siblings can share the same painted base."
        ]
      },
      {
        "heading": "Build a mask from a selection",
        "body": "Select an unlocked pixel artwork layer. Use V or the wand to mark the region you want to keep.",
        "steps": [
          "Choose From selection in Masks. Edit the resulting artwork mask to refine the boundary.",
          "Turn off clipping on a single row to detach it. Release mask detaches every row using that mask and keeps the mask artwork."
        ]
      }
    ],
    "tip": "In Golden hour, inspect Window beneath Flight and Alpine dusk. Both use the same circular opening. Hiding its artwork preserves the cutout."
  },
  {
    "id": "transform",
    "title": "Pixel transform",
    "category": "Layers",
    "summary": "Move, rotate, skew or change the perspective of pixels within a held drawing.",
    "shortcut": "⌘ / Ctrl + T",
    "image": "docs/p8.4/drawer-transform.png",
    "sections": [
      {
        "heading": "Position the artwork",
        "body": "Make a pixel selection to limit the edit or leave it empty for the entire active artwork layer. Press Cmd/Ctrl+T and check the drawing’s frame span in the drawer.",
        "steps": [
          "Drag inside the box to move. Drag the crosshair to reposition the pivot or the blue dot to rotate. Enter exact values in the drawer.",
          "Normal preserves the current proportions. Free lets you pull a side or set width and height independently.",
          "Skew slides an edge using its diamond. Perspective moves one corner at a time. Keep the corners from crossing."
        ]
      },
      {
        "heading": "Commit the result",
        "body": "Combine modes on the same preview. The magnet snaps movement to whole pixels, rotation to 15° and scale to 5% steps.",
        "steps": [
          "Use Bilinear for smooth edges or Nearest for hard pixel boundaries. Check the canvas edges because pixels beyond them are trimmed on Apply.",
          "Press Escape during a drag to restore the previous pose. Reset restores the initial shape. In Pluto Live, click Apply or Cancel below the bounding box. Return applies the change and Escape discards the preview when the pointer is idle."
        ]
      }
    ],
    "tip": "Apply before playing or changing frames. For movement that changes over time, press K to work with motion keys."
  },
  {
    "id": "pixel-clipboard",
    "title": "Cut, copy and paste pixels",
    "category": "Layers",
    "summary": "Move part of a drawing to another artwork layer or merge a copy into existing paint.",
    "shortcut": "",
    "image": "docs/p6.1/lasso.png",
    "sections": [
      {
        "heading": "Copy a region",
        "body": "Focus the canvas on an unlocked painted drawing. A pixel selection limits the affected region.",
        "steps": [
          "Use the lasso or wand. Press Cmd/Ctrl+C to copy or Cmd/Ctrl+X to remove the selected paint and copy it.",
          "Choose the destination and press Cmd/Ctrl+V to paste as new artwork. Pasting on an empty frame creates a drawing."
        ]
      },
      {
        "heading": "Merge or clear",
        "body": "The pixel, layer and timeline drawing clipboards are separate within the editor.",
        "steps": [
          "Use Cmd/Ctrl+Shift+V to merge into the active artwork. Paste as a separate layer first when you need independent positioning.",
          "Backspace or Delete with selected pixels clears the region while preserving the clipboard. Use Cmd/Ctrl+D to deselect."
        ]
      }
    ],
    "tip": "Check that the canvas has focus before pressing Backspace. With no pixel selection the shortcut can delete the drawing."
  },
  {
    "id": "timeline",
    "title": "Timeline and holds",
    "category": "Timeline",
    "summary": "Create drawings, split a hold and change when a pose appears.",
    "shortcut": "T",
    "image": "docs/p8.1/tracks.png",
    "sections": [
      {
        "heading": "Read the timeline",
        "body": "Time runs from left to right. A block is a drawing exposed for one or more frames. A gap is empty time.",
        "steps": [
          "Click a frame on a drawing row. Press A to begin a blank drawing, D to duplicate or Shift+D to extend a drawing.",
          "Press S inside a hold to split it into independent drawings with matching artwork. Change the second pose and play with Space.",
          "Use Left and Right to step through frames. Hold Shift with the arrows to jump between drawings."
        ]
      },
      {
        "heading": "Edit the exposure",
        "body": "Drag either end of a drawing to change its duration. Drag its center to move it into an empty span.",
        "steps": [
          "Right-click the block for drawing commands. Right-click the track name for layer actions. Press Escape to cancel an active drag.",
          "Use Shift+Backspace to clear artwork while keeping the exposure. With no selected pixels, Backspace removes the drawing."
        ]
      }
    ],
    "tip": "For animation on twos at 24 fps, give each drawing a two-frame hold. Twelve drawings then fill one second."
  },
  {
    "id": "scenes",
    "title": "Scenes and frame rate",
    "category": "Timeline",
    "summary": "Assemble a sequence of shots and control how long each shot plays.",
    "shortcut": "⌘ / Ctrl + Shift + L",
    "image": "docs/p7.4/duration.png",
    "sections": [
      {
        "heading": "Manage scenes",
        "body": "Use the top scene selector to switch shots. Scene commands let you create, duplicate, rename, reorder and delete scenes.",
        "steps": [
          "Click the duration near playback or choose Scene → Scene duration. Enter frames or seconds and press Return.",
          "Extend with blank time or continue the last holds. Shortening playback leaves later drawings and keys editable in the dimmed area."
        ]
      },
      {
        "heading": "Change FPS and keep sound in sync",
        "body": "Click the fps value beside the frame counter or choose Scene → Project frame rate. Enter a rate from 1 to 36 fps. The change applies to all scenes. When editing a symbol source, the control changes that symbol’s own rate.",
        "steps": [
          "Leave Keep duration checked to retime drawings, keyframes and cues. A 48-frame shot at 24 fps becomes 24 frames at 12 fps. Both last two seconds. Audio clips keep their original sample positions.",
          "Check the new frame count and seconds in the timeline. Each scene rounds to the nearest whole frame. If fewer frames would remove drawings or keys, review the count and cancel to choose a higher rate.",
          "Turn Keep duration off to leave frame numbers unchanged. The animation will play faster or slower and can drift away from sound.",
          "Press Return or click the checkmark to apply. Escape cancels the edit. Undo restores the previous rate and timing together."
        ]
      },
      {
        "heading": "Move in a long scene",
        "body": "Press Cmd/Ctrl+G to jump to an exact frame. Extend and go adds time when the destination lies beyond the grid.",
        "steps": [
          "Use Home and End for the scene boundaries. In Pluto Live, the outer buttons beside Play jump to the first and last frames without changing the loop. The inner arrows step one frame at a time. Shift-scroll pans the timeline. Cmd/Ctrl-scroll zooms around the pointer.",
          "Press Shift+End to add one second and continue trailing holds. Check the new final pose and sound cues."
        ]
      }
    ],
    "tip": "The 36 fps ceiling governs speed. A scene can contain up to 100,000 frames. For example, 360 frames at 36 fps lasts ten seconds."
  },
  {
    "id": "playback",
    "title": "Playback and preview loops",
    "category": "Timeline",
    "summary": "Review a short passage repeatedly while preserving the full export range.",
    "shortcut": "Space",
    "image": "docs/p7.4/timing-loop.png",
    "sections": [
      {
        "heading": "Isolate the action",
        "body": "Press Space to play or pause the active scene. Press L to set exact playback loop endpoints.",
        "steps": [
          "Shift-drag across the frame numbers to define a loop. Drag either end handle to adjust the range.",
          "Play through the loop and compare the last pose with the first. Use the buttons beside the loop values to take the current playhead as a boundary."
        ]
      },
      {
        "heading": "Return to the scene",
        "body": "Double-click the ruler for full-scene playback. A preview loop only affects playback.",
        "steps": [
          "Choose Scene → Scene duration to move the actual playback and export endpoint. Use an export range to render only part of a shot.",
          "For a heavy shot, try a second pass in the same playback session. Pluto reuses completed frames until you stop."
        ]
      }
    ],
    "tip": "Press J for the camera crop before watching a pan. Checking the crop makes it easier to catch characters leaving the frame too early."
  },
  {
    "id": "retiming",
    "title": "Retime several drawings",
    "category": "Timeline",
    "summary": "Move, reverse or stretch a passage and decide whether its animation keys follow.",
    "shortcut": "",
    "image": "docs/p7.4/tracks.png",
    "sections": [
      {
        "heading": "Select a passage",
        "body": "Shift-drag across exposures or drag from a gap. Shift-click extends from the playhead. Cmd/Ctrl-click adds or removes one drawing.",
        "steps": [
          "Drag a selected center to move the whole block. Pull an outer edge to resize its span. Use Timeline → Edit drawings for exact moves, reversal or retiming.",
          "Turn on Magnet to shift connected neighbors into available gaps. Watch the proposed change and shifted neighbors. A red destination indicates a refused move.",
          "Increase scene duration if there is too little room. Locked layers and conflicting exposures can prevent an entire batch edit."
        ]
      },
      {
        "heading": "Bring keys along",
        "body": "Move keys with drawings starts off. Enable it under Timeline → Edit drawings to keep property keys attached to their exposures.",
        "steps": [
          "Copy, move or reverse a passage. The keys retain offsets from drawing starts. Retime selection scales these offsets with the new length.",
          "Check the result in Motion mode. Keys in gaps, keys on other layers and the audio track keep their original timing."
        ]
      }
    ],
    "tip": "A trim that would lose a key is blocked. Move the key inside the proposed exposure or turn off Move keys with drawings to preserve scene timing."
  },
  {
    "id": "exposure-sheet",
    "title": "Exposure sheet",
    "category": "Timeline",
    "summary": "Edit holds vertically and match drawings to a timing path while watching the canvas.",
    "shortcut": "Shift + X",
    "image": "docs/p7.7/sheet-range.png",
    "sections": [
      {
        "heading": "Read the sheet",
        "body": "Open Timeline → Exposure sheet. Frames run down each drawing layer’s column. Filled dots show painted drawings, hollow dots show blanks, lines indicate holds and dashes mark gaps.",
        "steps": [
          "Click a cell to select its drawing, then use the brush on the main canvas. Use Up and Down for frames or Left and Right to switch layers.",
          "Double-click a gap to insert a blank drawing. Double-click inside a hold to split the drawing.",
          "Drag the bottom bar of a hold to preview its new endpoint. Release to commit or press Escape to cancel."
        ]
      },
      {
        "heading": "Set a rhythm",
        "body": "Shift-click a range in one column. Choose a hold of 1–4 frames or enter an exact count. Ripple shifts later drawings on that layer. Disable it to keep their starts fixed.",
        "steps": [
          "In Wing beats, select the Plane column and press Cmd/Ctrl+A with the sheet focused.",
          "Select Timing path 1 and click Match. The first drawing must begin on a mark. Each drawing then holds to the next mark or the end of the path."
        ]
      }
    ],
    "tip": "Option/Alt-click a frame number to pin it as an onion reference while editing another drawing."
  },
  {
    "id": "timing-spacing",
    "title": "Timing and spacing",
    "category": "Timeline",
    "summary": "Plan the path, positions and holds of a hand-drawn movement on a separate overlay.",
    "shortcut": "⌘ + ⌥ + T / Ctrl + Alt + T",
    "image": "docs/p7.5/spacing.png",
    "sections": [
      {
        "heading": "Chart a movement",
        "body": "Each scene has one dedicated timing layer with room for multiple paths. Its marks stay visible over your artwork while drawing and playing.",
        "steps": [
          "Choose Timeline → Timing and spacing and click +. Set the starting frame. Click 1 s for one second at the project rate.",
          "Set Step to 2 for drawings on twos or choose Manual. Drag a straight or freehand path on the canvas.",
          "Tap the path at the playhead to place a point. Drag it along the line or Option/Alt-drag it away from the line."
        ]
      },
      {
        "heading": "Mark keys and holds",
        "body": "Choose Key, Breakdown or Between for each pose. Frame shifts a point between neighbors. Increasing Hold pushes later marks on that path.",
        "steps": [
          "Click the checkmark or press B to draw on the existing artwork. Create timed drawings makes a separate layer of blank exposures matching your marks.",
          "Click the pinned timing row to return. Adjust opacity, lock the overlay or hide its eye. Export omits the marks."
        ]
      }
    ],
    "tip": "Later edits to the path leave existing drawings in place. Use Match in the exposure sheet to align them to your revised timing."
  },
  {
    "id": "onion-skin",
    "title": "Onion skin",
    "category": "Timeline",
    "summary": "Compare earlier and later poses using independent colors, opacity and frame counts.",
    "shortcut": "O / Shift + O",
    "image": "docs/p7.6/onions.png",
    "sections": [
      {
        "heading": "Choose references",
        "body": "O toggles the overlay. Shift+O opens the settings drawer. Choose Active drawing layer or a specific visible pixel layer to keep a separate reference while drawing.",
        "steps": [
          "Choose Distinct drawings to skip repeated holds or Adjacent frames to count every frame, including gaps.",
          "Choose up to eight references on each side. Adjust each side’s color and opacity. Use the stack control to fade distant poses.",
          "Click the diamond beside the layer selector to pin the nearest painted poses on either side of a blank."
        ]
      },
      {
        "heading": "Pin a specific pose",
        "body": "Hold Option/Alt and click a frame on the ruler. Repeat to unpin it. Use the same modifier on the playhead to clear both pins.",
        "steps": [
          "With the drawer open and canvas focused, hold 1, 2 or 3 to see the previous, current or next frame in isolation.",
          "Release to return to your working view. Press O to inspect the new drawing without overlays."
        ]
      }
    ],
    "tip": "If the reference changes as you switch layers, choose a specific layer in the drawer. This is useful for inking over a locked rough pass."
  },
  {
    "id": "shift-trace",
    "title": "Shift & Trace",
    "category": "Timeline",
    "summary": "Align neighboring drawings by moving, rotating and scaling their temporary references.",
    "shortcut": "Shift + O",
    "image": "docs/p7.6/trace.png",
    "sections": [
      {
        "heading": "Align a reference",
        "body": "Open Onion settings, select Shift & Trace and choose Previous or Next.",
        "steps": [
          "Drag on the canvas to move the chosen reference. Drag the crosshair onto a landmark such as a shoulder to set the pivot.",
          "Pull the round handle to rotate and resize. Hold Shift for 15° increments or enter the angle and scale in the drawer."
        ]
      },
      {
        "heading": "Draw and compare",
        "body": "The original poses keep their placement. Only the displayed reference moves.",
        "steps": [
          "Select Draw to ink the current drawing. Hold 1 or 3 with canvas focus to inspect the unshifted neighbors.",
          "Use Escape to cancel a drag. The reset beside the pose controls restores only the chosen reference."
        ]
      }
    ],
    "tip": "Align the rib cage first when checking an arm swing. The remaining difference in the elbows and wrists becomes easier to read."
  },
  {
    "id": "inbetween-assist",
    "title": "Inbetween Assist",
    "category": "Timeline",
    "summary": "Position two reference drawings between key poses and sketch the missing inbetween by hand.",
    "shortcut": "Shift + O",
    "image": "docs/p7.6/assist-pins.png",
    "sections": [
      {
        "heading": "Match landmarks",
        "body": "In Between flights, select Ink at frame 11. Open Onion settings, choose Plane poses and Option/Alt-click frames 5 and 18 on the ruler.",
        "steps": [
          "Choose Assist → 1 point and tap the same landmark on both poses. The landmarks meet at the playhead’s fraction of the interval.",
          "For rotation and scale, choose 2 points. Mark A and B on the first drawing and then the same A and B on the second. Try the nose and wingtip."
        ]
      },
      {
        "heading": "Refine the arc",
        "body": "Use Free arc and drag the middle handle to bend the motion. Change Mix to favor one pose, or select a saved Timing path for position.",
        "steps": [
          "Choose Edit pins to refine the original landmarks. Click Draw to keep the alignment while drawing on the blank cel.",
          "Sketch the new pose, hide the references with O and play through the movement."
        ]
      }
    ],
    "tip": "Assist positions the reference overlays. You supply the new linework, so you can preserve a deliberate smear or change in silhouette."
  },
  {
    "id": "keyframes",
    "title": "Motion and keyframes",
    "category": "Motion",
    "summary": "Animate position, rotation, scale, pivot and opacity while preserving the underlying drawing.",
    "shortcut": "K",
    "image": "docs/p8.4/drawer-motion.png",
    "sections": [
      {
        "heading": "Build a first move",
        "body": "Select a drawing that holds across at least 13 frames. Press K for Motion mode. Auto key and Anchor first start enabled.",
        "steps": [
          "Go to frame 13 and drag inside the box. Pluto anchors the initial position on the layer’s first frame and records the new position at the playhead.",
          "Pull a white corner for uniform scale, a side handle for one axis or the top handle to rotate. Move the pivot to choose the center of rotation.",
          "Press Space to review. Press K again and extend the drawing if it vanishes before the end of the move."
        ]
      },
      {
        "heading": "Control which values change",
        "body": "Click the diamond beside one property or press Cmd/Ctrl+K to toggle that key at the playhead. Shift+K records a complete pose.",
        "steps": [
          "With Auto key off, a property with no keys stays static. A lone key can be adjusted. Once two keys exist, edits still create or change a key at the playhead.",
          "Press Option/Alt+Left or Right to jump between keys. Double-click a property lane to insert a key."
        ]
      }
    ],
    "tip": "Motion mode clears the current pixel selection. If you need to move just one painted detail over time, put that detail on a separate scene layer first."
  },
  {
    "id": "key-editing",
    "title": "Select and retime keys",
    "category": "Motion",
    "summary": "Move a pose, stretch an interval or copy selected values to another point in time.",
    "shortcut": "K",
    "image": "docs/p7.4/key-tracks.png",
    "sections": [
      {
        "heading": "Select the right diamonds",
        "body": "Open Motion and expand the relevant row. A property lane holds one animated value. A summary diamond represents the layer’s keys at that frame.",
        "steps": [
          "Drag a property diamond to retime one change. Drag a summary diamond to move all its keyed properties at that time.",
          "Shift-drag a box around a group of keys. Cmd/Ctrl-click adds or removes individual diamonds."
        ]
      },
      {
        "heading": "Compose a new timing pass",
        "body": "Use the Keys menu to reverse or stretch a selection. An edit that would collide with another key is refused.",
        "steps": [
          "Copy with Cmd/Ctrl+C. Move the playhead and paste with Cmd/Ctrl+V. Pasting replaces keys already at matching times.",
          "Use Backspace to remove selected keys. Check both ends of the move. A property with its final key removed becomes static."
        ]
      }
    ],
    "tip": "Changing the length of a drawing and retiming motion keys are separate edits. Enable Move keys with drawings when both should travel together."
  },
  {
    "id": "easing",
    "title": "Easing and frame steps",
    "category": "Motion",
    "summary": "Control acceleration, overshoot and how often a motion value updates between keys.",
    "shortcut": "Shift + E",
    "image": "docs/p3.3/curve.png",
    "sections": [
      {
        "heading": "Choose a transition",
        "body": "Select a property with two different keys. The easing at a key describes its movement toward the next one.",
        "steps": [
          "Try Sine for a gentle start and finish, Hold for an abrupt switch or Bounce for a settling movement.",
          "Set Step to 2 to hold intermediate values for two frames. The final key still lands on its exact frame."
        ]
      },
      {
        "heading": "Draw the timing curve",
        "body": "Press Shift+E. Time runs from left to right and progress increases upward.",
        "steps": [
          "Drag the curve handles or enter values. Make the start flatter to give the object more time to accelerate. Click the graph to scrub.",
          "Enable Allow overshoot to pass the endpoint where the property permits it. Copy curve and Paste curve reuse the timing across intervals of different lengths."
        ]
      }
    ],
    "tip": "A Bézier motion path controls the route across the canvas. Use the easing curve to change the speed along that route."
  },
  {
    "id": "motion-paths",
    "title": "Bézier motion paths",
    "category": "Motion",
    "summary": "Arc a layer, group, symbol or camera between two keyed positions.",
    "shortcut": "K",
    "image": "docs/p3.1/timeline.png",
    "sections": [
      {
        "heading": "Curve a route",
        "body": "In Motion mode, key one position and move to a different position on a later frame. Set the playhead between those keys.",
        "steps": [
          "Click Bézier path and check the interval shown in the control. Pluto pairs the X and Y keys at both ends.",
          "Drag the spatial handles to shape the departure and arrival. Check the gold dots along the route for the pivot’s path, including inherited movement."
        ]
      },
      {
        "heading": "Refine the motion",
        "body": "Change easing for acceleration or Step to hold sampled values. The route keeps its shape.",
        "steps": [
          "Drag a position diamond to retime both coordinates together. Copying or stretching the interval carries its handles.",
          "Click Bézier again to remove the curve and allow X and Y to travel with separate timing. Undo restores the curve."
        ]
      }
    ],
    "tip": "In Long swim, compare the body’s motion path with the repeating fin action. A longer swim can keep the same short fin cycle."
  },
  {
    "id": "property-loops",
    "title": "Property loops",
    "category": "Motion",
    "summary": "Repeat a keyed value such as a pendulum rotation while the rest of the layer travels forward.",
    "shortcut": "Shift + L",
    "image": "docs/p3.3/loop.png",
    "sections": [
      {
        "heading": "Choose the interval",
        "body": "Select an animated property and open Motion → Property loop. Choose the end key and the number of earlier keys to include.",
        "steps": [
          "Try keys at frames 1, 4, 6 and 20. At frame 6, include one previous key. Frames 4, 5 and 6 repeat in order until the authored key at 20.",
          "Check the seam. The loop includes both endpoints, so matching endpoints can create an extra beat."
        ]
      },
      {
        "heading": "Coordinate several properties",
        "body": "Repeat together aligns the checked values to a shared range. Pluto samples missing boundary values and inserts keys there.",
        "steps": [
          "Add a later key to interrupt the loop on that property. Other properties keep repeating until their own next keys.",
          "Click Remove loop to keep the existing keys and stop the repetition."
        ]
      }
    ],
    "tip": "L sets a temporary playback range. Shift+L changes animated values in your project and the resulting export."
  },
  {
    "id": "parenting",
    "title": "Parenting and transform layers",
    "category": "Motion",
    "summary": "Move a set of layers together while keeping their paint order and individual animation.",
    "shortcut": "Shift + T",
    "image": "docs/p8.2/parents.png",
    "sections": [
      {
        "heading": "Add a shared control",
        "body": "Select the scene layers that should move together. Press Shift+T, name the transform and check its children. A transform layer holds spatial controls and uses one timeline row.",
        "steps": [
          "Press K and move or rotate the new parent. Select a child and key its own motion relative to the parent.",
          "For an existing parent, select the child and press Cmd/Ctrl+Shift+H. Choose a drawing, group, symbol or transform."
        ]
      },
      {
        "heading": "Preserve a pose",
        "body": "Keep current pose adds a fixed offset so the child stays put on the current frame. The rest of the shot follows the new parent.",
        "steps": [
          "Inspect the first and last poses after relinking. Turn off Keep current pose when you want the child’s local values applied directly.",
          "Choose Stage to detach or Follow enclosing group to restore group motion. Detach children before deleting a parent."
        ]
      }
    ],
    "tip": "Parent links transfer spatial movement. Layer order, opacity, visibility and masks still come from the layer stack. A parent cannot follow its own child."
  },
  {
    "id": "camera",
    "title": "Camera animation",
    "category": "Motion",
    "summary": "Pan across a drawing, zoom into a detail and check the final shot boundaries.",
    "shortcut": "Shift + C",
    "image": "docs/p3.1/camera.png",
    "sections": [
      {
        "heading": "Frame the shot",
        "body": "Press Shift+C to add or select the camera. Use Camera → Camera guide to dim the area outside the shot.",
        "steps": [
          "At the start of the scene, place the camera over the opening shot and key its position. Move forward and drag the frame across the artwork.",
          "Pull a corner to zoom uniformly. The scale describes the area being captured. At 50% on both axes the image appears twice as large.",
          "Use the pivot and rotation controls for a roll. Equal X and Y scales preserve the proportions."
        ]
      },
      {
        "heading": "Check the output",
        "body": "Press J for a read-only camera preview. Play with Space and watch the edges for empty canvas. Press J again to return to drawing.",
        "steps": [
          "Hide the camera guide with its eye if the overlay distracts you. Playback and export still follow the camera.",
          "Camera → Remove camera restores the original framing. On an expanded canvas that shot remains inside the larger drawing."
        ]
      }
    ],
    "tip": "Extend the canvas before animating a long pan. In Alpine crossing, switch between the wide background and the moving crop with J."
  },
  {
    "id": "symbols",
    "title": "Reusable symbols",
    "category": "Motion",
    "summary": "Turn a drawing or group into a shared source and place several independently moving copies.",
    "shortcut": "Shift + B",
    "image": "docs/p3.4/nested.png",
    "sections": [
      {
        "heading": "Create and place",
        "body": "Select a drawing layer or group and press Shift+B. Alternatively choose Symbols → New symbol for a blank source with its own canvas, timing and rate.",
        "steps": [
          "Open Symbols → Symbol library with Cmd/Ctrl+L to add another placement. Each instance can have its own position, blending and clipping.",
          "Press U on an instance or right-click its row in Pluto Live and choose Edit symbol. Press Cmd/Ctrl+Return to apply and move up one level. Linked placements update together.",
          "Use the breadcrumbs to return through a nested symbol. Saving inside a source applies open source changes to the project."
        ]
      },
      {
        "heading": "Set playback per instance",
        "body": "Press Shift+U to change the source, starting time, initial pose and playback mode.",
        "steps": [
          "Choose Once, Loop, Ping-pong, Hold last frame or Freeze pose. Use the source speed or advance a source frame for every scene frame.",
          "Choose Symbols → Make independent before creating a unique variation. Nested references inside the new copy remain linked."
        ]
      }
    ],
    "tip": "A symbol cannot contain itself, even through another symbol. The library automatically hides choices that would create this loop."
  },
  {
    "id": "poses",
    "title": "Pose picker and markers",
    "category": "Motion",
    "summary": "Build a set of mouth shapes, blinks or gestures and cue them by hand on a symbol instance.",
    "shortcut": "P",
    "image": "docs/p3.2/CelStudio_P3.2.png",
    "sections": [
      {
        "heading": "Name the poses",
        "body": "Press U to enter a symbol source. Draw one mouth shape per frame or make a short sequence for a blink.",
        "steps": [
          "Press Shift+P and give the marker a unique name. Set the first and last frame to the same value for a still pose.",
          "For a blink, mark the full range. Select Repeat until the next pose for a cycle. Press Cmd/Ctrl+Return to apply and return."
        ]
      },
      {
        "heading": "Time the performance",
        "body": "Select an instance, press P and scrub to a cue. Click a thumbnail or press 1–9 while its numbered card is visible.",
        "steps": [
          "A diamond holds one frame. A solid underline marks a one-shot range. A dashed underline marks a repeating range. Drag a diamond to retime the action.",
          "Use K to see Time alongside transform keys. Click Remove pose to clear a cue. A later pose can interrupt an earlier action."
        ]
      }
    ],
    "tip": "Placed cues keep the source frame numbers they were given. Reapply a marker after changing its range if an existing cue should follow the new timing."
  },
  {
    "id": "group-playback",
    "title": "Group playback",
    "category": "Motion",
    "summary": "Repeat a drawing sequence while moving its parent group through the scene.",
    "shortcut": "⌥ / Alt + L",
    "image": "docs/p3.4/group.png",
    "sections": [
      {
        "heading": "Repeat a sequence",
        "body": "Select a group header and press Option/Alt+L. Choose the first and last source frames.",
        "steps": [
          "Set Once, Repeat or Ping-pong. Ping-pong reverses direction without showing either endpoint twice.",
          "Clear Automatic end to set a custom Play through frame. Key the group itself to keep its movement independent of the repeating content."
        ]
      },
      {
        "heading": "Loop part of a track",
        "body": "In drawing mode, select complete exposures on adjacent sibling rows. Choose Timeline → Loop selected drawings.",
        "steps": [
          "Include the complete mask chain in a group first if any row is clipped. Earlier and later exposures remain on their original tracks.",
          "Use Edit frame to jump from a repeated preview to the underlying drawing before painting. Remove playback restores ordinary timing and keeps the original keys."
        ]
      }
    ],
    "tip": "For a walk, repeat the legs inside the group and animate the group’s position. The stride can stay consistent over a long travel distance."
  },
  {
    "id": "paths",
    "title": "Vector paths and shapes",
    "category": "Vector & text",
    "summary": "Construct editable contours, draw with pressure and refine Bézier handles on the canvas.",
    "shortcut": "Shift + N",
    "image": "docs/p7.2/paths.png",
    "sections": [
      {
        "heading": "Create a contour",
        "body": "Choose Graphics → Draw paths to start a new path layer. On an existing vector layer, press Y to edit.",
        "steps": [
          "Use the Pen to click corners or drag to pull out curved segments. Click the first point to close the contour or press Return to leave it open.",
          "Try Pencil, Rectangle, Ellipse or Star for another starting shape. Use Subpath for an additional contour or hole.",
          "With Select, drag an anchor or an entire path. Shift-click selects multiple points. Option/Alt lets you move a handle independently."
        ]
      },
      {
        "heading": "Ink a vector drawing",
        "body": "Choose Graphics → New vector layer to create a separate row. Press B for the brush, G to fill a closed contour or E to cut an area.",
        "steps": [
          "Enable Pressure shapes before drawing to turn pressure variation into an editable outline. A uniform stroke has a centerline with adjustable width.",
          "Set fill, stroke, caps and joins. Choose Separate paths for independent rows or Combine paths to merge compatible rows."
        ]
      }
    ],
    "tip": "Edit the contour before adding a rig or mesh. Bound and mesh-deformed geometry can be read-only in the path editor."
  },
  {
    "id": "gradients",
    "title": "Gradient fills",
    "category": "Vector & text",
    "summary": "Shade a vector shape with a linear, radial or conical gradient containing up to 32 stops.",
    "shortcut": "⌘ + ⌥ + D / Ctrl + Alt + D",
    "image": "docs/p7.1/gradient.png",
    "sections": [
      {
        "heading": "Place a gradient",
        "body": "Open Graphics → Gradient on a vector layer and select a path on the canvas. The + in the header can instead add a new full-canvas vector rectangle using both inks.",
        "steps": [
          "Choose Linear, Radial or Conical. Drag across the shape to position the ramp. Move the handles to adjust direction or radius.",
          "Click the ramp or the + beneath it to add a stop. Drag an interior stop or set its numerical position. Edit its color and alpha inline."
        ]
      },
      {
        "heading": "Control the edges",
        "body": "A gradient needs at least two stops. Select an interior stop and press minus to remove it. Reverse flips the colors.",
        "steps": [
          "For Linear or Radial, choose Pad for a solid edge, Reflect for mirrored bands or Repeat for a repeating ramp.",
          "For Conical, drag the second handle to rotate the seam. Hide the handles with the eye to inspect the result."
        ]
      }
    ],
    "tip": "The path’s fill spans all frames, even when its shape morphs. Check several poses before settling on a highlight position."
  },
  {
    "id": "morph",
    "title": "Path morphing",
    "category": "Vector & text",
    "summary": "Animate selected anchors and handles so a single vector contour changes shape over time.",
    "shortcut": "⌘ / Ctrl + Shift + Y",
    "image": "docs/p7.2/morph.png",
    "sections": [
      {
        "heading": "Create a second shape",
        "body": "Select an unlocked vector layer. In Bloom, try Heart petals. Open Graphics → Morph paths and select the contour.",
        "steps": [
          "Move to a later frame. Drag a square anchor and its adjacent handles, or drag a round handle by itself. The first later edit anchors the original position at the layer start.",
          "Shift-click to select more points. Add key records selected points and handles. Key all records the current path."
        ]
      },
      {
        "heading": "Refine the transition",
        "body": "Use the overlapping circles to compare nearby outlines. Set outgoing Easing on a keyed point. Hold keeps the earlier shape until the next key.",
        "steps": [
          "Move pose transfers all point keys on that frame to an empty frame. Remove key affects only the selected points. The trash button clears the frame’s point keys across the layer.",
          "Duplicate the layer and choose Freeze at this frame to keep a static copy you can cut or reshape freely."
        ]
      }
    ],
    "tip": "A morph needs a stable number of points. Add enough anchors before animating and adjust only those needed for each pose."
  },
  {
    "id": "text",
    "title": "Text and typography",
    "category": "Vector & text",
    "summary": "Set an editable title, position a text box and control line breaks, tracking and outlines.",
    "shortcut": "⌘ / Ctrl + Shift + T",
    "image": "docs/p7.2/title.png",
    "sections": [
      {
        "heading": "Set type",
        "body": "Click the Text icon or choose Graphics → New text. Enter one or more lines in the text field.",
        "steps": [
          "Set the family, style, size, tracking, line height and alignment. Choose fill and outline colors.",
          "Drag the box to position it. Pull a handle to reflow lines. Enlarge the box if part of the title overflows."
        ]
      },
      {
        "heading": "Revise an existing title",
        "body": "Select the text layer and press Y. Click a letter on the canvas to place the insertion point, then type in the linked field.",
        "steps": [
          "Use Add font for a local TTF, OTF or TTC file. Check glyphs, line breaks and alignment in the finished shot.",
          "Press Shift+Y to time the reveal or K to move the whole title."
        ]
      }
    ],
    "tip": "Loaded fonts last for the current session. Projects store the font family name. Install the same font on each computer to preserve layout."
  },
  {
    "id": "reveal",
    "title": "Text and path reveals",
    "category": "Vector & text",
    "summary": "Reveal a line of type character by character or animate a vector outline along its length.",
    "shortcut": "Shift + Y",
    "image": "docs/p7.2/reveal.png",
    "sections": [
      {
        "heading": "Set the range",
        "body": "Select a title or vector row. Choose Graphics → Animate reveal and select Instant, Reveal or Hide.",
        "steps": [
          "Set the first and last frame of the transition. Both ends count toward its duration. Use the target buttons to take a value from the playhead.",
          "Scrub the range. Characters appear with their original line breaks. A vector contour draws along its length while the fill fades."
        ]
      },
      {
        "heading": "Layer the movement",
        "body": "Use Motion mode to animate the layer’s position or opacity independently of the reveal.",
        "steps": [
          "Compare the first readable frame with your sound cue. Adjust the reveal range to leave enough time for reading.",
          "For staggered elements, place them on separate layers and set a different start frame for each."
        ]
      }
    ],
    "tip": "For a handwriting effect, build open stroked paths in the order the pen should travel. Preview the stroke direction before adding motion."
  },
  {
    "id": "svg",
    "title": "Import SVG artwork",
    "category": "Vector & text",
    "summary": "Bring shapes and paths into Pluto for editing, animation and reuse.",
    "shortcut": "",
    "image": "docs/p4/paths.png",
    "sections": [
      {
        "heading": "Prepare the illustration",
        "body": "Use static SVG paths, basic shapes and linear or radial fills. Flatten unsupported appearance features in the source editor when preserving their look matters.",
        "steps": [
          "Drop the SVG onto the canvas or choose File → Import SVG. Check warnings about embedded images, masks, CSS, live text and animation.",
          "Compare the outline and gradient stops against the source design. Imported groups are flattened."
        ]
      },
      {
        "heading": "Make elements independent",
        "body": "Select the vector layer and press Y to inspect points and styling.",
        "steps": [
          "Use Graphics → Separate paths to create a group of editable rows if there is room. Adjust movement and timing on individual rows.",
          "Choose Combine paths only where the settings, animation keys and links can be retained."
        ]
      }
    ],
    "tip": "Save an untouched vector copy before adding a morph or binding the artwork. It gives you editable source geometry for later variations."
  },
  {
    "id": "bones",
    "title": "Bone setup",
    "category": "Rigging",
    "summary": "Build a joint hierarchy in a character’s resting pose and set the range of each joint.",
    "shortcut": "⌘ + ⌥ + B / Ctrl + Alt + B",
    "image": "docs/p7.2/setup.png",
    "sections": [
      {
        "heading": "Build the chain",
        "body": "Select a drawing, graphic or group of separate character parts. Open the Bones drawer and choose Setup. This mode defines the rest pose without adding animation keys.",
        "steps": [
          "Drag from shoulder to elbow. Start the next bone near the elbow tip and drag to the wrist. The joined ends form a chain.",
          "Press Return to finish, then drag joints into place. Choose Root to begin another chain. Name the bones and check their parent links."
        ]
      },
      {
        "heading": "Limit motion",
        "body": "Select a bone and set its angle limits. Independent rotation lets the joint follow its parent’s pivot while keeping its own orientation.",
        "steps": [
          "Give elbows and knees a slight bend to establish their preferred direction. Bind artwork to the bones and switch to Animate to test.",
          "Use Shift+W to show or hide the overlay. Rig → Edit rest artwork lets you paint the undeformed source. Toggle it off to review the pose."
        ]
      }
    ],
    "tip": "Place shoulders, elbows and knees over the intended centers of rotation. Small pivot errors are easiest to spot when you test an extreme bend."
  },
  {
    "id": "binding",
    "title": "Bind artwork",
    "category": "Rigging",
    "summary": "Control which bones influence each layer and how the surface bends at a joint.",
    "shortcut": "⌘ + ⌥ + J / Ctrl + Alt + J",
    "image": "docs/p7.2/bind.png",
    "sections": [
      {
        "heading": "Assign influences",
        "body": "Select a part within a rig. Open Rig → Bind artwork. Automatic weights depend on distance, radius and the influence weight of each bone.",
        "steps": [
          "Check specific bones to restrict that layer or choose Only selected for one attachment. Automatic removes the restriction. Off excludes the part from bone animation.",
          "Reduce an unwanted influence or set its weight to zero. Scrub through a bend to inspect the result."
        ]
      },
      {
        "heading": "Choose a binding method",
        "body": "Rigid follows the strongest bone. Smooth vectors moves each point and its two Bézier handles together. Local weights each point individually.",
        "steps": [
          "In Stride, select Near · Sleeve. Compare Smooth vectors with Rigid at a bent elbow.",
          "For a pixel layer, text or a symbol that needs to bend, add a mesh. These layers otherwise move as rigid pieces."
        ]
      }
    ],
    "tip": "Use a single rigid influence for a button or badge. Give cloth on both sides of an elbow access to both arm bones."
  },
  {
    "id": "animate-bones",
    "title": "Animate bones",
    "category": "Rigging",
    "summary": "Pose limbs with forward rotation and animate joint offsets directly over the scene.",
    "shortcut": "W",
    "image": "docs/p7.2/rig.png",
    "sections": [
      {
        "heading": "Pose a character",
        "body": "Select a rig or its bound artwork. Press W to enter Animate and Shift+W if you need to reveal the bones.",
        "steps": [
          "Move to a later frame and rotate a free bone by dragging. Shift-drag to offset its joint. The first later edit anchors the starting pose.",
          "Release to set the key. Press Escape during a drag to cancel. Use Cmd/Ctrl+K to toggle the selected channel’s key."
        ]
      },
      {
        "heading": "Check transitions",
        "body": "Use the drawer arrows or Option/Alt+Left and Right to move between keys. Adjust outgoing easing on the earlier key.",
        "steps": [
          "In Stride at frame 72, select Hips and Shift-drag downward a short distance. Watch the knees respond to the pinned feet.",
          "Play the shot without overlays. If you selected a repeated frame, use Edit frame to work on its underlying source."
        ]
      }
    ],
    "tip": "Animate the hips before refining feet and hands. It helps you judge weight and catches limbs reaching past their natural limits."
  },
  {
    "id": "ik",
    "title": "Inverse kinematics",
    "category": "Rigging",
    "summary": "Drive several bones from a single target and keep a hand or foot planted while the body moves.",
    "shortcut": "Shift + J",
    "image": "docs/p8.4/ik.png",
    "sections": [
      {
        "heading": "Pin a tip",
        "body": "In Bones → Setup → IK, select the final bone of a chain. Enable Pin tip with IK to create its target.",
        "steps": [
          "Set Chain to include the required bones up the parent hierarchy. Try two bones for a thigh and shin. Each bone can belong to only one IK chain.",
          "Set a slight bend at the knee or choose Reverse bend. Stretch at 100% keeps the ordinary reach. Raise the limit for deliberate exaggeration."
        ]
      },
      {
        "heading": "Animate the target",
        "body": "Press Shift+J and choose Animate → IK. A pink ring represents the position the chain is trying to reach.",
        "steps": [
          "Drag the ring upward and forward, then release to set a target key. If the tip falls short, check the remaining distance and joint limits.",
          "Move to the next contact frame, reposition the target and scrub back through the step."
        ]
      }
    ],
    "tip": "Targets use the rig’s local coordinates. Moving the whole rig also moves its targets. Move the hips within the rig to bend the knees over stationary feet."
  },
  {
    "id": "mesh",
    "title": "Mesh deformation",
    "category": "Rigging",
    "summary": "Bend a scarf, sleeve or painted surface by animating points in a triangular mesh.",
    "shortcut": "⌘ / Ctrl + Shift + M",
    "image": "docs/p7.2/mesh.png",
    "sections": [
      {
        "heading": "Cover the artwork",
        "body": "Choose a single artwork layer and open Rig → Mesh deformation. Setup defines which source pixels are covered.",
        "steps": [
          "Fit a grid to the art or the whole page. Insert additional points along bends or cut triangles where the surface should separate.",
          "Check coverage. Uncovered areas disappear from the result. For animated source artwork, check several frames before committing to a grid."
        ]
      },
      {
        "heading": "Animate the surface",
        "body": "In Animate, drag a point or Shift-click several. Use the arrow keys for small changes.",
        "steps": [
          "Try Push on Scarf · Mesh in Stride. Change radius and strength to control the affected region. Pin points temporarily to protect the attachment.",
          "Use Key selection or Key all to record offsets. Play the shot to see mesh, bone and layer animation together."
        ]
      }
    ],
    "tip": "Regenerating the grid replaces its vertex keys. Save a version first. Mesh-deformed vectors render at source resolution, and removing the mesh restores access to the source points."
  },
  {
    "id": "effects",
    "title": "Live effects",
    "category": "Effects",
    "summary": "Build a stack of filters and motion modifiers while working on the main canvas.",
    "shortcut": "Shift + F",
    "image": "docs/p8.4/grade.png",
    "sections": [
      {
        "heading": "Add and arrange",
        "body": "Select an unlocked scene layer, symbol or group. Press Shift+F or click the sparkles in the vertical strip beside Layers.",
        "steps": [
          "Click + to browse the gallery. Search for an effect by name or a term such as “outline” or “green screen”. Click a tile to add it.",
          "Select a property. Drag its slider for a live preview or type a value. Release to commit or press Escape during the drag to cancel.",
          "Double-click an effect to rename it. Use arrows to move one effect. Select several with Shift or Cmd/Ctrl to copy, paste or remove them together."
        ]
      },
      {
        "heading": "Compare and commit",
        "body": "Motion modifiers run before image filters. Image filters run from top to bottom. A child’s stack is processed before its parent’s.",
        "steps": [
          "Use Before or drag the Split divider to compare against the layer without its stack. Draft halves the preview dimensions for faster feedback.",
          "Bypass effects preview leaves the export unchanged. An individual effect’s eye disables it in both preview and export.",
          "Use Effects → Bake frame to pixels for a still copy held across the scene. This uses an extra timeline row and keeps the original available."
        ]
      }
    ],
    "tip": "Each stack can hold 16 entries. Bones and Mesh open separate rig controls outside those slots. Reset removes the selected effect’s keys as well as restoring its defaults."
  },
  {
    "id": "effect-keys",
    "title": "Animate an effect",
    "category": "Effects",
    "summary": "Place property keys, change their timing and compare the live result with the original scene.",
    "shortcut": "⌘ / Ctrl + K",
    "image": "docs/p7/timeline.png",
    "sections": [
      {
        "heading": "Key one value",
        "body": "In Afterglow, open Effects on Faint wishes and select Far focus. Select Radius at frame 1 and set it to 0 px.",
        "steps": [
          "Use the diamond to add a key if one is missing. With Auto key enabled, move to frame 24 and change Radius to 18 px.",
          "Scrub the playhead between keys. Choose the earlier key and change its outgoing easing. Drag the later diamond to frame 32 for a slower focus shift."
        ]
      },
      {
        "heading": "Manage keys",
        "body": "Cmd/Ctrl+K toggles the focused property’s key. Shift+K keys the visible controls for the selected effect. Option/Alt+Left and Right jump between keys.",
        "steps": [
          "Click a color swatch to edit RGBA. Its diamond keys the color and alpha together. The eyedropper samples the scene before this layer’s stack.",
          "Choose Split to compare an intermediate frame. Switch back to Result before editing distortion handles."
        ]
      }
    ],
    "tip": "An animated parameter can receive a new key when edited at the playhead. Check the current frame before changing a value."
  },
  {
    "id": "stroke-shadow",
    "title": "Stroke and drop shadow",
    "category": "Effects",
    "summary": "Frame a silhouette with a contour and create depth with a soft or crisp shadow.",
    "shortcut": "",
    "image": "docs/p7/shadow.png",
    "sections": [
      {
        "heading": "Style the edge",
        "body": "Add Stroke in Effects. Choose Outer to preserve the interior, Inner to keep the existing footprint, or Center to straddle the edge.",
        "steps": [
          "Set width, opacity and color. Compare anti-aliasing on and off at 100% zoom.",
          "In Afterglow, try the Gilded rim effect on the lantern. Animate the color with the diamond beside its swatch."
        ]
      },
      {
        "heading": "Place the shadow",
        "body": "Add Drop shadow. Adjust the X and Y offsets, then set blur, color and alpha.",
        "steps": [
          "Use a global offset for a consistent screen direction. Choose local space when the shadow should turn with the layer.",
          "With local offsets, enable Scale blur for softness that scales with the artwork. Reorder Stroke and Drop shadow to compare their edges."
        ]
      }
    ],
    "tip": "A small blur and short offset can separate overlapping shapes. Inspect the outline against both bright and dark parts of the background."
  },
  {
    "id": "focus-color",
    "title": "Blur, sharpness and adjustments",
    "category": "Effects",
    "summary": "Control depth of field, enhance details and grade the color of a layer or group.",
    "shortcut": "",
    "image": "docs/p7/blur.png",
    "sections": [
      {
        "heading": "Choose a depth plane",
        "body": "Apply Gaussian blur to a distant layer and increase Radius while watching the edge of the subject.",
        "steps": [
          "Choose Expand for a blur that spreads beyond the original shape or Clip to contain it within the source bounds.",
          "Add Sharpness to a detail layer. Adjust Amount and Radius at actual size. Reduce the amount if a bright halo forms."
        ]
      },
      {
        "heading": "Shift the lighting",
        "body": "Add Adjustments. Hue rotates the colors, Saturation changes intensity, Brightness shifts light levels and Contrast widens or compresses their range.",
        "steps": [
          "In Afterglow, select Firelight. Scrub the shot to see its hue and brightness change.",
          "Enable Split, then drag the divider across the light source. Check the middle of each transition as well as its first and last frames."
        ]
      }
    ],
    "tip": "Try a small change in brightness and saturation before a large hue shift. It can preserve the original palette while suggesting a change of light."
  },
  {
    "id": "chroma-key",
    "title": "Chroma key",
    "category": "Effects",
    "summary": "Remove a colored backdrop and inspect the remaining silhouette over another layer.",
    "shortcut": "",
    "image": "docs/p7/library-fx.png",
    "sections": [
      {
        "heading": "Sample a background",
        "body": "Select the source layer and add Chroma key. For video intended in the final shot, check that Reference only is off.",
        "steps": [
          "Choose Pick. Sample a representative patch of the background away from the subject and edges.",
          "Use Chromaticity to target a hue across changes in brightness. Use RGB to compare the full color value."
        ]
      },
      {
        "heading": "Refine the boundary",
        "body": "Adjust Threshold until the background drops out. Increase Feather gradually to soften the transition.",
        "steps": [
          "Place a contrasting test color underneath the layer and scrub several frames. Look for holes in the subject and colored fringes.",
          "If the lighting changes, key the sampled color, threshold or feather at the point of change. Hide the test background before transparent export."
        ]
      }
    ],
    "tip": "The picker samples the composited scene before the selected layer’s stack. Hide any foreground art covering the color you need."
  },
  {
    "id": "stylize",
    "title": "Line Boil, pixelate, halftone and turbulence",
    "category": "Effects",
    "summary": "Animate the lines of a held drawing, add a heat shimmer or turn tones into graphic blocks and printed dots.",
    "shortcut": "",
    "image": "docs/p7/turbulence.png",
    "sections": [
      {
        "heading": "Make a drawing boil",
        "body": "Select a layer with a held drawing. Press Shift+F, click + and choose Line Boil in Distortion. Press Play. The default loop uses three variations held for two frames each, so it repeats every six frames without keyframes.",
        "steps": [
          "Set Amount to 1–2 px for a subtle wobble. Smaller Size values give lines a tighter wiggle. Larger values make broader bends.",
          "Raise Hold frames to slow the changes. Set Variations to choose how many different shapes appear before the loop repeats. Try another Seed for a different pattern.",
          "Apply Line Boil to a group to keep outlines and fills together. For moving outlines over still color, apply it to the ink layer alone.",
          "Key Amount down to zero to settle on the original drawing. Use the effect’s eye to switch it off for both playback and export."
        ]
      },
      {
        "heading": "Simplify tone",
        "body": "Add Pixelate and set the block size. Its grid can follow the center of the visible layer bounds or a precise pixel pivot.",
        "steps": [
          "For a print look, add Halftone. Set Ink to black or Color, then adjust the dot size, rotation and bleed.",
          "Use Split to check how much facial detail survives. Compare the result at export size."
        ]
      },
      {
        "heading": "Create a moving edge",
        "body": "Use Turbulent Displace to vary the surface. Size sets the scale of the pattern. Intensity controls the displacement and Seed picks a different starting pattern.",
        "steps": [
          "Choose Continuous for heat shimmer. Choose Discrete to change the pattern in steps and set Frames per evolution to control the timing.",
          "Use zero frames per evolution to stop automatic motion. Set Evolution cycle to zero to remove a repeating pattern."
        ]
      }
    ],
    "tip": "Try Heat shimmer in Afterglow. Keep displacement small on thin outlines so the motion reads as vibration without breaking the silhouette."
  },
  {
    "id": "warp",
    "title": "Perspective and warp",
    "category": "Effects",
    "summary": "Animate a four-corner plane or deform a surface with a 4 × 4 control grid.",
    "shortcut": "",
    "image": "docs/p7/perspective-fx.png",
    "sections": [
      {
        "heading": "Fit a plane",
        "body": "Add Perspective to an unlocked layer. Choose Result so the controls appear on the main canvas.",
        "steps": [
          "Drag a corner to fit one point. Drag an edge to move its two endpoints together. Use exact coordinates when aligning adjacent edges.",
          "Key the corner positions, move the playhead and fit them again to animate the surface."
        ]
      },
      {
        "heading": "Bend a region",
        "body": "Choose Warp for a flexible grid with 16 draggable points. The controls begin in output-page coordinates.",
        "steps": [
          "Move outer points to define the border, then pull interior points to bow the middle. Keep nearby grid lines from crossing.",
          "Compare with Before and inspect the motion between poses. Reset clears the effect keys, so duplicate the effect before testing a major variation."
        ]
      }
    ],
    "tip": "Use the Perspective effect when the surface must move over time. For a single permanent change to selected pixels, use Transform → Perspective."
  },
  {
    "id": "motion-effects",
    "title": "Noise, spin and orientation",
    "category": "Effects",
    "summary": "Add a controlled shake, rotate continuously or make a drawing face its direction of travel.",
    "shortcut": "",
    "image": "docs/p7/library-fx.png",
    "sections": [
      {
        "heading": "Shake or rotate",
        "body": "Add Noise to vary a transform channel or opacity. Choose Add, Replace or Multiply according to how the effect should combine with existing keys.",
        "steps": [
          "Set a range, seed and hold time. Longer holds keep the same variation visible across several frames.",
          "Add Spin for continuous rotation. Set direction and turns per second. Key the rate to accelerate while retaining the angle already traveled."
        ]
      },
      {
        "heading": "Follow a route",
        "body": "Animate position first. Add Orient Along Motion Path to turn the layer with its trajectory.",
        "steps": [
          "Use the rotation offset to align the character’s forward direction with the path. Let the layer hold its heading at rest if desired.",
          "Scrub tight corners and stationary sections. Adjust the path handles or authored rotation where a turn looks abrupt."
        ]
      }
    ],
    "tip": "Noise changes the selected property. For texture that moves within the painted silhouette, try Turbulent Displace instead."
  },
  {
    "id": "parallax",
    "title": "Parallax",
    "category": "Effects",
    "summary": "Separate depth planes by changing how strongly each layer follows a camera pan.",
    "shortcut": "",
    "image": "docs/p6.2/depth.png",
    "sections": [
      {
        "heading": "Assign depth",
        "body": "Select a background layer and add Parallax. The first application adds a camera if the scene needs one.",
        "steps": [
          "Animate camera position over several frames. At 0% depth the layer moves normally. At 100% the effect cancels the camera pan.",
          "Try intermediate depths on distant scenery while keeping near objects closer to 0%. Camera scale and roll still apply."
        ]
      },
      {
        "heading": "Anchor the composition",
        "body": "Go to the frame where the layers should line up. Choose Camera → Reset parallax origin to anchor unlocked parallax layers to that camera position.",
        "steps": [
          "Scrub toward both extremes. Press J for the camera view and check for exposed edges.",
          "Extend the canvas and add background detail where movement reveals an empty edge."
        ]
      }
    ],
    "tip": "Compare two broad shapes first. Once their relative speed reads as depth, add smaller details to the corresponding layers."
  },
  {
    "id": "assets",
    "title": "Project assets",
    "category": "Media & export",
    "summary": "Organize reusable images, animation, movies and sound in one project library.",
    "shortcut": "⌘ / Ctrl + Shift + A",
    "image": "docs/p3.5/assets.png",
    "sections": [
      {
        "heading": "Collect media",
        "body": "Open Symbols → Project assets from a scene. The browser can preview each source before you place it.",
        "steps": [
          "Create a folder for a character, scene or type of media. Click Import files or drop images, movies and sound onto the folder.",
          "Search or filter the collection. Rename, move or duplicate items to keep the working library easy to scan."
        ]
      },
      {
        "heading": "Place another instance",
        "body": "Move to the desired frame. Choose an item, check its preview and click Place at frame.",
        "steps": [
          "Use Edit source to change shared artwork. A still image is an editable one-frame symbol. Placing a sound reuses the full recording even if another clip was trimmed.",
          "Select a placement and press Shift+U for its instance settings. Check its timing before placing the next asset."
        ]
      }
    ],
    "tip": "Store one master cycle and place multiple instances. Each placement can have its own timing without a duplicate copy of the media."
  },
  {
    "id": "audio",
    "title": "Import and mix audio",
    "category": "Media & export",
    "summary": "Place a track at a cue, scrub the waveform, trim a clip and automate the level.",
    "shortcut": "⌘ + ⌥ + I / Ctrl + Alt + I",
    "image": "docs/p3.5/sound.png",
    "sections": [
      {
        "heading": "Place and sync",
        "body": "Move the playhead to the desired start and choose Sound → Import sound. Supported sources include WAV, MP3, AIFF, M4A, AAC, FLAC, OGG and Opus.",
        "steps": [
          "Press Space to listen. Enable Sound → Scrub audio and drag across the waveform to find a consonant or beat.",
          "Click a clip label or choose Sound → Edit sound. Adjust start, trim or split the clip, then preview it."
        ]
      },
      {
        "heading": "Draw a volume change",
        "body": "Select a clip and click the level graph or enter the time in seconds from the clip start. Set a level in dB and click Set key.",
        "steps": [
          "Drag a dot vertically. Pair a quieter key with a later return to the original level to lower music under dialogue.",
          "Use Fade in or Fade out at clip edges. These replace keys in the chosen duration. Preview clip and click Apply to commit."
        ]
      }
    ],
    "tip": "If an entire symbol is silent, check its visibility, Sound → Mute layer audio and its instance settings. Place continuous dialogue on a parent timeline so mouth-pose changes do not interrupt it."
  },
  {
    "id": "recording",
    "title": "Record a voice take",
    "category": "Media & export",
    "summary": "Capture dialogue, review the recording and place it on a scene or symbol timeline.",
    "shortcut": "",
    "image": "docs/p3.5/record.png",
    "sections": [
      {
        "heading": "Prepare a take",
        "body": "Position the playhead at the intended start. Choose Sound → Record voice, select an input and name the take.",
        "steps": [
          "Click Record. Allow microphone access if prompted. Speak a short test phrase while checking the peak meter.",
          "Click Stop and review with Play. Choose Discard to try the line again."
        ]
      },
      {
        "heading": "Place the best version",
        "body": "Add take places the recording at the original playhead. A long take can extend the scene. Undo removes the placement and its extension together.",
        "steps": [
          "Open Sound → Edit sound to trim extra silence or fade a breath. Apply the edit and play with the animation.",
          "If you are animating speech, scrub the waveform for cue frames and place your mouth shapes with the Pose picker."
        ]
      }
    ],
    "tip": "A take can run up to 120 seconds. Record long dialogue in separate phrases so you can replace one line without repeating the whole performance."
  },
  {
    "id": "video",
    "title": "Video import and tracing",
    "category": "Media & export",
    "summary": "Bring in a movie as a drawing reference, a visible animated layer or a source of sound.",
    "shortcut": "",
    "image": "docs/p3.5/video.png",
    "sections": [
      {
        "heading": "Choose what to import",
        "body": "Drop a local MP4, MOV or M4V on the canvas or choose File → Import video. Set the source range, picture size and frame rate.",
        "steps": [
          "Choose Video and linked audio to keep them together, or Audio only to extract sound. Pluto reads the first picture and audio streams.",
          "Leave Place at frame unchecked to keep the clip in Assets for later. Shorten the range or reduce resolution if the import is too large."
        ]
      },
      {
        "heading": "Trace or include",
        "body": "A default movie placement plays once at 45% opacity with Reference only enabled. It stays out of the final render.",
        "steps": [
          "Add a drawing row above the clip. Step through the action, creating a new drawing at each change of pose.",
          "To include the movie and its sound, clear Reference only in Sound or Instance settings. Check opacity in Layers and preview the shot."
        ]
      }
    ],
    "tip": "Imports can span 120 seconds at 1–36 fps. Pluto embeds opaque JPEG frames and mono audio. Save the complete .celproj folder before moving the original movie."
  },
  {
    "id": "psd",
    "title": "Layered PSD exchange",
    "category": "Media & export",
    "summary": "Bring a layered painting into a scene or send one frame to another editor with its layer structure.",
    "shortcut": "",
    "image": "docs/p6.8/psd-import.png",
    "sections": [
      {
        "heading": "Import a painting",
        "body": "Drop an 8-bit RGB PSD onto the canvas or choose File → Import PSD. Compare Editable layers with Merged image in the preview.",
        "steps": [
          "Use New project at original size or Current scene. Center and crop preserves pixel size. Fit inside scales the entire painting proportionally.",
          "Review the result. In a current scene, multiple layers become a group and hold from the playhead through the last frame. Check masks and blend modes."
        ]
      },
      {
        "heading": "Deliver a layered frame",
        "body": "Choose the frame and open File → Export layered PSD. Review the preview and compatibility report before saving.",
        "steps": [
          "Check which artwork will become pixels. Text, vectors, rig poses, symbols and spatial effects render at the chosen time. A filtered folder can be flattened.",
          "Use Copy report to keep the compatibility notes, then Save PSD. Keep the .celproj for editing motion, live effects and sound."
        ]
      }
    ],
    "tip": "Choose the merged import for a closer visual match if a Photoshop adjustment, live mask or layer style changes the editable result."
  },
  {
    "id": "export",
    "title": "Export an animation",
    "category": "Media & export",
    "summary": "Choose an output format, check the camera crop and render a movie with sound.",
    "shortcut": "⌘ + ⌥ + M / Ctrl + Alt + M",
    "image": "docs/p6.10/camera-view.png",
    "sections": [
      {
        "heading": "Check the shot",
        "body": "Press J to inspect camera framing. Set scene duration to include the intended final pose. Preview loops and editor-only guides stay out of exported frames.",
        "steps": [
          "For a shareable movie with sound, choose File → Export MP4. For partial transparency, use transparent MOV or a PNG sequence. GIF is a silent loop.",
          "Choose the current scene or all scenes as needed. Confirm the range, dimensions and output rate. A different export rate changes frame sampling."
        ]
      },
      {
        "heading": "Write an MP4",
        "body": "Select whether to include audio. H.264 MP4 composites transparent areas over white. Enable a solid scene color for a different backdrop.",
        "steps": [
          "Choose a new filename in a writable folder. Start the export. Pluto renders a snapshot so you can continue editing.",
          "Open the finished movie. Check the first and last frames, a scene transition and a spoken cue against the original timing."
        ]
      }
    ],
    "tip": "MP4 needs FFmpeg with H.264 and AAC support. If the encoder is unavailable, export a PNG sequence to preserve the rendered frames."
  },
  {
    "id": "gif",
    "title": "Animated GIF",
    "category": "Media & export",
    "summary": "Create a looping preview with control over palette size, edge transparency and dithering.",
    "shortcut": "",
    "image": "docs/p6.9/gif.png",
    "sections": [
      {
        "heading": "Tune the palette",
        "body": "Choose File → Export animated GIF. Select the range and output size. Scrub the preview to a frame with gradients and thin detail.",
        "steps": [
          "Set 4–256 colors and compare the preview. Higher Quality spends more time refining the palette.",
          "Enable Dither to soften banding in gradients. Disable it for clean pixel art. Choose Loop forever for a repeating clip."
        ]
      },
      {
        "heading": "Inspect transparent edges",
        "body": "GIF pixels are either transparent or opaque. At cutoff 128, alpha levels below 128 disappear and the remaining pixels become opaque.",
        "steps": [
          "For soft glows, try a matte that matches the destination background or use transparent MOV.",
          "Check the effective rate and duration. GIF delays are measured in 10 ms units. Choose a fresh filename and export."
        ]
      }
    ],
    "tip": "Use Firefly to test the tail glow around the silhouette. GIF has no sound, and playback timing can vary between viewers."
  },
  {
    "id": "transparent-video",
    "title": "Transparent video",
    "category": "Media & export",
    "summary": "Export a ProRes 4444 MOV with soft edges, translucent effects and optional sound.",
    "shortcut": "",
    "image": "docs/p6.9/mov-alpha.png",
    "sections": [
      {
        "heading": "Prepare transparency",
        "body": "Choose File → Export transparent MOV. Leave Omit scene background enabled to remove the solid scene color from this export.",
        "steps": [
          "Hide any painted background layers you want to exclude. Choose the range and size. Keep the aspect ratio locked.",
          "Switch between checkerboard, black and white backdrops to inspect glows and soft edges. These backdrops affect only the preview."
        ]
      },
      {
        "heading": "Export the shot",
        "body": "Choose the output frame rate and whether to include AAC audio. The preview is silent.",
        "steps": [
          "Export to a new .mov file. Check the result over a contrasting background in a compositor that reads alpha.",
          "If your FFmpeg installation lacks a compatible ProRes 4444 encoder, choose an image sequence with PNG to retain partial transparency."
        ]
      }
    ],
    "tip": "A painted sky still fills the frame even when you omit the scene color. Toggle its layer eye before starting the export."
  },
  {
    "id": "image-sequences",
    "title": "PNGs and image sequences",
    "category": "Media & export",
    "summary": "Import numbered frames, export a single still or render individual drawings and full frames.",
    "shortcut": "⌘ + ⌥ + E / Ctrl + Alt + E",
    "image": "docs/p6.9/image-sequence.png",
    "sections": [
      {
        "heading": "Bring in frames",
        "body": "Place the playhead at the start of the sequence and choose File → Import PNG sequence. Check the numerical order in the preview before confirming.",
        "steps": [
          "Each PNG occupies one frame on a new top row starting at the playhead. The scene extends if needed.",
          "For a single finished still, select the desired frame and choose File → Export current PNG."
        ]
      },
      {
        "heading": "Render a sequence",
        "body": "Choose File → Export image sequence. Timeline frames includes holds and blank frames in the final composite. Individual drawings samples each visible exposure once and names files by layer.",
        "steps": [
          "Use PNG, TIFF or TGA for alpha. JPEG and BMP use an opaque matte. Nearest pixel keeps hard edges when resizing.",
          "Choose Step, first number and digit count. Source frame preserves frame numbers. In Firefly, exporting 24 frames with Step 3 creates eight images at frames 1, 4, 7, 10, 13, 16, 19 and 22.",
          "Choose a new destination folder. Check file order and transparency in the receiving program."
        ]
      }
    ],
    "tip": "Use Timeline frames for a final shot with masks, blend interactions, live text, symbols or movies. Individual drawings isolates each drawing row."
  }
];
