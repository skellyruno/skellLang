import shutil,subprocess,sys,tempfile
from pathlib import Path
def main():
    compiler=Path(sys.argv[1]).resolve()
    root=Path(__file__).resolve().parents[2]
    clang=shutil.which("clang++")
    if not clang:raise RuntimeError("clang++ required")
    with tempfile.TemporaryDirectory() as d:
        p=Path(d)
        for opt in (True,False):
            paths=[]
            for name in ("symbolic","symbolic128"):
                dest=p/(name+".ll")
                subprocess.run([str(compiler),"compile",str(root/"examples/collections"/(name+".skell")),str(dest)]+([] if opt else ["--no-opt"]),check=True,timeout=30)
                paths.append(dest)
            exe=p/"symbolic"
            # Compile unoptimized IR at O0 so external LLVM does not mask
            # SkellLang's transformation in this correctness comparison.
            subprocess.run([clang,"-std=c++17","-O0",str(root/"tests/native/symbolic.cpp"),*map(str,paths),"-o",str(exe)],check=True,timeout=60)
            subprocess.run([str(exe)],check=True,timeout=20,cwd=p)
            for fault in ("div","pack","repeat"):
                r=subprocess.run([str(exe),fault],capture_output=True,timeout=10,cwd=p)
                if r.returncode in (0,3):raise AssertionError("lost observable trap")
            for f in paths+[exe]:f.unlink()
if __name__=="__main__":main()
