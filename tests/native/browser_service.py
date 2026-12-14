"""Exercise the generated server and batch module in Chrome."""
from pathlib import Path
import shutil
import subprocess
import sys

from playwright.sync_api import expect, sync_playwright

root = Path(sys.argv[1]).resolve()
chrome = shutil.which("google-chrome")
if not chrome:
    raise SystemExit("Google Chrome required")
server = subprocess.Popen(["node", root / "server.mjs"], stdout=subprocess.PIPE, text=True)
try:
    url = server.stdout.readline().strip()
    if not url.startswith("http://127.0.0.1:"):
        raise RuntimeError("generated service failed to start")
    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=chrome, headless=True, chromium_sandbox=True)
        for width in (360, 1280):
            page = browser.new_page(viewport={"width": width, "height": 800})
            errors = []
            page.on("pageerror", lambda e: errors.append(str(e)))
            page.goto(url)
            result = page.locator('[data-skell-remote="magnitude"]')
            expect(result).to_have_text("2", timeout=15000)
            page.get_by_role("button", name="Add one").click()
            expect(result).to_have_text("3")
            page.get_by_role("button", name="Reset").click()
            expect(result).to_have_text("2")
            assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
            assert not errors, errors
            page.close()
            print("PASS: local service actions at", width)
        # Serve the generated JS through the test harness only.
        page = browser.new_page()
        page.route(url + "/test", lambda route: route.fulfill(content_type="text/html", body="<title>Batch</title>"))
        page.route(url + "/batch.mjs", lambda route: route.fulfill(content_type="text/javascript", path=sys.argv[2]))
        page.goto(url + "/test")
        result = page.evaluate("""async () => {
          const {mapNumbers}=await import("/batch.mjs");
          const data=Float64Array.from({length:65537},(_,i)=>i%65536);
          const result=await mapNumbers("square",data);
          if(!result.values.every((v,i)=>v===data[i]**2)) throw Error("automatic parity");
          const adapter=await navigator.gpu?.requestAdapter();
          if(!adapter)return "No GPU adapter. Verified automatic WASM fallback";
          const direct=await mapNumbers("square",data,"gpu");
          if(!direct.values.every((v,i)=>v===data[i]**2))throw Error("GPU parity");
          return "PASS: WebGPU square 65537 values, automatic backend "+result.backend;
        }""")
        print(result)
        browser.close()
finally:
    server.terminate()
    server.wait(timeout=10)
