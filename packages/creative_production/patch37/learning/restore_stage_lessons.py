"""Restore this checkout's reviewed V9E evidence into an explicit #273 inbox."""
import argparse
from contextlib import closing
from hashlib import sha256
import json
from pathlib import Path
import sqlite3


# Bind the import to the reviewed companion file. Trust the checkout itself.
SNAPSHOT_SHA256 = "0b41bfdc17fdf0acda016785258aa639434655bb6cad7e0510fd66f0cce77253"
SOURCE = "https://github.com/newuser52999/MTBStudioX-Pro/commit/"


def digest(value):
    return sha256(json.dumps(value, sort_keys=True).encode()).hexdigest()


def read_evidence():
    with Path(__file__).with_name("v9e.snapshot.jsonl").open("rb") as stream:
        data = stream.read(1048577)
    if len(data) > 1048576 or not data.endswith(b"\n") or sha256(data).hexdigest() != SNAPSHOT_SHA256:
        raise ValueError("Expected the reviewed V9E snapshot from this checkout")
    topics = {}
    records = []
    for line in data.decode("utf-8").splitlines():
        item = json.loads(line)
        uid = item.pop("record_id")
        commit = item["repository_commit"]
        outcome = item["outcome"]
        kind = {"passed": "repair", "failed": "build"}[outcome]
        source = (kind, item["source_uri"], item["evidence_based_lesson"], commit)
        key = item["experiment_id"]
        if (digest(item) != uid or digest(source) != key or source[1] != SOURCE + commit
                or item["algorithm_version"] != commit or item["candidate_revision"] != commit
                or item["schema_version"] != 1 or item["studio"] != "shared"
                or item["task_class"] != "build" or not item["algorithm_id"].startswith("v9e-")):
            raise ValueError("Inconsistent V9E provenance")
        topics.setdefault(item["algorithm_id"], set()).add(outcome)
        records.append(((key, *source), (uid, line)))
    if not records or len(records) != 2 * len(topics) or any(len(x) != 2 for x in topics.values()):
        raise ValueError("Expected exactly one failure and repair per topic")
    return records


def restore(home):
    records = read_evidence()
    home.mkdir(mode=0o700, parents=True, exist_ok=True)
    database = home / "inbox.sqlite"
    if database.is_symlink():
        raise ValueError("Select an inbox directly")
    # Keep the schema compatible with #273. Only restore previously reviewed
    # entries. Do not replace an existing review or export over another book.
    with closing(sqlite3.connect(database, timeout=10)) as db, db:
        db.execute("BEGIN IMMEDIATE")
        db.execute("CREATE TABLE IF NOT EXISTS inbox(id TEXT PRIMARY KEY,kind TEXT,uri TEXT,note TEXT,revision TEXT)")
        db.execute("CREATE TABLE IF NOT EXISTS reviewed(id TEXT PRIMARY KEY,line TEXT)")
        for source, review in records:
            db.execute("INSERT OR IGNORE INTO inbox VALUES(?,?,?,?,?)", source)
            if db.execute("SELECT * FROM inbox WHERE id=?", source[:1]).fetchone() != source:
                raise ValueError("Conflicting source, inbox unchanged")
            db.execute("INSERT OR IGNORE INTO reviewed VALUES(?,?)", review)
            if db.execute("SELECT * FROM reviewed WHERE id=?", review[:1]).fetchone() != review:
                raise ValueError("Conflicting review, inbox unchanged")
        return len(records), db.total_changes


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--home", required=True, type=Path, help="Trusted #273 inbox directory")
    count, changes = restore(parser.parse_args().home)
    print(f"{count} reviewed findings verified, {changes} new source or review rows")
