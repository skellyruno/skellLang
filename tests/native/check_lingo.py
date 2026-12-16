import subprocess
import sys
p=subprocess.run([sys.argv[1]],capture_output=True,text=True,timeout=10)
if p.returncode or p.stdout.splitlines()!=["Skellynem","8"]:
    raise SystemExit(f"lingo native output mismatch: {p.returncode} {p.stdout!r}")
print("PASS: Skellenese aliases compiled and executed")
