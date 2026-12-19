# Hands-on checks on a Windows PC

Everything else is checked automatically on GitHub's Windows machines on
every change: about 190 regression tests, start-up from a folder with
non-English characters, a clean shutdown, crash reports, and a scripted run
through the app itself (`--window-self-test`): every play window and the
character builder open and close, the fighting match runs, a stage is built
with the editor's buttons (ground, start point, nudge, snap, duplicate,
undo, redo), saved and reopened in a non-English folder, played, and
recovered from an autosave. Video decoding and seeking through the app's own
code are tested with a real MP4. What those machines cannot do is listed here: real
speakers, real file pickers, game pads, and judging what is on screen.

Use the newest verified build from
[Hugging Face](https://huggingface.co/datasets/mtbstudio1/studio/tree/main/latest/claude-physics-development)
(`MTBStudioX-Pro-<version>-x64.zip`). Extract it anywhere and run
`MTBStudioX Pro.exe`. The version is in the window title. When something is
wrong, note the version, what you did, and what happened; if the app closed
by itself, also send the two files it left in
`%LOCALAPPDATA%\MTBStudioX Pro\crashes`.

Each check below names the matching item in `BUILD_CHECKLIST.md`. Tick it
there (or tell Claude the result) once done.

You need: speakers or headphones, an Xbox controller (two for the fighting
checks), an MP4 with sound, and a WAV file over 128 MB.

## 1. Sound and video on the timeline (about 20 minutes)

- [ ] Play a long WAV near its start and near its end. Pause, seek, switch
  the Windows output device while it plays, then reopen the project. Note
  the Windows version, output device, sample rate and any gaps.
- [ ] Put an MP4 with a visible flash and a separate WAV with a click on
  the timeline and line them up. Check the start, a late seek and resume.
  With performance monitoring on, the status panel shows "A/V drift": note
  its value, range and how many frames were out of limits.
- [ ] **Import MP4 with audio**: cancel once part way, then let it finish and
  open the copy. Then cancel once after progress starts, reopen the original
  project and confirm it holds one video and the status line matches.
- [ ] Append the WAV over 128 MB with the built-in file picker and play it
  from the timeline.
- [ ] Split, trim and move a clip while listening, and drag the scrub bar:
  the sound should follow without clicks or gaps. (The buttons themselves,
  adding an MP4, Play and Stop, and the picture changing are checked
  automatically.)
- [ ] Try to delete an asset that a timeline clip uses (one, then several
  selected): it should be skipped and the timeline audio keeps playing.
- [ ] **Video scenes** (beside Import MP4): with a project saved in a
  folder, add or find a few scenes (the Qt editor's Find scenes, or a
  project that has them), open Video scenes, rename one, change its From,
  To and Timeline at, then Undo: one Undo puts all four back. Wait two
  seconds, end the app from Task Manager, reopen the project: it should ask
  about the unsaved scenes. Answer Yes once (the change is back; Save), and
  No another time (the project's scenes stay; the question does not come
  back on the next open).
- [ ] **Find scenes** in the Video scenes window: import an MP4 with clear
  cuts, pick it in the Video box, Find scenes. The cuts should match the
  video (within a quarter second) and other videos' scenes stay. Start it
  on a long video and press Cancel (nothing changes), then start again and
  close the window mid-read (it closes at once). After an edit, Find asks
  before clearing Undo.

## 2. Platformer play window (about 10 minutes)

Open **Play test level** (or play a project stage).

- [ ] Shield (K / LB) against a hazard, heal (L / RB), fall off and watch
  the respawn fade.
- [ ] Press heal at full health: the mana bar does not drop. Get hurt, heal.
- [ ] In a project stage with a locked door, pick up its key: the HUD shows
  "Key yes" and the coin count does not change.
- [ ] Fall off and respawn far away on a stage slightly wider than the
  window: the view cuts rather than pans. Ride a lift at the top of a tall
  stage and look for a strip above it.
- [ ] Fall from high up onto the lowest floor of a tall stage: your feet never
  dip below the window. Die and respawn a short way off: you never vanish
  past the edge of the window, even for a moment.
- [ ] In the stage editor give a platform a path straight up at speed 200 and
  stand on it: it carries you all the way up and down without shaking. Put
  ground across its path: you stop underneath, the lift goes on, you drop off.
- [ ] Give a project stage a lift over a pit and put the active start point on
  it. Ride away, jump off and die: after the fade the lift is under you again.
- [ ] In the Qt editor, build a new stage with a floor and a ceiling and run
  its play test: you start on the floor, not on top of the ceiling.
- [ ] In the Qt editor's Stage Studio press **+ Start point** twice and drag the
  second flag along a hilly stage: the outline follows the ground and turns red
  off the stage. Press **Begin here**, then play: you start at the green flag.
- [ ] In the Qt editor's Stage Studio press **+ Ground**, **+ Door** and
  **+ Breakable**. Drag the new ground away from the stage, then drag the small
  white square at its lower right corner to resize it: the dashed outline is
  green where it fits and red over other ground or a start point, and a red
  drop leaves it where it was with a message. Undo puts each step back.
- [ ] In the Qt editor's Stage Studio select a lift (a platform with a lift
  speed): a dashed box shows where it travels to, with a round grip in its
  middle. Drag the grip up, then play: the lift rides to the new end. Drag it
  through a wall: the box turns red and the lift keeps its path. Select a door:
  drag the gold circle above it onto a pickup; the pickup gets a gold frame and
  the door stays shut in play until that pickup is collected. Undo puts each
  step back.
