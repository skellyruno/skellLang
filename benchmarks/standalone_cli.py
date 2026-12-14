"""Measure cold CLI startup plus full uncached compilation, not cached work."""
import statistics
import subprocess
import sys
import tempfile
import time
from pathlib import Path
from skelllang.rune import compile_rune

def main():
    native=Path(sys.argv[1]).resolve()
    root=Path(__file__).resolve().parents[1]
    source=root/"examples/RuneFlash.skell"
    code=source.read_text(encoding="utf-8")
    times=[[],[],[]]
    with tempfile.TemporaryDirectory() as d:
        out=Path(d)/"result.wasm"
        for trial in range(9):
            for mode in ((0,1,2) if trial%2==0 else (2,1,0)):
                start=time.perf_counter()
                for _ in range(12):
                    if mode==0:
                        subprocess.run([sys.executable,"-m","skelllang.rune",str(source),str(out)],cwd=root,check=True,capture_output=True,timeout=20)
                    elif mode==1:
                        subprocess.run([str(native),"compile",str(source),str(out)],check=True,capture_output=True,timeout=20)
                    else:out.write_bytes(compile_rune(code))
                    assert out.read_bytes()[:4]==b"\x00asm"
                    out.unlink()
                times[mode].append((time.perf_counter()-start)/12)
    a,b,c=[statistics.median(t)*1000 for t in times]
    print("Uncached CLI Python %.4f ms native %.4f ms speedup %.3fx; in-process Python plus file %.4f ms"%(a,b,a/b,c))

if __name__=="__main__":main()
