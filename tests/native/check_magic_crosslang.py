"""Diagnostic same-host benchmark, with exact shared output verification."""
import math,subprocess,sys,tempfile
from pathlib import Path
cpp,root,rustc,node=sys.argv[1:]
root=Path(root)
def run(args):
    return subprocess.run(args,check=True,capture_output=True,text=True,timeout=90).stdout.strip()
with tempfile.TemporaryDirectory(prefix="skell-bench-") as d:
    rust=Path(d)/"rust_bench"
    print(run([rustc,"--version"]))
    print("Node",run([node,"--version"]))
    run([rustc,"--edition=2021","-C","opt-level=3","-C","target-cpu=native",
         str(root/"tests/native/magic_crosslang.rs"),"-o",str(rust)])
    rows=(run([cpp])+"\n"+run([str(rust)])+"\n"+run([node,str(root/"tests/native/magic_crosslang.mjs")])).splitlines()
    seen=set(); hashes=set()
    for row in rows:
        label,ns,digest=row.split()
        if label in seen or not math.isfinite(float(ns)) or float(ns)<=0 or len(digest)!=8:
            raise SystemExit("invalid benchmark output")
        int(digest,16);seen.add(label);hashes.add(digest)
        print(f"{label}: {float(ns):.6f} ns/sample; hash {digest}")
    if seen!={"Magic-auto","C++-ordered","Rust-native","JavaScript-f32"} or len(hashes)!=1:
        raise SystemExit("cross-language output mismatch")
    print("PASS: identical float32 output hashes across four implementations; diagnostic timing only")
