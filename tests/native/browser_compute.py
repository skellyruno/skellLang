"""Optional real-browser QA. Supply a generated SkellyCompute directory and Chrome executable."""
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import sys
from threading import Thread

import subprocess
import tempfile
import re

root = Path(sys.argv[1]).resolve()
if not (root / "site.wasm").is_file():
    raise SystemExit("expected a generated SkellyCompute site")
handler = partial(SimpleHTTPRequestHandler, directory=str(root))
with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, tempfile.TemporaryDirectory() as profile:
    Thread(target=server.serve_forever, daemon=True).start()
    try:
        for width in (360, 1280):
            result = subprocess.run([
                sys.argv[2], "--headless=new", "--disable-background-mode", "--no-first-run", "--disable-extensions",
                "--user-data-dir=" + profile, "--window-size=%d,800" % width,
                "--virtual-time-budget=5000", "--dump-dom",
                f"http://127.0.0.1:{server.server_port}/",
            ], capture_output=True, timeout=45, check=True)
            for name, value in (("square", "4"), ("inverse", "0.5")):
                pattern = rf'data-skell-compute="{name}"[^>]*>{re.escape(value)}</output>'
                if not re.search(pattern, result.stdout.decode("utf-8")):
                    raise RuntimeError(f"unexpected {name} at width {width}")
            print("PASS", width)
    finally:
        server.shutdown()
