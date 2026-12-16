import ctypes as C
import math,shutil,subprocess,sys,tempfile
from pathlib import Path
def optimize(f,gx,gy):
    # Independent damped inverse-BFGS driver. Objective and gradients are
    # compiled SkellLang; iteration driver remains Python for this test.
    x,y=-1.2,1.0
    h00,h01,h11=1.,0.,1.
    for iteration in range(200):
        a,b=gx(x,y),gy(x,y)
        if math.hypot(a,b)<1e-8:return x,y,iteration,f(x,y)
        p,q=-(h00*a+h01*b),-(h01*a+h11*b)
        descent=a*p+b*q
        if descent>=0:
            h00,h01,h11=1.,0.,1.;p,q=-a,-b;descent=-(a*a+b*b)
        old=f(x,y);step=1.
        for _ in range(60):
            nx,ny=x+step*p,y+step*q
            if f(nx,ny)<=old+1e-4*step*descent:break
            step*=.5
        else:raise AssertionError("line search failed")
        sx,sy=nx-x,ny-y
        u,v=gx(nx,ny)-a,gy(nx,ny)-b
        curvature=u*sx+v*sy
        if curvature>1e-24:
            hu,hv=h00*u+h01*v,h01*u+h11*v
            factor=(1+(u*hu+v*hv)/curvature)/curvature
            h00+=factor*sx*sx-2*sx*hu/curvature
            h01+=factor*sx*sy-(sx*hv+sy*hu)/curvature
            h11+=factor*sy*sy-2*sy*hv/curvature
        else:h00,h01,h11=1.,0.,1.
        x,y=nx,ny
    raise AssertionError("Rosenbrock did not converge")
def main():
    compiler=Path(sys.argv[1]).resolve()
    root=Path(__file__).resolve().parents[2]
    source=root/"examples/collections/challenges.skell"
    clang=shutil.which("clang")
    if not clang:raise RuntimeError("Clang required")
    with tempfile.TemporaryDirectory() as d:
        p=Path(d)
        for opt in (True,False):
            ir=p/("opt.ll" if opt else "raw.ll")
            lib=p/("opt.so" if opt else "raw.so")
            subprocess.run([str(compiler),"compile",str(source),str(ir)]+([] if opt else ["--no-opt"]),check=True,timeout=20)
            subprocess.run([clang,"-O3","-shared","-fPIC","-ffp-contract=off",str(ir),"-lm","-o",str(lib)],check=True,timeout=60)
            native=C.CDLL(str(lib))
            def get(name,n):
                f=getattr(native,"sk_"+name);f.argtypes=[C.c_double]*n;f.restype=C.c_double;return f
            integrate,series=get("integrate",1),get("series",2)
            for n in (0,1,2,17,1024):assert series(n,3)==3+n*(n-1)/2
            assert abs(integrate(1024)-math.pi)<1e-6
            train,capturefour=get("train",5),get("capturefour",1)
            for n in (0,1,7,1024):assert capturefour(n)==10*n+n*(n-1)/2
            for n in (0,1,17,128):
                weight=-3.
                for _ in range(n):weight-=.03125*2*(weight*2-6)*2
                assert abs(train(n,-3,2,6,.03125)-weight)<1e-12
            assert abs(train(128,-3,2,6,.03125)-3)<1e-12
            print("PASS: source-only gradient descent, invariant captures, 0/1/maximum iterations")
            f,gx,gy=get("rosen",2),get("rosen_x",2),get("rosen_y",2)
            for x in (-2.,-.5,0.,1.,2.):
                for y in (-1.,0.,.5,2.):
                    assert abs(gx(x,y)-(-2*(1-x)-400*x*(y-x*x)))<1e-10
                    assert abs(gy(x,y)-200*(y-x*x))<1e-10
            x,y,steps,value=optimize(f,gx,gy)
            assert abs(x-1)<1e-7 and abs(y-1)<1e-7 and value<1e-14
            print(f"Challenge Rosenbrock {'opt' if opt else 'raw'}: x={x:.12g}, y={y:.12g}, objective={value:.12g}, iterations={steps}")
        for bad_source in (source.read_text().replace("fold midpoint over count from 0","fold rosen_x over true from 0"),
                           source.read_text().replace("fold midpoint over count from 0","fold integrate over count from 0"),
                           source.read_text().replace("fold midpoint over count from 0","fold midpoint over count from fold midpoint over count from 0"),
                           source.read_text().replace("with input,target,rate","with input,target"),
                           source.read_text().replace("with input,target,rate","with input,target,true")):
            bad=p/"bad.skell";bad.write_text(bad_source)
            assert subprocess.run([str(compiler),"check",str(bad)],capture_output=True,timeout=10).returncode==1
    print("PASS: native bounded source folds and Rosenbrock with compiled reverse gradients")
if __name__=="__main__":main()
