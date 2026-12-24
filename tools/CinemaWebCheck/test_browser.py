"""Exercise the local-only diagnostic with real WebGL 2 draws and readbacks."""
import argparse
import functools
import http.server
import json
import subprocess
import threading
from pathlib import Path

from playwright.sync_api import sync_playwright


def verify_movie(path, row):
    assert path.stat().st_size == row["bytes"] > 0
    assert row["decoded"] == row["target"]
    assert row["preference"] in ("hardware", "software")
    probe = subprocess.check_output([
        "ffprobe", "-v", "error", "-show_streams", "-show_packets",
        "-show_entries", "stream=width,height,codec_name,duration:packet=pts_time", "-of", "json", str(path)
    ])
    metadata = json.loads(probe)
    stream, = metadata["streams"]
    # Packet order can differ from display order when the encoder uses B-frames.
    timestamps = sorted(float(packet["pts_time"]) for packet in metadata["packets"])
    assert len(timestamps) == row["target"]
    for index, timestamp in enumerate(timestamps):
        assert abs(timestamp - index / 24) <= .001, (path, index, timestamp)
    assert (stream["width"], stream["height"]) == (row["w"], row["h"])
    assert stream["codec_name"] == {"avc": "h264", "vp9": "vp9", "hevc": "hevc", "av1": "av1"}[row["codec"]]
    assert abs(float(stream["duration"]) - row["target"] / 24) < .001
    frames = subprocess.check_output([
        "ffmpeg", "-nostdin", "-v", "error", "-xerror", "-threads", "4", "-i", str(path),
        "-fps_mode", "passthrough", "-f", "framemd5", "-"
    ], text=True)
    hashes = [line.split(",")[-1].strip() for line in frames.splitlines() if line.startswith("0,")]
    assert len(set(hashes)) == len(hashes) == row["target"]


def run(url, executable, full, mp4):
    with sync_playwright() as engine:
        browser = engine.chromium.launch(executable_path=executable, headless=True, args=["--enable-unsafe-swiftshader"])
        page = browser.new_page()
        errors, requests = [], []
        page.on("pageerror", lambda error: errors.append(str(error)))
        page.on("request", lambda request: requests.append((request.method, request.url)))
        page.goto(url)
        assert page.locator("#sharing").is_hidden()
        assert page.evaluate("""async () => {
            const {classify} = await import('./render.js');
            return ['NVIDIA GeForce', 'ANGLE (Intel SwiftShader)', 'llvmpipe', 'WebKit WebGL']
                .map(classify);
        }""") == ["Hardware reported", "Software", "Software", "Unconfirmed"]
        if not full:
            page.locator("#quick").check()
        button = "#mp4" if mp4 else "#run"
        page.locator(button).click()
        page.locator("#run:enabled").wait_for(timeout=3600000 if full else 240000)
        with page.expect_download() as response:
            page.locator("#download").click()
        report = json.loads(response.value.path().read_text(encoding="utf-8"))
        print(json.dumps(report, indent=2))
        assert report["kind"] == ("webgl2-mp4" if mp4 else "webgl2")
        assert report["phase"] == "finished"
        rows = report["rows"]
        assert [(r["w"], r["h"]) for r in rows] == [
            (1920, 1080), (2560, 1440), (3840, 2160), (7680, 4320)
        ]
        assert [r["frames"] for r in rows] == ([216, 216, 216, 24] if full else [3]*4)
        success = "Verified" if mp4 else "Rendered"
        assert all(r["state"] == success and not r["error"] for r in rows)
        if mp4:
            links = page.locator("#films a").all()
            assert len(links) == 4
            for link, row in zip(links, rows):
                with page.expect_download() as movie:
                    link.click()
                verify_movie(movie.value.path(), row)
            assert page.locator("#still").is_visible()
        page.locator("#quick").uncheck()
        page.locator(button).click()
        page.locator("#stop").click()
        page.locator("#run:enabled").wait_for()
        assert "Stopped" in page.locator("#message").inner_text()
        assert not page.locator("#films a").count()
        if mp4:
            page.add_init_script("delete window.VideoEncoder")
            page.reload()
            page.locator("#mp4").click()
            page.locator("#mp4:enabled").wait_for()
            assert page.get_by_text("WebCodecs unavailable", exact=True).count() == 4
        page.add_init_script("HTMLCanvasElement.prototype.getContext = () => null")
        page.reload()
        page.locator(button).click()
        page.locator("#run:enabled").wait_for()
        assert page.get_by_text("WebGL 2 unavailable", exact=True).count() == 4
        assert all(method == "GET" and src.startswith((url, "blob:", "data:"))
                   for method, src in requests), requests
        assert not errors, errors
        browser.close()


if __name__ == "__main__":
    args = argparse.ArgumentParser()
    args.add_argument("site", type=Path)
    args.add_argument("browser", nargs="?")
    args.add_argument("--full", action="store_true")
    args.add_argument("--mp4", action="store_true")
    options = args.parse_args()
    handler = functools.partial(http.server.SimpleHTTPRequestHandler, directory=options.site)
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), handler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            run(f"http://127.0.0.1:{server.server_port}/", options.browser, options.full, options.mp4)
        finally:
            server.shutdown()
