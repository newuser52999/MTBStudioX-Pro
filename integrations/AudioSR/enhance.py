"""Optional offline AudioSR processing for MTBStudioX Pro sound events."""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import wave


def inspect_wav(path, output=False):
    if path.suffix.lower() != ".wav" or not 0 < path.stat().st_size <= 128 * 1024**2:
        raise ValueError("Select a WAV file up to 128 MiB.")
    with wave.open(str(path), "rb") as audio:
        rate, channels = audio.getframerate(), audio.getnchannels()
        width, frames = audio.getsampwidth(), audio.getnframes()
        if channels not in (1, 2) or not 8000 <= rate <= 192000 or not frames:
            raise ValueError("Use a nonempty mono or stereo PCM WAV.")
        if output and (rate, channels, width) != (48000, 1, 2):
            raise ValueError("Expected a 48 kHz mono PCM16 result.")
        audio.setpos(frames - 1)
        if len(audio.readframes(1)) != channels * width:
            raise ValueError("Truncated WAV.")
        return frames / rate


def render(source, model, device, run=subprocess.run):
    source = Path(source).resolve(strict=True)
    if model not in ("basic", "speech") or device not in ("auto", "cpu", "cuda"):
        raise ValueError("Unknown model or device.")
    duration = inspect_wav(source)
    if duration > 30:
        raise ValueError("Split this sound into clips of 30 seconds or less.")
    target = source.with_name(f"{source.stem}.AudioSR-{model}-48k.wav")
    if target.exists():
        raise FileExistsError(f"Keep or rename the previous result first: {target}")
    with tempfile.TemporaryDirectory() as folder:
        root = Path(folder).resolve()
        # AudioSR also makes a temporary WAV using the input basename.
        local = root / "clip.wav"
        # AudioSR reads channel zero only. Mix both channels before inference.
        digest = hashlib.sha256(source.read_bytes()).hexdigest()
        subprocess.run(["ffmpeg", "-nostdin", "-v", "error", "-i", str(source),
                        "-ac", "1", "-c:a", "pcm_s16le", str(local)],
                       timeout=60, check=True)
        out = root / "result"
        env = dict(os.environ, TMP=folder, TEMP=folder, TMPDIR=folder)
        run([sys.executable, "-I", "-m", "audiosr", "-i", str(local),
             "-s", str(out), "--model_name", model, "-d", device, "--seed", "42"],
            cwd=root, env=env, timeout=1800, check=True)
        files = list(out.rglob("*.wav"))
        if len(files) != 1 or abs(inspect_wav(files[0], True) - duration) > 0.1:
            raise ValueError("Missing, ambiguous or wrong-length AudioSR result.")
        with files[0].open("rb") as src, target.open("xb") as dst:
            try:
                shutil.copyfileobj(src, dst)
                dst.flush()
            except BaseException:
                dst.close()
                target.unlink(missing_ok=True)
                raise
        print("AudioSR 0.0.7", model, device, "seed 42, source SHA256",
              digest)
    return target


def preview(original, enhanced):
    import winsound
    from tkinter import Tk, messagebox, ttk

    window = Tk()
    window.title("MTBStudioX Pro | AudioSR")
    panel = ttk.Frame(window, padding=18)
    panel.pack(fill="both", expand=True)
    ttk.Label(panel, text="Compare sound", font=("Segoe UI", 14)).pack(anchor="w")
    ttk.Label(panel, text=enhanced.name, wraplength=450).pack(anchor="w", pady=8)
    buttons = ttk.Frame(panel)
    buttons.pack(anchor="w")

    def play(path):
        try:
            flags = winsound.SND_FILENAME | winsound.SND_ASYNC | winsound.SND_NODEFAULT
            winsound.PlaySound(str(path), flags)
        except (RuntimeError, OSError) as exc:
            messagebox.showerror("Playback failed", str(exc), parent=window)

    def stop():
        winsound.PlaySound(None, 0)

    def reveal():
        subprocess.Popen(["explorer.exe", "/select,", str(enhanced)])

    ttk.Button(buttons, text="Play original", command=lambda: play(original)).pack(side="left")
    ttk.Button(buttons, text="Play enhanced", command=lambda: play(enhanced)).pack(side="left", padx=6)
    ttk.Button(buttons, text="Stop", command=stop).pack(side="left")
    ttk.Separator(panel).pack(fill="x", pady=14)
    ttk.Label(panel, wraplength=450, text="Save your project, select a sound event, then choose "
              "Import WAV sound and select the enhanced file.").pack(anchor="w")
    ttk.Button(panel, text="Show enhanced WAV in folder", command=reveal).pack(anchor="w", pady=8)
    try:
        window.mainloop()
    finally:
        stop()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("wav", nargs="?")
    parser.add_argument("--model", choices=["speech", "basic"], default="basic")
    parser.add_argument("--device", choices=["auto", "cpu", "cuda"], default="auto")
    args = parser.parse_args()
    for tool in ("ffmpeg", "ffprobe"):
        if not shutil.which(tool):
            raise RuntimeError(f"Install FFmpeg including {tool} and reopen the launcher.")
    interactive = not args.wav
    if interactive:
        from tkinter import Tk, filedialog, messagebox
        window = Tk()
        window.withdraw()
        args.wav = filedialog.askopenfilename(title="Enhance a sound", filetypes=[("PCM WAV", "*.wav")])
        if not args.wav:
            return
        speech = messagebox.askyesnocancel("AudioSR", "Is this dialogue? Choose No for music or effects.\n"
            "Creates a separate mono WAV. First use downloads model weights from Hugging Face.")
        if speech is None:
            return
        args.model = "speech" if speech else "basic"
        window.destroy()
    target = render(args.wav, args.model, args.device)
    print("Save the project, select an audio event and choose Import WAV sound:", target)
    if interactive and sys.platform == "win32":
        preview(Path(args.wav).resolve(), target)


if __name__ == "__main__":
    try:
        main()
    except (OSError, EOFError, wave.Error, RuntimeError, ValueError, subprocess.SubprocessError) as exc:
        sys.exit(f"AudioSR failed: {exc}")
