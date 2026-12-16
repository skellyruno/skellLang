import subprocess
import sys
p=subprocess.run([sys.argv[1]],capture_output=True,text=True,timeout=10)
if p.returncode or p.stdout.splitlines()!=["75"]:
    raise SystemExit(f"relic executable failed: {p.returncode} {p.stdout!r}")
print("PASS: content-addressed Crypt linked and executed")
