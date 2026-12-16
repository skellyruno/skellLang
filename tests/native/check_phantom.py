import subprocess
import sys
p=subprocess.run([sys.argv[1]],capture_output=True,text=True,timeout=10)
if p.returncode or p.stdout.splitlines()!=["75","100"]:
    raise SystemExit(f"phantom executable failed: {p.returncode} {p.stdout!r} {p.stderr!r}")
print("PASS: structured native concurrent pure functions and deterministic joins")
