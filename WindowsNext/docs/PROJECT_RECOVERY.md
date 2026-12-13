# Recovering a Windows project

1. Keep the project folder and its asset folders together. If possible, copy the whole folder before recovery.
2. Choose **Load project**. Select the original file, or type its original name including .mtbx if it is missing. You can also select a specific backup or autosave.
3. If a newer copy is offered, choose Yes to inspect it or No for the saved project. If loading fails, accept the recovery prompt to try available copies in descending modification time. Timestamps can change when files are copied. Check the filename reported in the status line.
4. Check the project, timeline, stage and audio. Automatic writes pause after recovery. Choose **Save project** and use a new name in the same folder to keep the original intact.
5. **Recover autosave** on an open project tries the current autosave, its two backups and interrupted autosaves in modification order, newest first. It never silently loads a manual save.

## Files beside the project

- The saved project has up to three manual backups (.bak1 through .bak3). Timer checkpoints use .autosave.mtbx with up to two backups. After an initial safety copy, identical saves preserve existing readable history.
- A complete .tmp left by an interruption can be selected directly. When another save needs the temporary path, a distinct readable snapshot is copied to .tmp.interrupted.N.mtbx first. The recovery dialog includes numbered copies 1 through 20, even with gaps. Opening one directly identifies the original project and pauses autosaving. Save to a new name after checking it.
- If a primary fails format validation during a save with backups, its bytes are copied to .damaged.N outside the normal rotation. These copies are for inspection and may not open. Each numbered series has 20 slots. If full, archive copies before retrying.
- A .saving marker protects the save transaction. If a save fails, close other editor instances and check disk space and permissions. Use a new filename if a marker remains. Keep the backup journal and staging files together for automatic recovery.

Backups contain project data and asset references. They cannot recreate deleted source media. Restore missing or changed imported assets from a separate folder backup. The loader checks file structure and assets, but cannot detect every change that remains syntactically valid. Unsaved edits since the last successful checkpoint may be lost.

## Recording checks

A timeline WAV must cover every clip that uses it. For example, a 250 ms
clip trimmed from 750 ms into a recording needs at least 1,000 ms of
audio. A file can have the right name but be too short. For legacy
projects without a checksum, matching length alone cannot prove that it
is the correct recording. Listen before saving the recovered copy.

If a WAV disappears during playback, restore it to its original location,
then seek or pause and resume. For a project that cannot open, restore the
original assets before trying to load it again. Earlier checkpoints that
need a shorter range of a recording may still open.

When saving to another folder, use an empty destination or keep identical
recordings in place. If a different WAV already occupies the destination
filename, Save As refuses to overwrite it. This protection applies to WAV
assets. Other asset types keep their existing copy behavior.

## If recording import stops unexpectedly

The editor saves your original project first. For **Import MP4 with audio**,
that save includes the picture. Cancelling or losing space during the audio
step leaves the video in place. Open the original before retrying so you
can avoid adding the same video twice.

1. Close any other editor or standalone importer still working on the project.
2. In the project folder, look for a new **Name - Audio number.mtbx**.
   If present, open that copy and check the sound.
3. If the new copy is missing, use **Load project** to select the matching
   **Name - Audio number.mtbx.tmp.interrupted.1.mtbx**. Keep the
   **.mtb-import-number** folder and **MTB-Recording-number.wav** where
   they are. The number connects the snapshot to its recording.
4. If prompted to try interrupted saves and backups, choose **Yes**.
   The editor checks the staged WAV against the project fingerprint and
   required audio range. It will not replace an existing WAV or take a
   recording from an active publication. If another asset prevents loading,
   restore the missing asset and try again.
5. Check the timeline, then save under a new name. Autosave pauses while
   reviewing a recovered copy.

If neither project copy exists, processing may have stopped before a
complete project was written. Retry from the original. A partial staging
folder alone is not a playable project. The editor does not automatically
delete abandoned folders from earlier sessions.

### Free space

The importer keeps 64 MiB available for the project and checks the disk
again as the WAV grows. External WAVs need space for the whole file.
For MP4, the worker uses the negotiated sample rate, mono or stereo channels,
and 16-bit samples. It budgets through the end of the selected source range,
including trimmed lead-in, timestamp gaps, the WAV header and any decoder
padding. This is an upper bound if audio ends earlier than video.

One hour of 48 kHz stereo needs about 659 MiB of PCM, or 724 MiB free
including the project allowance, rounded up. The MP4 can be much smaller.
If space is low, free space on the drive containing the project and retry.
