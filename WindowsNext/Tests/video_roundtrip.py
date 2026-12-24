"""Run with the built video_output_test path. Requires FFmpeg and ffprobe."""
from contextlib import chdir
import json, pathlib, subprocess, sys, tempfile, wave
driver = pathlib.Path(sys.argv[1]).resolve()
def run(mode, fps, data=None, frames=None):
    command = [driver, mode, str(fps)]
    if mode == 'mux':
        command.append(str(frames or fps))
    args = subprocess.check_output(command, text=True).splitlines()
    result = subprocess.run(["ffmpeg", *args], input=data, timeout=60, stderr=subprocess.PIPE)
    assert result.returncode == 0, result.stderr.decode(errors="replace")
    result = pathlib.Path("result.mp4")
    probe = json.loads(subprocess.check_output(['ffprobe','-v','error','-show_streams','-of','json',result]))
    video = probe['streams'][0]
    target = 60 if mode in ('youtube','slow','quarter') else fps
    duration = {'slow': 2, 'quarter': 4}.get(mode, 1)
    assert video['avg_frame_rate']==f'{target}/1', video
    expected = frames or duration*target
    assert int(video['nb_frames'])==expected, video
    if mode in ('mux','youtube','images','slow','quarter'):
        audio = probe['streams'][1]
        assert audio['codec_name']=='aac', audio
        if mode == 'mux':
            assert int(audio['start_pts']) == int(video['start_pts']) == 0
            assert audio['time_base'] == '1/48000', audio
            assert int(audio['duration_ts']) == expected*(48000//fps), audio
        else:
            assert abs(float(audio['duration'])-duration)<0.05, audio
    if mode in ('av1','hevc'):
        assert video['codec_name']==mode and video['pix_fmt']=='yuv420p10le'
        assert video['color_transfer']=='smpte2084' and video['color_primaries']=='bt2020'
    if mode=='youtube':
        content=result.read_bytes()
        assert video['codec_name']=='h264' and content.index(b'moov')<content.index(b'mdat')
    print(mode, video['codec_name'], video['avg_frame_rate'], video['nb_frames'], flush=True)
    result.replace("source.mp4" if mode=="live" else "original.mp4" if mode=="mux" else "checked.mp4")
# Windows cannot remove the current working directory. Leave it before cleanup.
with tempfile.TemporaryDirectory() as tmp, chdir(tmp):
    # Non-integral seconds exercise MP4 edit precision, short PCM needs
    # padding and long PCM must end on the final video frame boundary.
    for fps in (60,120):
        frames = fps+1
        run('live',fps,bytes(64*64*4*frames),frames=frames)
        for samples in (47000,51000):
            pathlib.Path("sound.pcm").write_bytes(bytes(samples*8))
            run('mux',fps,frames=frames)
    for fps in (60,240,120):
        run('live',fps,b''.join(bytes((n,50,180,255))*64*64 for n in range(fps)))
    pathlib.Path("sound.pcm").write_bytes(bytes(48000*8))
    run('mux',120)
    run('youtube',120)
    run('movie',60)
    run('movie',120)
    run('slow',120)
    run('quarter',120)
    subprocess.run(['ffmpeg','-v','error','-i','original.mp4','-frames:v','60','shot%04d.png'],check=True)
    # Exercise both a padded soundtrack and one ending at the last frame.
    for samples in (12000, 48000):
        with wave.open('silence.wav','wb') as f:
            f.setparams((2,2,48000,samples,'NONE',''))
            f.writeframes(bytes(samples*4))
        run('images',60)
    run('hevc',60)
    run('av1',60)
