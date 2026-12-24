"""Run with python check_learning_inbox.py. Local fixtures only."""
import json
from pathlib import Path
import sqlite3
import subprocess
import sys
import tempfile
import learning_inbox as inbox


def check(home):
    def run(*args, ok=True):
        result = subprocess.run([sys.executable, inbox.__file__, '--home', home, *args],
                                capture_output=True, text=True, timeout=10)
        assert (result.returncode == 0) == ok, result.stderr
        return result.stdout.strip()

    run('sync', ok=False)
    run('export')
    snapshot = home / 'reviewed.snapshot.jsonl'
    # Reduced GitHub response fields for PR 271 and its failing base run.
    payload = [[{'commit': {'message': 'Register intelligence provider contract test'},
       'sha': 'e3bb439980c9f34f1a526b991fa8320878265b59'}],
     [{'head': {'sha': 'e3bb439980c9f34f1a526b991fa8320878265b59'},
       'number': 271,
       'state': 'open',
       'title': '[Draft] Register intelligence provider contract test'}],
     {'workflow_runs': [{'conclusion': 'failure',
                         'head_sha': '598d56c637931576fbe11264f882c3c0ca4d7aea',
                         'id': 51465834703,
                         'name': 'WindowsNext fast build',
                         'status': 'completed'}]}]
    with sqlite3.connect(home / 'inbox.sqlite') as db:
        for _ in range(2):
            rows = iter(payload)
            inbox.sync(db, lambda route: next(rows))
        assert db.total_changes == 3
    item = json.loads(run('find', '51465834703'))
    assert item[1] == 'run' and item[3].endswith('failure')
    note = home / 'note.txt'
    note.write_text('token=example')
    run('add', 'chatgpt', 'local:test', note, ok=False)
    note.write_text('Selected research excerpt', encoding='utf8')
    for source in inbox.SOURCES:
        run('add', source, 'local:test', note)
    assert len(run('find', 'research excerpt').splitlines()) == len(inbox.SOURCES)
    run('export')
    assert not snapshot.read_bytes()
    note.write_text('Register intelligence_provider_contract in the CMake test list before compilation.')
    args = ('review', item[0], 'build', 'provider-contract', note, '--license',
            'LicenseRef-Project', '--evidence', item[2])
    run(*args, '--passed', '1', ok=False)
    run(*args, '--failed')
    run(*args, '--failed')
    run('export')
    record = json.loads(snapshot.read_bytes())
    assert record['outcome'] == 'failed' and record['source_uri'] == item[2]
    assert record['repository_commit'] == item[4] and record['failure_reason'] == note.read_text()
    print('PASS: replay, restart, selected sources, secret check, review and export')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as tmp:
        check(Path(tmp))
