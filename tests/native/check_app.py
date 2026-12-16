import subprocess,sys,tempfile,os
from pathlib import Path
root=Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory() as d:
    out=Path(d)/("test.exe" if os.name=="nt" else "test")
    cmd=[sys.executable,"-m","skelllang.app","native",str(root/"examples/CodexApp.skell"),str(out),"--cmake",sys.argv[2]]
    p=subprocess.run(cmd,cwd=root,capture_output=True,text=True,timeout=390)
    if p.returncode:raise SystemExit(f"app driver failed: {p.stderr}")
    p=subprocess.run([str(out)],capture_output=True,text=True,timeout=10)
    if p.returncode or p.stdout.splitlines()!=["2","-2","4"]:raise SystemExit("native app result mismatch")
    before=out.read_bytes()
    if subprocess.run(cmd,cwd=root,capture_output=True,timeout=10).returncode==0 or out.read_bytes()!=before:
        raise SystemExit("app driver overwrote previous output")
print("PASS: Codex source -> standalone executable; Vault, standard library and exclusive output")
