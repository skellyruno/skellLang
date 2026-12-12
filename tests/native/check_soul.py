import subprocess
import sys
p=subprocess.run([sys.argv[1]],capture_output=True,text=True,timeout=10)
if p.returncode or p.stdout.splitlines()!=["SKELLY","-10","false","SIGNAL RESTORED"]:
    raise SystemExit(f"native soul failed: {p.returncode} {p.stdout!r} {p.stderr!r}")
print("PASS: native sigil, pulse, echo, affine vessels, fracture/mend")
