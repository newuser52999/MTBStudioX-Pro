"""Drive the unmodified build 171 core with a sample clock paced by wall time."""
import csv
import json
from pathlib import Path
import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'WindowsRelease'))
import verify_sync

verify_sync.SECONDS = 45 * 60
verify_sync.FIXTURE = Path('original/WindowsNext/Tests/fixtures/timeline_sound.mp4').resolve()
work = Path('paced-evidence').absolute()
work.mkdir()
result = verify_sync.verify(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve(),
                            work, timeout=3000)
with (work / 'progress.csv').open(newline='') as log:
    checkpoints = list(csv.DictReader(log))
end = {k: int(v) for k, v in checkpoints[-1].items()}
if (end['bad_markers'] or end['seconds'] != verify_sync.SECONDS
        or abs(end['elapsed_ms'] - verify_sync.SECONDS*1000) > 3000
        or result['verified_frames'] != 10*verify_sync.SECONDS
        or result['seek_resume_checks'] != 30):
    raise RuntimeError(f'Incomplete paced test: {end}')
result.update(end, mode='wall-clock paced, offline mixer and indexed decoded video',
              system='Windows x64', source='13f1d1c3b4dfe06d72e3f5c8ea3dae3a9ec64478')
text = json.dumps(result, indent=2)
(work / 'result.json').write_text(text+'\n', encoding='utf8')
print(text)
