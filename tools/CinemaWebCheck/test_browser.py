"""Exercise the local-only diagnostic with real WebGL 2 draws and readbacks."""
import argparse
import functools
import http.server
import json
import threading
from pathlib import Path

from playwright.sync_api import sync_playwright


def run(url, executable, full):
    with sync_playwright() as engine:
        browser = engine.chromium.launch(executable_path=executable, headless=True)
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
        page.locator("#run").click()
        page.locator("#run:enabled").wait_for(timeout=3600000 if full else 240000)
        with page.expect_download() as response:
            page.locator("#download").click()
        report = json.loads(response.value.path().read_text(encoding="utf-8"))
        print(json.dumps(report, indent=2))
        assert report["kind"] == "webgl2" and report["phase"] == "finished"
        rows = report["rows"]
        assert [(r["w"], r["h"]) for r in rows] == [
            (1920, 1080), (2560, 1440), (3840, 2160), (7680, 4320)
        ]
        assert [r["frames"] for r in rows] == ([216, 216, 216, 24] if full else [3]*4)
        assert all(r["state"] == "Rendered" and not r["error"] for r in rows)
        page.locator("#quick").uncheck()
        page.locator("#run").click()
        page.locator("#stop").click()
        page.locator("#run:enabled").wait_for()
        assert "Stopped" in page.locator("#message").inner_text()
        page.add_init_script("HTMLCanvasElement.prototype.getContext = () => null")
        page.reload()
        page.locator("#run").click()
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
    options = args.parse_args()
    handler = functools.partial(http.server.SimpleHTTPRequestHandler, directory=options.site)
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), handler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            run(f"http://127.0.0.1:{server.server_port}/", options.browser, options.full)
        finally:
            server.shutdown()
