# MTBStudioX Pro video companion

## Character cinema

Follow [Character cinema](CINEMA.md) to build the character runtime bridge and launch `Cinema.cmd`. This separate workflow creates an animated GLB and a silent, multi-shot MP4 from the same explorer. It needs the source packages listed in that guide.

## Wan text-to-video

Extract the entire folder on Windows. Install 64-bit Python 3.11 with Tk and the py launcher, an NVIDIA driver compatible with CUDA 12.8, and FFmpeg with ffprobe and libx264 on PATH. Run Setup.cmd once, then Generate.cmd. Setup uses a separate environment in LocalAppData. This preset requires native BF16 CUDA support, ample system memory and space for multi-GB weights. No cloud generation or paid retries.

Describe a scene, choose 49 or 81 frames and a seed, click Generate and preview, and choose an output folder. Approve the initial model download only if you want it. Progress appears in the console. At 15 fps the silent clips last about 3.27 or 5.4 seconds. The tool verifies the H.264 stream and opens preview.mp4 in the system player. Each run creates its own folder. Delete that folder to discard the result. Keep generation.json private if your prompt is sensitive. This companion does not modify an editor project or automatically add a timeline clip.

## Camera control

Export camera path writes a separate text file with 49 or 81 poses. Use the file as control_camera_txt with matching video_length in the [VideoX-Fun camera example](https://github.com/aigc-apps/VideoX-Fun/blob/main/examples/wan2.1_fun/predict_v2v_control_camera.py). That optional renderer requires its own environment and weights. The standard generator responds to text only. Camera paths can also be created without installing ML dependencies by running Python 3.11 on generate.py and selecting Export camera path.

## Licensing and verification

- [Wan 2.1 T2V 1.3B](https://huggingface.co/Wan-AI/Wan2.1-T2V-1.3B-Diffusers) lists Apache 2.0. The tool pins its revision and requests safetensors.
- [Wan Fun Camera](https://huggingface.co/alibaba-pai/Wan2.1-Fun-V1.1-1.3B-Control-Camera) and [VideoX-Fun](https://github.com/aigc-apps/VideoX-Fun/blob/main/LICENSE) list Apache 2.0.
- These are separate works. No code or weights from the research-only 3D-Aware Video Generation project are included. No models, FFmpeg binaries or third-party packages are redistributed here. Review the respective notices, dependencies, codecs and rights to content before distribution. Apache 2.0 permits commercial use subject to its conditions.

Run python -B test_generate.py with Pillow and FFmpeg. Tests use synthetic frames and check encoding, input limits and pose geometry. Real model inference and external camera rendering need separate GPU verification.

## In the Windows editor

Save a project. In Timeline preview, click Import MP4 and select preview.mp4 from the generated folder. Press Play and save the project again. The editor stores a separate video copy and appends a picture-only clip. To use it again, select the imported Animation asset and click Add selected asset to timeline. The file size limit is 128 MiB.
