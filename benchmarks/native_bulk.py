"""Compare resident, ordered binary64 arrays against equivalent C++ and Rust."""
import shutil
import subprocess
import tempfile
from pathlib import Path
from skelllang.rune import compile_rune

ROOT=Path(__file__).resolve().parents[1]
def run(args):
    subprocess.run(args,check=True,timeout=180)

def main():
    for tool in ("clang","clang++","rustc"):
        if not shutil.which(tool):raise RuntimeError("benchmark needs "+tool)
    source=(ROOT/"examples/RuneFlash.skell").read_text(encoding="utf-8")
    with tempfile.TemporaryDirectory() as d:
        p=Path(d)
        ir=p/"kernel.ll"
        ir.write_bytes(compile_rune(source,"kernel-llvm-f64"))
        for label,flags,rflags in (("portable",[],[]),("host",["-march=native"],["-C","target-cpu=native"])):
            print("Native bulk architecture:",label,flush=True)
            run(["clang","-O3","-ffp-contract=off",*flags,"-c",str(ir),"-o",str(p/"skell.o")])
            run(["clang++","-O3","-ffp-contract=off",*flags,"-c",str(ROOT/"benchmarks/native_bulk_ref.cpp"),"-o",str(p/"cpp.o")])
            run(["rustc","--crate-type=lib","--emit=obj","-C","opt-level=3","-C","panic=abort",*rflags,str(ROOT/"benchmarks/native_bulk_ref.rs"),"-o",str(p/"rust.o")])
            run(["clang++","-O3","-ffp-contract=off",*flags,str(ROOT/"benchmarks/native_bulk.cpp"),str(p/"skell.o"),str(p/"cpp.o"),str(p/"rust.o"),"-o",str(p/"bench")])
            run([str(p/"bench")])

if __name__=="__main__":main()