- [ ] Press Esc: the window closes. Reopen it, tap Back on the controller
  (keeps playing), then hold Back for half a second (closes).

## 3. Survival Horror play window (about 10 minutes)

- [ ] Play to the exit with keyboard, then with the controller in both tank
  and modern controls (Tab / Y switches): get caught once, heal at the
  cellar door, escape. Movement and sliding along walls should feel normal.
- [ ] Stalker: stand beside the closed cellar door; it stays in its corner.
  Open the door and walk in: it comes for you. Step back out of its view: it
  walks to where it last saw you and waits.
- [ ] Walk and turn with the d-pad in both control styles. Hold Start: the
  level restarts once, not repeatedly.
- [ ] Esc closes the window; holding Back closes it too.

## 3a. FPS Engine play window (about 10 minutes)

Create a project with the engine set to "First-Person Shooter", then press
Play test level.
- [ ] Walk with WASD, look with the arrow keys and by holding the right mouse
  button; the cursor hides while looking and comes back when you let go. Run
  into walls at an angle: you slide along them and never pass through.
- [ ] Space jumps and you land again. Shift sprints.
- [ ] Get seen by a drone (it turns red): your shield drops first, then
  health. Break line of sight: it turns orange, goes to where it last saw you,
  then returns to its patrol. Tag it twice (Ctrl or left click): it goes grey.
- [ ] Empty the tagger, press R: it recharges after about a second.
- [ ] Be taken down: you return to the start after two seconds and keep the
  cores you collected. Collect all three cores, reach the green exit:
  "Level complete". F5 restarts.
- [ ] Controller: left stick moves, right stick looks, A jumps, right
  trigger tags, X recharges. Esc or holding Back closes the window.

## 4. Fighting preview (about 10 minutes, two controllers)

- [ ] Walk one fighter through the other: each turns once as they cross.
- [ ] Hold P1 into P2 and walk P2 away: P2 moves, P1 stays touching, no
  overlap.
- [ ] Land hits near the middle and near a wall: the fighter who is hit
  slides back briefly, stops at the wall and never passes through the other.
- [ ] Walk both fighters well away from where the round started, then land
  hits from each side: the one hit always slides away from the attacker, and
  the slide looks smooth (no stutter).
- [ ] Trio with automatic next fighter: knock out the first opponent. It
  slides away on the finishing blow like any other hit, and the status line
  then shows F2 at full health.
- [ ] Special move: stick or d-pad down, down-towards the other fighter,
  then towards them with A. It deals 180 (the status HP drops by 180; a jab
  is 100). Do it from both sides, and again after walking through the other
  fighter: "towards" follows the facing. The same motion away from the other
  fighter, or A pressed already on down-towards, is a jab. Mashing A after
  one motion gives one special, then jabs.

## 5. Stage editor and character builder (about 10 minutes)

- [ ] Undo and Redo with the keyboard, Ctrl+Z / Ctrl+Y (the buttons are
  checked automatically), including while a text box has focus (there they
  should edit the text instead). Ctrl+D duplicates.
- [ ] Drag a start point onto a locked door and press Play: a message
  explains the problem. Move it beside the door: the door still blocks until
  the key is picked up.
- [ ] In the main window's stage object fields, Apply a crate's x onto the
  start point, nudge ground into a wall, and Add a hazard over the start
  point: each is refused with a "Not changed: ..." message naming why, and
  Undo has no extra step. A normal Apply, nudge, snap and duplicate still work.
- [ ] **Stage view** button (beside Clear whole stage): drag ground, a lift's
  round end grip, a door's gold key grip onto a pickup, a start point, and
  the selected object's corner to resize. The drop shows green or red while
  held; a red drop leaves everything as it was with "Not changed: ..." at the
  bottom of the view. Each taken drop is one Ctrl+Z step in the main window,
  and the object list follows the selection both ways. No flicker while
  dragging; Esc cancels a drag; resize the view window and the stage refits.
- [ ] Save, reopen and export a stage whose image comes from a folder with
  non-English characters in its name, and assign a roster sprite from such a
  folder.
- [ ] Text and dialogue panel (bottom of the window): add a line with accents
  or Japanese text, use Start at playhead, change and remove a line, save,
  close and reopen: the lines and their text come back exactly. With an MP4 on
  the timeline, play through a line: it shows under the subtitles, and also
  on the picture itself, white text on a dark band near the bottom, wrapped to
  the picture's width. It goes when the line ends, and accents and Japanese
  draw correctly there too.
- [ ] Zoom in and out several times on a stage with a backdrop and a
  foreground layer: whatever is in the middle of the view stays in the middle
  (before, the stage slid towards the bottom right). Reset view puts it back.
- [ ] Character builder: set a height with many decimals, dress a full-body
  outfit, save, open it by name: nothing moved.

## 6. Only if you have one

- [ ] A Windows N edition without the Media Feature Pack: the app starts and
  video import says it is unavailable.
- [ ] Visual Studio: run `"MTBStudioX Pro.exe" --crash-self-test`, open the
  `.dmp` it leaves in `%LOCALAPPDATA%\MTBStudioX Pro\crashes` with the PDB
  from `MTBStudioX-Pro-<version>-symbols.zip`, and confirm the stack shows
  `mtb_crash_self_test`.
