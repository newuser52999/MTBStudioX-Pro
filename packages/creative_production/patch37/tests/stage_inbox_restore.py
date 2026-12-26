"""Clean process, concurrent retry and transaction rollback for the V9E inbox."""
import json
from contextlib import closing
from pathlib import Path
import shutil
import sqlite3
import subprocess
import sys
from tempfile import TemporaryDirectory


def main():
    learning = Path(__file__).resolve().parents[1] / "learning"
    with TemporaryDirectory() as tmp:
        root = Path(tmp)
        script = root / "restore_stage_lessons.py"
        snapshot = root / "v9e.snapshot.jsonl"
        shutil.copyfile(learning / script.name, script)
        data = (learning / snapshot.name).read_bytes()
        target = root / "inbox"
        command = [sys.executable, "-B", str(script), "--home", str(target)]
        snapshot.write_bytes(data.replace(b"V9E", b"V8E", 1))
        if not subprocess.run(command, capture_output=True).returncode or target.exists():
            raise RuntimeError("Unreviewed snapshot accepted")
        snapshot.write_bytes(data)
        workers = [subprocess.Popen(command, stdout=subprocess.PIPE) for _ in range(4)]
        for worker in workers:
            worker.communicate(timeout=30)
            if worker.returncode:
                raise RuntimeError("Concurrent recovery failed")
        lines = data.decode("utf-8").splitlines()
        with closing(sqlite3.connect(target / "inbox.sqlite")) as db, db:
            reviews = db.execute("SELECT line FROM reviewed ORDER BY rowid").fetchall()
            if [x[0] for x in reviews] != lines or db.execute("SELECT count(*) FROM inbox").fetchone()[0] != len(lines):
                raise RuntimeError("Recovery changed or duplicated evidence")
            db.execute("INSERT INTO inbox VALUES('unrelated','txt','local','keep','')")
            db.execute("DELETE FROM inbox WHERE id=?", (json.loads(lines[0])["experiment_id"],))
            db.execute("UPDATE reviewed SET line='keep' WHERE id=?", (json.loads(lines[-1])["record_id"],))
        if not subprocess.run(command, capture_output=True).returncode:
            raise RuntimeError("Conflicting review accepted")
        with closing(sqlite3.connect(target / "inbox.sqlite")) as db, db:
            if (db.execute("SELECT COUNT(*) FROM inbox").fetchone()[0] != len(lines)
                    or db.execute("SELECT note FROM inbox WHERE id='unrelated'").fetchone() != ("keep",)
                    or db.execute("SELECT COUNT(*) FROM reviewed WHERE line='keep'").fetchone() != (1,)
                    or db.execute("PRAGMA integrity_check").fetchone() != ("ok",)):
                raise RuntimeError("Conflict did not roll back")


if __name__ == "__main__":
    main()
