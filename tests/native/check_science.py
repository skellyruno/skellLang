import ctypes as C
import shutil,subprocess,sys,tempfile
from pathlib import Path
def main():
    compiler=Path(sys.argv[1]).resolve()
    root=Path(__file__).resolve().parents[2]
    clang=shutil.which("clang")
    if not clang:raise RuntimeError("Clang required")
    source=root/"examples/collections/science.skell"
    with tempfile.TemporaryDirectory() as d:
        p=Path(d)
        for optimized in (True,False):
            ir=p/("opt.ll" if optimized else "raw.ll")
            lib=p/("opt.so" if optimized else "raw.so")
            subprocess.run([str(compiler),"compile",str(source),str(ir)]+([] if optimized else ["--no-opt"]),check=True,timeout=20)
            subprocess.run([clang,"-O3","-shared","-fPIC","-ffp-contract=off",str(ir),"-lm","-o",str(lib)],check=True,timeout=90)
            native=C.CDLL(str(lib))
            dx,dy,slope=native.sk_dx,native.sk_dy,native.sk_slope
            for f in (dx,dy):f.argtypes=[C.c_double,C.c_double];f.restype=C.c_double
            slope.argtypes=[C.c_double];slope.restype=C.c_double
            for i in range(-100,101):
                x=i/8
                assert slope(x)==3*x*x+2
                for j in range(-40,41):
                    y=j/8
                    assert dx(x,y)==2*x*y-1
                    assert dy(x,y)==x*x+6*y
        for invalid in (source.read_text().replace("by x","by z",1),
                        source.read_text().replace("cross+3*y*y-x","cross/y",1),
                        source.read_text().replace("cross+3*y*y-x","abs(cross)",1)):
            bad=p/"bad.skell";bad.write_text(invalid)
            assert subprocess.run([str(compiler),"check",str(bad)],capture_output=True,timeout=10).returncode==1
    print("PASS: native generated partial derivatives, optimized/unoptimized parity and unsupported expression rejection")
if __name__=="__main__":main()
