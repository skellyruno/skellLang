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
            rx,ry,rs=native.sk_rx,native.sk_ry,native.sk_reverse_slope
            cell2,cell3=native.sk_cell2,native.sk_cell3
            for f in (dx,dy,rx,ry):f.argtypes=[C.c_double,C.c_double];f.restype=C.c_double
            for f in (cell2,cell3):f.argtypes=[C.c_double]*3;f.restype=C.c_double
            rs.argtypes=[C.c_double];rs.restype=C.c_double
            for a in range(2):
                for b in range(2):
                    for c in range(2):assert cell3(a,b,c)==a*4+b*2+c
                for b in range(3):assert cell2(a,b,7)==7+a*3+b
            slope.argtypes=[C.c_double];slope.restype=C.c_double
            for i in range(-100,101):
                x=i/8
                assert slope(x)==rs(x)==3*x*x+2
                for j in range(-40,41):
                    y=j/8
                    assert dx(x,y)==rx(x,y)==2*x*y-1
                    assert dy(x,y)==ry(x,y)==x*x+6*y
        for invalid in (source.read_text().replace("by x","by z",1),
                        source.read_text().replace("cross+3*y*y-x","cross/y",1),
                        source.read_text().replace("cross+3*y*y-x","abs(cross)",1),
                        source.read_text().replace("2,3: [x","2,4: [x",1),
                        source.read_text().replace("cell a at row,col","cell a at row",1),
                        source.read_text().replace("cell a at row,col","lookup a at row",1),
                        source.read_text().replace("cell a at row,col","a[0]",1)):
            bad=p/"bad.skell";bad.write_text(invalid)
            assert subprocess.run([str(compiler),"check",str(bad)],capture_output=True,timeout=10).returncode==1
    print("PASS: native generated partial derivatives, optimized/unoptimized parity and unsupported expression rejection")
if __name__=="__main__":main()
