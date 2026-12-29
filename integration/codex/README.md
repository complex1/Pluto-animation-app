# Draw and animate in Pluto from Codex

Use a separate **Pluto Studio** project in Codex for your artwork. The MCP server sends small commands to the running editor. It reads the current document, including unsaved edits, and returns rendered PNG previews. No separate OpenAI API key is needed for this bridge.

## Start an animation chat

1. Open a build of Pluto with **File → Connect to Codex** and turn it on. The title shows **Pluto · Codex connected**. The badge beside the project name shows the connected scene. Click it to review the last Codex edit or choose **Disconnect**. The setting resets when the app closes.
2. Open **Pluto Studio** in Codex and start a chat there. Use `/mcp` to check that `pluto` is available.
3. Describe the shot, the character and when you want the action to happen. Refer to poses by name and use the frame numbers you see in Pluto.

Try these prompts with the corresponding projects.

> Show me the current scene and tell me which characters have expression controls. Leave the playhead where it is.

> Open Stroll. Have June blink at frame 25, look ahead again at 29 and laugh from 49 to 58. Keep her walk unchanged. Show me frames 26 and 52.

> In Stride, give Mira a small nod between frames 12 and 24. Keep the foot targets fixed. Make it one undoable change.

> Create a 1280 × 720 shot at 24 fps lasting three seconds. Use my separate body, arm and face PNGs. Rig the shoulders, make a face symbol from the expression files and animate a wave. Show me the key poses.

## Supply artwork and projects

The default workspace is `~/Pluto Studio`. Under **Projects**, put complete `.celproj` folders. Under **Assets**, put PNG or JPEG files. Use unique filenames. If a chat attachment provides a local file, Codex can copy it into Assets. A paste that supplies only a visual reference cannot be used as the original PNG. Files must be regular files without links.

For pre-separated artwork, use transparent PNGs on matching canvases with a little overlap at each joint. Use the same dimensions for each face pose.

A project already open outside the workspace can be edited live after you connect. Project browsing and new copies use **Projects**. An unsaved scene must be saved before chat can switch projects. **Save copy** writes a fresh folder and makes it the active project. The original stays untouched. You can also use the normal Save command in Pluto.

## AI Character Preparation

Start with **one full-body PNG or JPEG**. A front-facing drawing with a clear face, visible hands and feet and a little space between the limbs works best. Transparent backgrounds and solid colors are easiest to cut. Attach the file in Pluto Studio or put it in **Assets**.

> Prepare the attached drawing as a reusable character called Fern. Check the cutouts, rig the body with pinned feet, add expressions and lip-sync shapes, and show me the result on this canvas.

Codex can first show a **review sheet** without changing the scene. It contains the skeleton, the cutout for each visible body part, example expressions and speech poses. Ask for corrections in plain language, such as “Keep the scarf with the coat and move the left wrist to the end of the sleeve.”

Preparation adds an editable rig with up to 14 cutouts, including separate hands and feet when visible. The head and mouth share the head bone. By default, two leg chains use inverse kinematics and the arms use rotation keys. Ask for IK on all limbs or no IK. The default reusable character contains the rig. For direct access to every part in the main timeline, ask for an expanded group instead.

The expression and mouth are independent editable symbols. Combine them or change one at a time.

| Track | Available poses |
| --- | --- |
| Expression | Original, Blink, Happy, Sad, Angry, Surprised, Wink |
| Mouth | Rest, MBP, FV, TH, L, AI, E, O, U, WQ, CH, S |

> Have Fern blink from frame 8 through 10. Mouth “me” with MBP on 8, E on 10 and Rest on 16. Preview frames 9, 10 and 12.

The cue tool uses the character's own timeline. Each pose holds until the next cue on its track. Use `preview_character_cues` with a scene frame to inspect the proposed render, cue list, cutout names and affected placements. Discarding a preview keeps the live project, playhead and Undo history unchanged.

To change just the shot on layer 12, pass `instance=12` and `make_unique=true` to both the preview and `cue_character`. The duplicate and all cues form one Undo step. Later, specify that same layer with the original rig name and omit `make_unique`. This isolates expression and mouth timing. The nested artwork definitions stay linked. To change every linked placement deliberately, review the shared preview and pass `confirm_shared=true`. Placement count includes direct uses in other scenes and symbol definitions. The named placement list covers the active timeline. An indirect reference can appear many times. Cues affecting indirect placements also require shared confirmation. The mouth shapes are ready to key for dialogue. This workflow does not transcribe a recording or detect phoneme times.

**How it works**. On a Mac with the optional helper, Apple Vision suggests body and facial landmarks. On macOS 14 or later it can also suggest a foreground mask for detailed backgrounds. Local image analysis uses the silhouette, colors and linework when landmarks are unavailable. Codex can inspect the result and correct the outlines and landmarks. The bridge samples nearby colors under moving joints and draws stylized variations of facial features. Crossed limbs, hidden details, profiles, tiny faces and large rotations can need additional artwork. The original file stays unchanged.

