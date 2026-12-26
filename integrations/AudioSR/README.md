# AudioSR for MTBStudioX Pro

Optional Windows companion for enhancing short WAV sounds. The editor and its normal playback do not require Python. This tool runs locally and does not upload recordings. First use downloads the selected model from Hugging Face. Setup downloads Python packages, including PyTorch. Allow several GB of disk space.

1. Install 64-bit Python 3.10 with Tk and the py launcher. Use the FFmpeg and ffprobe shipped in the MTBStudioX `media` folder by adding that folder to PATH for the setup session; do not fetch a separate general-purpose FFmpeg build. Windows Terminal command if needed: `winget install Python.Python.3.10`.
2. Extract the entire folder. Run Setup.cmd once. It creates a separate environment under %LOCALAPPDATA%\MTBStudioX\AudioSR-007. Check for the Ready message.
3. Open Enhance.cmd and choose a mono or stereo PCM WAV. Choose Yes for speech or No for music and effects. Start with a clip of about five seconds. AudioSR warns of quality loss above 10.24 seconds. This launcher limits input to 30 seconds, 8–192 kHz and 128 MiB. CPU processing can be slow. Inference times out after 30 minutes.
4. Use **Play original**, **Play enhanced** and **Stop** to compare. Click **Show enhanced WAV in folder** to find the new .AudioSR-basic-48k.wav or .AudioSR-speech-48k.wav next to your original. Stereo is downmixed before enhancement. Output is 48 kHz mono PCM16. AI can change the sound. Keep the original for comparison.
5. Save the MTBStudioX project, select the sound event, then use **Import WAV sound** to choose the enhanced copy. To revert, import the original for that event. Existing output files are never replaced.

For automation, invoke the environment's python.exe with `-I enhance.py "input.wav" --model basic --device auto`. The console reports the original SHA256, requested device, seed and model. No cloud fallback. Run `python -B test_enhance.py` with FFmpeg for adapter tests using a simulated provider. Test real inference separately on the target machine.

[AudioSR](https://github.com/haoheliu/versatile_audio_super_resolution) by Haohe Liu and contributors uses the MIT license for its code. Review the separate [basic](https://huggingface.co/haoheliu/audiosr_basic) and [speech](https://huggingface.co/haoheliu/audiosr_speech) model terms before use or distribution. No third-party code or checkpoints are bundled here.
