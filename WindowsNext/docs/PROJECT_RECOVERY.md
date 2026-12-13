# Recovering a Windows project

1. Keep the project folder and its asset folders together. If possible, copy the whole folder before recovery.
2. Choose **Load project**. Select the original file, or type its original name including .mtbx if it is missing. You can also select a specific backup or autosave.
3. If a newer copy is offered, choose Yes to inspect it or No for the saved project. If loading fails, accept the recovery prompt to try available copies in descending modification time. Timestamps can change when files are copied. Check the filename reported in the status line.
4. Check the project, timeline, stage and audio. Automatic writes pause after recovery. Choose **Save project** and use a new name in the same folder to keep the original intact.
5. **Recover autosave** on an open project checks the current autosave and then its two prior copies. It never silently loads a manual save.

## Files beside the project

- The saved project has up to three manual backups (.bak1 through .bak3). Timer checkpoints use .autosave.mtbx with up to two backups. After an initial safety copy, identical saves preserve existing readable history.
- A complete .tmp left by an interruption can be selected directly. When another save needs the temporary path, a distinct readable snapshot is copied to .tmp.interrupted.N.mtbx first. Open that file directly as an independent project.
- If a primary fails format validation during a save with backups, its bytes are copied to .damaged.N outside the normal rotation. These copies are for inspection and may not open. Each numbered series has 20 slots. If full, archive copies before retrying.
- A .saving marker protects the save transaction. If a save fails, close other editor instances and check disk space and permissions. Use a new filename if a marker remains. Keep the backup journal and staging files together for automatic recovery.

Backups contain project data and asset references. They cannot recreate deleted source media. Restore missing or changed imported assets from a separate folder backup. The loader checks file structure and assets, but cannot detect every change that remains syntactically valid. Unsaved edits since the last successful checkpoint may be lost.
