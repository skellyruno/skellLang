import subprocess,sys
p=subprocess.run([sys.argv[1]],capture_output=True,text=True,timeout=10)
if p.returncode or p.stdout.splitlines()!=["7","RUNO","true","VAULT SEALED","7"]:
    raise SystemExit(f"Vault native output mismatch: {p.returncode} {p.stdout!r}")
print("PASS: typed Vault transfer, element access, checked bounds and recovery")
