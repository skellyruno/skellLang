import shutil,subprocess,sys,tempfile
from pathlib import Path
def main():
    compiler=Path(sys.argv[1]).resolve()
    root=Path(__file__).resolve().parents[2]
    clang=shutil.which("clang++")
    if not clang:raise RuntimeError("Clang++ required")
    with tempfile.TemporaryDirectory() as d:
        p=Path(d)
        for optimized in (True,False):
            ir=p/("opt.ll" if optimized else "raw.ll")
            exe=p/("opt" if optimized else "raw")
            subprocess.run([str(compiler),"compile",str(root/"examples/collections/lookup.skell"),str(ir)]+([] if optimized else ["--no-opt"]),check=True,timeout=20)
            subprocess.run([clang,"-O3","-ffp-contract=off",str(ir),str(root/"tests/native/lookup.cpp"),"-o",str(exe)],check=True,timeout=90)
            subprocess.run([str(exe)],check=True,timeout=10)
            for fault in ("eager","fraction","range","negative","nan"):
                assert subprocess.run([str(exe),fault],cwd=p,capture_output=True,timeout=10).returncode!=0
    print("PASS: optimized and unoptimized LLVM lookup parity and traps")
if __name__=="__main__":main()
