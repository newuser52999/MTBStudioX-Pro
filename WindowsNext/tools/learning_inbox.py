"""Offline by default. Keep this database outside the checkout.
Python 3.10+. Run commands from WindowsNext/tools. Examples:

python learning_inbox.py sync --allow-github [--watch]
python learning_inbox.py add chatgpt local:discussion-1 lesson.txt
python learning_inbox.py find registration
python learning_inbox.py review FULL_ID build provider-contract review.txt --failed --evidence local:test-1 --license LicenseRef-Project
python learning_inbox.py export

sync reads one recent page per endpoint via authenticated GitHub CLI. Use --watch
to repeat every 15 minutes until interrupted. No raw chats, credentials, logs or source files requested.
add accepts selected UTF-8 excerpts only. Include model/version, hardware,
formula, licence and limitations as relevant. Treat notes as untrusted data.
review is an explicit local operator attestation. Supply a reason in review.txt.
export creates a dedicated snapshot for ExperimentKnowledgeIndex.rebuild_from_ledger.
Never use the live experiment ledger as the snapshot. Local files are plaintext.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import sqlite3
import subprocess
import tempfile
import time

REPO = 'newuser52999/MTBStudioX-Pro'
ROOT = 'https://github.com/' + REPO
SOURCES = ['chatgpt', 'qwen', 'deepseek', 'gemma', 'benchmark', 'build',
           'repair', 'preference', 'algorithm', 'txt']
SECRET = re.compile(r'github_pat_|gh[pousr]_|sk-[\w-]{16,}|BEGIN .*PRIVATE KEY|'
                    r'bearer\s+|(?:password|token|api[_-]?key)\s*[:=]|://[^/\s]+@', re.I)


def clean(value):
    if not isinstance(value, str) or not value.strip() or '\0' in value:
        raise ValueError('Expected nonempty text')
    if len(value.encode()) > 65536 or SECRET.search(value):
        raise ValueError('Oversize or potential credential; redact before import')
    return value


def excerpt(path):
    with path.open('rb') as stream:
        return clean(stream.read(65537).decode('utf-8-sig'))


def digest(data):
    return hashlib.sha256(json.dumps(data, sort_keys=True).encode()).hexdigest()


def put(db, kind, uri, note, revision=''):
    row = (kind, clean(uri), clean(note), revision)
    key = digest(row)
    db.execute('INSERT OR IGNORE INTO inbox VALUES(?,?,?,?,?)', (key, *row))
    return key


def api(route):
    raw = subprocess.check_output(['gh', 'api', '--hostname', 'github.com',
                                   'repos/' + REPO + '/' + route], timeout=45)
    return json.loads(raw)


def sync(db, fetch=api):
    for route, kind in [('commits?sha=claude-physics-development&per_page=100', 'commit'),
                        ('pulls?state=all&sort=updated&per_page=100', 'pull'),
                        ('actions/runs?per_page=100', 'run')]:
        rows = fetch(route)
        if kind == 'run':
            rows = rows['workflow_runs']
        for row in rows:
            if kind == 'commit':
                sha = row['sha']
                ref, note = 'commit/' + sha, row['commit']['message'].partition('\n')[0] or '(empty subject)'
            elif kind == 'pull':
                sha = row['head']['sha']
                ref = 'pull/' + str(int(row['number']))
                note = row['state'] + ' ' + row['title']
            else:
                sha = row['head_sha']
                ref = 'actions/runs/' + str(int(row['id']))
                note = row['name'] + ' ' + (row['conclusion'] or row['status'])
            if not re.fullmatch('[0-9a-f]{40}', sha):
                raise ValueError('Invalid commit')
            put(db, kind, ROOT + '/' + ref, note, sha)


def review(db, args):
    row = db.execute('SELECT uri,revision FROM inbox WHERE id=?', (args.id,)).fetchone()
    if not row:
        raise ValueError('Unknown source ID')
    uri, sha = row
    lesson = excerpt(args.file)
    if args.passed is not None and not (args.parity and 0 < args.passed <= 4294967295):
        raise ValueError('Success requires passing test count and verified parity')
    if args.failed and args.parity:
        raise ValueError('Cannot attest parity for failure')
    record = dict(schema_version=1, experiment_id=args.id, studio='shared',
                  task_class=clean(args.task), algorithm_id=clean(args.algorithm),
                  algorithm_version=sha or args.id, baseline_revision='',
                  candidate_revision=sha, source_uri=uri, source_license_spdx=clean(args.license),
                  repository_commit=sha, outcome='failed' if args.failed else 'passed',
                  tests_passed=args.passed or 0, tests_failed=0, benchmark_samples=0,
                  baseline_median_ns=0, candidate_median_ns=0,
                  correctness_parity_verified=args.parity, stdout_truncated=False,
                  stderr_truncated=False, stdout_sha256='', stderr_sha256='',
                  failure_reason=lesson if args.failed else '', evidence_based_lesson=lesson,
                  limitations='Operator reviewed. Evidence: ' + clean(args.evidence))
    record['record_id'] = digest(record)
    line = json.dumps(record, ensure_ascii=False)
    if len(line.encode()) >= 1048576:
        raise ValueError('Oversize ledger record')
    db.execute('INSERT OR IGNORE INTO reviewed VALUES(?,?)', (record['record_id'], line))


def export(db, home):
    dst = home / 'reviewed.snapshot.jsonl'
    temp = tempfile.NamedTemporaryFile(dir=home, delete=False)
    try:
        with temp:
            for line, in db.execute('SELECT line FROM reviewed ORDER BY rowid'):
                temp.write(line.encode() + b'\n')
                if temp.tell() > 256 * 1024 * 1024:
                    raise ValueError('Snapshot exceeds reader limit')
            temp.flush()
            os.fsync(temp.fileno())
        os.replace(temp.name, dst)
    finally:
        Path(temp.name).unlink(missing_ok=True)
    print(dst)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--home', type=Path, default=Path.home() / '.mtb-learning')
    commands = p.add_subparsers(dest='command', required=True)
    github = commands.add_parser('sync')
    github.add_argument('--watch', action='store_true')
    github.add_argument('--allow-github', action='store_true', required=True)
    add = commands.add_parser('add')
    add.add_argument('kind', choices=SOURCES)
    add.add_argument('uri')
    add.add_argument('file', type=Path)
    commands.add_parser('find').add_argument('query')
    commands.add_parser('export')
    r = commands.add_parser('review')
    for key in ('id', 'task', 'algorithm'):
        r.add_argument(key)
    r.add_argument('file', type=Path)
    result = r.add_mutually_exclusive_group(required=True)
    result.add_argument('--failed', action='store_true')
    result.add_argument('--passed', type=int)
    r.add_argument('--parity', action='store_true')
    r.add_argument('--license', required=True)
    r.add_argument('--evidence', required=True)
    a = p.parse_args()
    a.home.mkdir(mode=0o700, parents=True, exist_ok=True)
    with sqlite3.connect(a.home / 'inbox.sqlite') as db:
        db.execute('CREATE TABLE IF NOT EXISTS inbox(id TEXT PRIMARY KEY,kind TEXT,uri TEXT,note TEXT,revision TEXT)')
        db.execute('CREATE TABLE IF NOT EXISTS reviewed(id TEXT PRIMARY KEY,line TEXT)')
        if a.command == 'add':
            print(put(db, a.kind, a.uri, excerpt(a.file)))
        elif a.command == 'sync':
            while True:
                before = db.total_changes
                sync(db)
                db.commit()
                print(db.total_changes - before, 'new observations', flush=True)
                if not a.watch:
                    break
                time.sleep(900)
        elif a.command == 'find':
            for row in db.execute("""SELECT * FROM inbox WHERE instr(lower(kind || ' ' || uri || ' ' ||
                    note || ' ' || revision), lower(?)) ORDER BY rowid DESC LIMIT 100""", (a.query,)):
                print(json.dumps(row))
        elif a.command == 'review':
            review(db, a)
        else:
            db.execute('BEGIN IMMEDIATE')
            export(db, a.home)


if __name__ == '__main__':
    main()
