import os,shutil,subprocess,sys,tempfile
from pathlib import Path
def main():
    compiler=Path(sys.argv[1]).resolve()
    root=Path(__file__).resolve().parents[2]
    clang=shutil.which("clang++")
    if not clang:raise RuntimeError("Clang++ required")
    with tempfile.TemporaryDirectory() as d:
        p=Path(d);ir=p/"bulk.ll";exe=p/"bulk"
        subprocess.run([str(compiler),"compile",str(root/"examples/RuneFlash.skell"),str(ir),"--x86-variants"],check=True,timeout=20)
        subprocess.run([clang,"-O3","-march=x86-64","-ffp-contract=off","-pthread",str(ir),str(root/"tests/native/standalone_bulk.cpp"),"-o",str(exe)],check=True,timeout=90)
        subprocess.run([str(exe)],check=True,timeout=30)
        assert subprocess.run([str(exe),"fault"],capture_output=True,timeout=10).returncode!=0
        print("PASS: native bulk invalid input traps")
if __name__=="__main__":main()
