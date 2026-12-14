"""Run with Playwright, a generated SkellyCompute directory and Chrome."""
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import shutil
import sys
from threading import Thread

from playwright.sync_api import expect, sync_playwright

root = Path(sys.argv[1]).resolve()
chrome = shutil.which(sys.argv[2])
if not chrome or not (root / "site.wasm").is_file():
    raise SystemExit("expected generated SkellyCompute directory and Chrome")
handler = partial(SimpleHTTPRequestHandler, directory=str(root))
with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as pw:
    Thread(target=server.serve_forever, daemon=True).start()
    try:
        browser = pw.chromium.launch(executable_path=chrome, headless=True, chromium_sandbox=True)
        print(browser.version)
        for width in (360, 1280):
            page = browser.new_page(viewport={"width": width, "height": 800})
            errors = []
            page.on("pageerror", lambda e: errors.append(str(e)))
            page.goto(f"http://127.0.0.1:{server.server_port}/")
            square = page.locator('[data-skell-compute="square"]')
            inverse = page.locator('[data-skell-compute="inverse"]')
            expect(square).to_have_text("4", timeout=15000)
            expect(inverse).to_have_text("0.5")
            page.get_by_role("button", name="Add one").click()
            expect(square).to_have_text("9")
            expect(inverse).to_have_text("0.3333333333333333")
            page.get_by_role("button", name="Reset").click()
            expect(square).to_have_text("4")
            expect(inverse).to_have_text("0.5")
            assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
            page.goto(f"http://127.0.0.1:{server.server_port}/about.html")
            expect(page.locator("script")).to_have_count(0)
            assert not errors, errors
            page.close()
            print("PASS: initial WASM, increment, reset, static page at width", width)
        browser.close()
    finally:
        server.shutdown()
