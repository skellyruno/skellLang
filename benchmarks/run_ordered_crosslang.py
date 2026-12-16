"""Reproducible ordered-kernel comparison, not a general language ranking."""
from pathlib import Path
import os
import shutil
import subprocess
import sys
import tempfile
ROOT=Path(__file__).resolve().parents[1]
def run(args,**kw):
    print("+"," ".join(map(str,args)),flush=True)
    subprocess.run([str(x) for x in args],check=True,cwd=ROOT,timeout=120,**kw)
def main():
    cxx=shutil.which(os.environ.get("CXX","c++"))
    rust=shutil.which("rustc")
    if not cxx or not rust:raise SystemExit("Optimized C++ compiler and rustc are required; no skipped comparison")
    run([cxx,"--version"]);run([rust,"--version"])
    if Path("/proc/cpuinfo").is_file():
        print(next((x for x in Path("/proc/cpuinfo").read_text().splitlines() if x.startswith("model name")),"CPU unknown"),flush=True)
    with tempfile.TemporaryDirectory(prefix="skell-crosslang-") as folder:
        p=Path(folder)
        for precision,name in (("f32","OrderedF32.hpp"),("f32x4","OrderedF32x4.hpp"),("f32-array","OrderedF32Array.hpp")):
            run([sys.executable,"-B","-m","skelllang.rune",ROOT/"examples/OrderedKernel.skell",p/name,"--target","kernel-"+precision])
        flags=["-std=c++17","-O3","-march=native","-fno-fast-math","-ffp-contract=off"]
        run([cxx,*flags,"-I",p,"-c",ROOT/"benchmarks/ordered_kernels.cpp","-o",p/"kernels.o"])
        run([rust,"--edition=2021","--crate-type=staticlib","-C","opt-level=3","-C","target-cpu=native","-C","codegen-units=1","-C","panic=abort",ROOT/"benchmarks/ordered_kernel.rs","-o",p/"librustkernel.a"])
        run([cxx,*flags,ROOT/"benchmarks/ordered_crosslang.cpp",p/"kernels.o",p/"librustkernel.a","-ldl","-lpthread","-lm","-o",p/"bench"])
        run([p/"bench"])
if __name__=="__main__":main()
