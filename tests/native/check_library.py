import subprocess,sys
p=subprocess.run([sys.argv[1]],capture_output=True,text=True,timeout=10)
if p.returncode or p.stdout.splitlines()!=["3","9","8"]:raise SystemExit(f"library failed: {p.returncode} {p.stdout!r}")
print("PASS: typed Codex standard numeric library")