Source sides must be 64–4096 px and the file must be at most 12 MiB. Use a figure at least 100 px tall. Larger images use a working copy up to 1280 px on the long side. A complete preparation needs 16 free layers during assembly and up to three free symbol slots. Use an expanded rig on canvases larger than 4096 px.

## Editing and undo

One successful batch is one native Undo step. A prompt that needs multiple batches creates multiple steps. Use **Edit → Undo**, **Edit → Redo** or request either in chat. History is shared with your manual edits. Undoing a change after saving alters the live canvas, leaving the saved version on disk until you save again.

If Pluto reports that the canvas changed, inspect it before retrying. Finish a brush gesture, preview, playback or dialog before editing. Return to the main scene when inside a symbol. Codex can target a shared symbol definition from there. A change in that definition affects all its instances. For independent timing, set pose cues on an instance.

## What connects

The local [Codex MCP configuration](https://developers.openai.com/codex/mcp/) starts `server.py` over standard input and output in a trusted artist workspace. The server communicates with the editor over a private Unix socket at `~/.pluto-codex/live.sock`. The app accepts a single connected editor per Mac or Linux account. No HTTP server is opened. The socket checks the operating system user. Other programs running under that same account can issue supported commands while connected. Anything returned to Codex, including selected artwork previews, can be processed as chat context.

| Tool | Purpose |
| --- | --- |
| `status`, `list_workspace` | Inspect the scene, layer IDs, bones, pose markers, selection and available projects and images. |
| `preview`, `preview_asset`, `show_frame` | Render a frame without moving the playhead, inspect source art or move to a frame. |
| `new_project`, `open_project`, `save_copy` | Create, switch or save under a fresh name. |
| `apply_edits` | Validate a batch on a draft, then commit and redraw once. |
| `analyze_character` | Return a PNG review sheet, source hash, proposed guides and warnings without editing. |
| `prepare_character` | Add the bound cutouts, expressions, speech shapes and optional reusable symbol in one edit. |
| `preview_character_cues` | Render a cue plan and check which placements it affects. |
| `cue_character` | Apply reviewed face and speech cues in one edit, optionally making a placement independent. |
| `undo`, `redo` | Use the editor's shared history. |

Each write requires the current token from the editor. The server never retries writes automatically. If a request times out, inspect the canvas before replaying it. Current project, selection, playhead and history changes can invalidate the token.

The nine batch actions are `import_image`, `create_expressions`, `create_rig`, `set_pose`, `key_bone`, `key_ik`, `key_layer`, `make_symbol` and `place_symbol`. Layer IDs or unique layer names select targets. A source ID addresses an existing symbol's local timeline. `make_symbol` converts an active scene layer or group in place. Keyed positions are offsets from stage center. Placement coordinates and bone endpoints are pixels measured from the top left. Rotation is clockwise in degrees. Scale and opacity use percentages. Frame 1 is the first drawing.

A single batch accepts 1–128 actions and at most 24 MiB of encoded request data. Individual images may be up to 12 MiB and 4096 pixels per side. A batch allows 64 Mi pixels of decoded images and the same amount of placed tiles. The normal Pluto project limits still apply. Rigs use rigid part bindings with optional IK.

## Local setup from source

The integration is in this source tree. Earlier packaged releases lack the menu command. Follow [the desktop build instructions](../../docs/SETUP.md) with Qt Network installed. The live transport targets macOS and Linux. This version was tested on Apple silicon. Windows builds omit the connection.

Use Python 3.11 and a virtual environment from the source root. The setup helper leaves existing, different settings intact. Keep this checkout and interpreter at stable paths, or copy the integration folder to an application support directory before setting up.

```sh
python3.11 -m venv build/creator
build/creator/bin/python -m pip install -r integration/codex/requirements.txt
build/creator/bin/python -I integration/codex/setup_workspace.py
codex app "$HOME/Pluto Studio"
```

On macOS, setup uses Xcode Command Line Tools and a macOS 14 or newer SDK to compile `VisionCharacter.swift` next to the server. When the helper is unavailable, automatic silhouette and ink analysis and visual guide corrections still work. To upgrade an existing workspace, update its server files and virtual environment, preserve any local instructions when merging `artist-workspace.md` into `AGENTS.md`, and start a new chat.

If you set `PLUTO_WORKSPACE`, supply the same absolute directory to the setup helper and to Pluto. Start the editor normally and use File to connect, or pass `--codex` as the only argument to opt in for that launch. Run `codex mcp get pluto` in the trusted workspace to check registration. To disable the integration, disconnect in Pluto and remove the Pluto server entry from that workspace's `.codex/config.toml`.

### Tests

```sh
cmake --build build/dev --target Pluto codex_actions_tests --parallel 4
ctest --test-dir build/dev -R '^codex_(actions|live)$' --output-on-failure
build/creator/bin/python -m unittest discover -s tests -p 'character*_test.py'
build/creator/bin/python tests/codex_mcp.py build/dev/Pluto.app/Contents/MacOS/Pluto
```

On Linux, use `build/dev/Pluto` for the last command. The optional MCP test launches the real editor and an official MCP client in a temporary workspace. It exercises every tool and action, including rendering nested face changes, undo, redo and rig reuse.
