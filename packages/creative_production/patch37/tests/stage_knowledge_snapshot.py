"""Exercise the #273 export format without accessing the user's live ledger."""
from hashlib import sha256
import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory


def digest(value):
    return sha256(json.dumps(value, sort_keys=True).encode()).hexdigest()


def verify_inbox_ids(line):
    item = json.loads(line)
    record_id = item.pop("record_id")
    kind = "repair" if item["outcome"] == "passed" else "build"
    source = [kind, item["source_uri"], item["evidence_based_lesson"], item["repository_commit"]]
    if digest(item) != record_id or digest(source) != item["experiment_id"]:
        raise ValueError("Snapshot differs from its reviewed inbox entry")


def fixtures(data):
    lines = data.splitlines(keepends=True)
    for line in lines:
        verify_inbox_ids(line)
    failed = next(i for i, line in enumerate(lines) if json.loads(line)["outcome"] == "failed")
    row = json.loads(lines[failed])
    other = json.loads(lines[(failed + 1) % len(lines)])
    yield "valid", data
    yield "empty", b""
    yield "incomplete", data[:-1]
    yield "partial append", data + b"{"
    yield "invalid JSON", b"{broken}\n" + data
    yield "duplicate", data + lines[0]
    yield "orphan", b"".join(lines[1:])
    yield "oversize", b" " * 1048577
    revision = "0" * 40
    changes = {
        "outcome": "inconclusive", "studio": "game", "algorithm_id": "v9e-other",
        "evidence_based_lesson": " ", "limitations": "\t", "failure_reason": " ",
        "correctness_parity_verified": True, "task_class": "unknown",
        "source_uri": "https://example.org/commit/" + row["repository_commit"],
        "repository_commit": revision, "candidate_revision": revision,
        "algorithm_version": revision, "record_id": "broken", "source_license_spdx": " ",
        "experiment_id": other["experiment_id"], "stderr_truncated": True, "stdout_truncated": True,
    }
    for key, value in changes.items():
        modified = lines.copy()
        modified[failed] = json.dumps({**row, key: value}).encode() + b"\n"
        yield key, b"".join(modified)
    yield "valid", data


def main(executable, snapshot):
    rejected = 0
    with TemporaryDirectory() as directory:
        sample = Path(directory) / "learning" / "v9e.snapshot.jsonl"
        sample.parent.mkdir()
        for label, payload in fixtures(Path(snapshot).read_bytes()):
            sample.write_bytes(payload)
            args = [str(Path(executable).resolve())]
            if label != "valid":
                args.append("--reject")
                rejected += 1
            result = subprocess.run(args, cwd=directory, timeout=30)
            if result.returncode:
                raise RuntimeError(f"Snapshot test failed for {label} ({result.returncode})")
    print(f"Reloaded twice and rejected {rejected} invalid snapshots without retained UMA allocations")


if __name__ == "__main__":
    main(*sys.argv[1:])
