import ctypes as C
import importlib.util
import shutil
import subprocess
import sys
import tempfile
import time
import statistics
from array import array
from pathlib import Path

def main():
    compiler=Path(sys.argv[1]).resolve()
    root=Path(__file__).resolve().parents[2]
    clang=shutil.which("clang")
    rust=shutil.which("rustc")
    if not clang or not rust:raise RuntimeError("Clang and Rust required")
    with tempfile.TemporaryDirectory() as d:
        p=Path(d)
        source=root/"examples/collections/interop.skell"
        def run(*args):
            subprocess.run([str(x) for x in args],cwd=p,check=True,timeout=90)
        run(compiler,"compile",source,p/"transform.ll")
        for name in ("generated.h","generated.py","generated.rs"):
            run(compiler,"bindings",source,p/name)
        run(clang,"-O3","-fPIC","-shared","-ffp-contract=off",p/"transform.ll","-lm","-o",p/"libskell_transform.so")
        (p/"client.c").write_text('''#include "generated.h"
#include <math.h>
#include <stdio.h>
int main(void){
  double in[]={1,2,3},out[]={-1,-1,-1};
  if(skell_try_transform(3,out,in))return 1;
  if(skell_try_transform(3,in,in)!=1)return 2;
  in[1]=NAN;out[0]=out[1]=out[2]=-7;
  if(skell_try_transform(3,out,in)!=2||out[0]!=-7||out[1]!=-7||out[2]!=-7)return 3;
  if(skell_try_transform(0,0,0)||skell_try_transform(-1,out,in)!=1)return 4;
  if(skell_try_transform(1,0,in)!=1||skell_try_transform(1048577,out,in)!=1)return 5;
  if(skell_try_transform(2,in+1,in)!=1)return 6;
  double x[]={1,2,3},y[]={4,5,6},g[]={2,3,4};
  if(skell_try_mix(3,out,x,y,g)||out[0]!=6||out[1]!=11||out[2]!=18)return 7;
  if(skell_try_mix(3,out,x,x,g)||out[0]!=3||out[1]!=8||out[2]!=15)return 8;
  y[2]=NAN;out[0]=out[1]=out[2]=-7;
  if(skell_try_mix(3,out,x,y,g)!=2||out[0]!=-7||out[1]!=-7||out[2]!=-7)return 9;
  if(skell_try_mix(3,y,x,y,g)!=1)return 10;
  if(skell_try_combine(3,out,x,x,x,x,x,x,x,x)||out[2]!=24)return 11;
  puts("PASS: C ABI multi-plane status, input sharing, invalid domain and untouched output");
  return 0;
}''',encoding="utf-8")
        run(clang,"-std=c11","-O2","client.c","-L.","-lskell_transform","-Wl,-rpath,$ORIGIN","-o","client")
        run(p/"client")
        (p/"client.rs").write_text('''include!("generated.rs");
fn main(){
    let input=[1.0f64,2.0,3.0,-0.0];
    let mut out=[0.0f64;4];
    let status=unsafe{skell_try_transform(input.len() as i64,out.as_mut_ptr(),input.as_ptr())};
    assert_eq!(status,0);
    for (i,x) in input.iter().enumerate(){
        let a=x*0.125;let b=a*a;let c=b+a.abs();let d=c*0.75-a;
        assert_eq!(out[i].to_bits(),(d+b*0.25).to_bits());
    }
    let gain=[2.0;4];
    assert_eq!(unsafe{skell_try_mix(4,out.as_mut_ptr(),input.as_ptr(),input.as_ptr(),gain.as_ptr())},0);
    for i in 0..4{assert_eq!(out[i],input[i]*2.0+input[i]);}
    println!("PASS: Rust native ABI exact results");
}''',encoding="utf-8")
        run(rust,"--edition=2021","-O","client.rs","-L","native=.","-l","dylib=skell_transform","-C","link-arg=-Wl,-rpath,$ORIGIN","-o","rust_client")
        run(p/"rust_client")
        spec=importlib.util.spec_from_file_location("generated",p/"generated.py")
        module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
        functions=module.bind(p/"libskell_transform.so",profile=True)
        transform=functions["transform"]
        mix=functions["mix"]
        assert "unsafe" not in functions
        xs=array("d",[1.,2.,3.]);ys=array("d",[4.,5.,6.]);gs=array("d",[2.,3.,4.])
        out=array("d",[0.])*3
        assert mix(xs,ys,gs,out=out) is out and out.tolist()==[6.,11.,18.]
        assert functions["combine"](*([xs]*8)).tolist()==[8.,16.,24.]
        ys[2]=float("nan")
        before=out.tobytes()
        try:mix(xs,ys,gs,out=out);raise AssertionError("invalid domain accepted")
        except ValueError:pass
        assert out.tobytes()==before
        stats=mix.statistics()
        assert stats["calls"]==2 and stats["rejected"]==1 and stats["elements"]==6
        for invalid in (lambda:mix(xs,gs),lambda:mix(xs,gs,array("d",[1.])),lambda:mix(xs,gs,gs,out=xs)):
            try:invalid();raise AssertionError("invalid buffers accepted")
            except (TypeError,ValueError):pass
        def reference(x):
            def finite(v):
                if not __import__("math").isfinite(v):raise ValueError("nonfinite")
                return v
            a=finite(x*.125);b=finite(a*a);c=finite(b+abs(a));d=finite(finite(c*.75)-a)
            return finite(d+finite(b*.25))
        for n in (0,1,3,63,64,65,8192):
            x=array("d",((i%127-63)/16 for i in range(n)))
            assert transform(x).tobytes()==array("d",map(reference,x)).tobytes()
        x=array("d",[1.,float("nan"),2.])
        try:transform(x);raise AssertionError("invalid domain accepted")
        except ValueError:pass
        # Equal input/output representation and independently validated results.
        # The native contract is a conservative domain, so both paths check it.
        import math
        def checked(x):
            if not math.isfinite(x) or abs(x)>2**128:raise ValueError("domain")
            a=x*.125;b=a*a;c=b+abs(a);d=c*.75-a
            return d+b*.25
        data=array("d",((i%131071-65535)/16 for i in range(1048576)))
        expected=array("d",map(checked,data))
        plain=module.bind(p/"libskell_transform.so")["transform"]
        reusable=array("d",[0.0])*len(data)
        samples=[[],[],[]]
        for trial in range(7):
            for offset in range(3):
                mode=(trial+offset)%3;start=time.perf_counter()
                result=plain(data,out=reusable) if mode==2 else plain(data) if mode==1 else array("d",map(checked,data))
                samples[mode].append((time.perf_counter()-start)*1000)
                assert result.tobytes()==expected.tobytes()
        a,b,c=map(statistics.median,samples)
        print(f"Cross-language million-value transform: Python {a:.6f} ms native {b:.6f} ms reused output {c:.6f} ms speedup {a/b:.3f}x / {a/c:.3f}x")
        print("PASS: generated Python bindings, native batch parity and checked domain")
if __name__=="__main__":main()
